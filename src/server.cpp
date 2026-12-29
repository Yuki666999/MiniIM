#include <memory>
#include "chat.hpp"
#include "protocol.hpp"
#include <iostream>
#include <chrono>
#include <cstdio>
#include <cerrno>
#include <string>
#include <unordered_map>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>
#include <unistd.h>

constexpr int PORT = 8091;
constexpr int MAX_EVENTS = 1024;
constexpr size_t MAX_PENDING = 65536;

// 保存每个客户端的连接状态
struct Connection {
    std::string read_buffer;
    std::string write_buffer;
    bool read_closed = false;
    std::chrono::steady_clock::time_point last_activity =
        std::chrono::steady_clock::now();
};

int main() {
    // 初始化数据库和认证服务
    std::unique_ptr<Database> database;

try {
    database = std::make_unique<Database>();
    std::cout << "Database connected successfully\n";

} catch (const std::exception& e) {
    std::cerr << "Database initialization failed: "
              << e.what() << std::endl;
    return 1;
}

AuthService auth(*database);
MessageStore message_store(*database);
    // 1. 创建非阻塞监听套接字
    int server_fd = socket(
        AF_INET,
        SOCK_STREAM | SOCK_NONBLOCK,
        0
    );

    if (server_fd == -1) {
        perror("socket");
        return 1;
    }

    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET,
                   SO_REUSEADDR, &opt, sizeof(opt)) == -1) {
        perror("setsockopt");
        close(server_fd);
        return 1;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(PORT);

    if (bind(server_fd, (sockaddr*)&addr,
             sizeof(addr)) == -1) {
        perror("bind");
        close(server_fd);
        return 1;
    }

    if (listen(server_fd, 128) == -1) {
        perror("listen");
        close(server_fd);
        return 1;
    }

    // 2. 创建 epoll
    int epfd = epoll_create1(EPOLL_CLOEXEC);

    if (epfd == -1) {
        perror("epoll_create1");
        close(server_fd);
        return 1;
    }

    epoll_event ev{};
    ev.events = EPOLLIN;
    ev.data.fd = server_fd;

    if (epoll_ctl(epfd, EPOLL_CTL_ADD,
                  server_fd, &ev) == -1) {
        perror("epoll_ctl");
        close(epfd);
        close(server_fd);
        return 1;
    }

    // fd -> 客户端连接状态
    std::unordered_map<int, Connection> clients;
    std::unique_ptr<RedisClient> redis;

    try {
        redis = std::make_unique<RedisClient>();
        std::cout << "Redis connected successfully\n";
    } catch (const std::exception& e) {
        std::cerr << "Redis init failed: "
                  << e.what() << std::endl;
        close(epfd);
        close(server_fd);
        return 1;
    }

    ChatRouter router(auth, message_store, *redis);

    // 统一清理客户端
    auto disconnect = [&](int fd) {
    router.remove(fd);

    epoll_ctl(epfd, EPOLL_CTL_DEL, fd, nullptr);
    close(fd);
    clients.erase(fd);

    std::cout << "Client disconnected: "
              << fd << std::endl;
};
    epoll_event events[MAX_EVENTS];

    std::cout << "MiniIM Reactor listening on port "
              << PORT << std::endl;

    // 3. Reactor 事件循环
    while (true) {
        auto now = std::chrono::steady_clock::now();
        static auto next_sweep = now;

        if (now >= next_sweep) {
            next_sweep = now + std::chrono::seconds(1);

            for (auto it = clients.begin();
                 it != clients.end();) {

                if (now - it->second.last_activity >=
                    std::chrono::seconds(45)) {

                    int fd = it->first;
                    ++it;

                    std::cout << "Connection timeout: "
                              << fd << std::endl;
                    disconnect(fd);
                } else {
                    ++it;
                }
            }
        }

        int count = epoll_wait(
            epfd, events, MAX_EVENTS, 1000
        );

        if (count < 0) {
            if (errno == EINTR) continue;
            perror("epoll_wait");
            break;
        }

        for (int i = 0; i < count; ++i) {
            int fd = events[i].data.fd;
            uint32_t mask = events[i].events;

            // 4. 处理新连接
            if (fd == server_fd) {
                while (true) {
                    int client_fd = accept4(
                        server_fd, nullptr, nullptr,
                        SOCK_NONBLOCK | SOCK_CLOEXEC
                    );

                    if (client_fd == -1) {
                        if (errno == EINTR) continue;

                        if (errno != EAGAIN &&
                            errno != EWOULDBLOCK) {
                            perror("accept4");
                        }
                        break;
                    }

                    epoll_event client_ev{};
                    client_ev.events = EPOLLIN | EPOLLRDHUP;
                    client_ev.data.fd = client_fd;

                    if (epoll_ctl(epfd, EPOLL_CTL_ADD,
                                  client_fd, &client_ev) == -1) {
                        close(client_fd);
                        continue;
                    }

                    clients.emplace(client_fd, Connection{});

                    std::cout << "Client connected: "
                              << client_fd << std::endl;
                }

                continue;
            }

            // 5. 处理已连接客户端
            auto it = clients.find(fd);

            if (it == clients.end())
                continue;

            Connection& conn = it->second;

            if (mask & (EPOLLERR | EPOLLHUP)) {
                disconnect(fd);
                continue;
            }

            // 6. 处理可读事件
            // 6. 处理可读事件
if (!conn.read_closed &&
    (mask & (EPOLLIN | EPOLLRDHUP))) {

    char buffer[4096];

    ssize_t n = recv(
        fd, buffer, sizeof(buffer), 0
    );

    if (n > 0) {
        conn.read_buffer.append(buffer, n);

        bool invalid = false;

        while (true) {
            std::string body;

            auto result = Protocol::decode(
                conn.read_buffer, body
            );

            if (result == Protocol::ParseResult::Incomplete) {
                break;
            }

            if (result == Protocol::ParseResult::Invalid) {
                invalid = true;
                break;
            }

            std::cout << "Packet received from fd: "
          << fd << ", bytes: "
          << body.size() << std::endl;

           conn.last_activity =
               std::chrono::steady_clock::now();

           auto delivery = router.handle(fd, body);

        auto enqueue_message = [&](int target_fd,
                                   const std::string& message) {

            auto target = clients.find(target_fd);

            if (target == clients.end())
                return false;

            if (message.empty() ||
                message.size() > Protocol::MAX_BODY_SIZE)
                return false;

            std::string packet = Protocol::encode(message);
            auto& target_conn = target->second;

            if (packet.size() >
                MAX_PENDING - target_conn.write_buffer.size()) {

                if (target_fd != fd)
                    disconnect(target_fd);

                return false;
            }

            target_conn.write_buffer.append(packet);

            if (target_fd != fd) {
                epoll_event out_ev{};
                out_ev.data.fd = target_fd;
                out_ev.events = EPOLLOUT;

                if (!target_conn.read_closed)
                    out_ev.events |= EPOLLIN | EPOLLRDHUP;

                if (epoll_ctl(epfd, EPOLL_CTL_MOD,
                              target_fd, &out_ev) == -1) {
                    disconnect(target_fd);
                    return false;
                }
            }

            return true;
        };

        bool delivered = enqueue_message(
            delivery.target_fd,
            delivery.message
        );

        if (!delivered && delivery.target_fd == fd) {
            invalid = true;
            break;
        }

        if (!delivery.sender_ack.empty()) {
            if (!enqueue_message(fd, delivery.sender_ack)) {
                invalid = true;
                break;
            }
        }
    }

    if (invalid) {
            disconnect(fd);
            continue;
        }

    } else if (n == 0) {
        conn.read_closed = true;

    } else if (errno != EAGAIN &&
               errno != EWOULDBLOCK &&
               errno != EINTR) {
        disconnect(fd);
        continue;
    }
}

            // 7. 尝试发送缓冲区中的数据
            if (!conn.write_buffer.empty()) {
                ssize_t sent = send(
                    fd,
                    conn.write_buffer.data(),
                    conn.write_buffer.size(),
                    MSG_NOSIGNAL
                );

                if (sent > 0) {
                    conn.write_buffer.erase(0, sent);

                } else if (sent == 0 ||
                           (errno != EAGAIN &&
                            errno != EWOULDBLOCK &&
                            errno != EINTR)) {
                    disconnect(fd);
                    continue;
                }
            }

            // 客户端已结束发送且响应全部发出
            if (conn.read_closed &&
                conn.write_buffer.empty()) {
                disconnect(fd);
                continue;
            }

            // 8. 动态调整监听事件
            epoll_event next_ev{};
            next_ev.data.fd = fd;

            if (!conn.read_closed)
                next_ev.events |= EPOLLIN | EPOLLRDHUP;

            if (!conn.write_buffer.empty())
                next_ev.events |= EPOLLOUT;

            if (epoll_ctl(epfd, EPOLL_CTL_MOD,
                          fd, &next_ev) == -1) {
                disconnect(fd);
            }
        }
    }

    for (auto& item : clients) {
        close(item.first);
    }

    close(epfd);
    close(server_fd);
    return 0;
}