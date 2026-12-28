#include <iostream>
#include <cstdio>
#include <cerrno>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>

int main() {
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);

    if (server_fd == -1) {
        perror("socket");
        return 1;
    }

    int opt = 1;

    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR,
                   &opt, sizeof(opt)) == -1) {
        perror("setsockopt");
        close(server_fd);
        return 1;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(8091);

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

    std::cout << "MiniIM listening on port 8091"
              << std::endl;

    while (true) {
        int client_fd = accept(server_fd, nullptr, nullptr);

        if (client_fd == -1) {
            if (errno == EINTR) continue;
            perror("accept");
            break;
        }

        std::cout << "Client connected: "
                  << client_fd << std::endl;

        char buffer[4096];

        while (true) {
            ssize_t n = recv(client_fd, buffer,
                             sizeof(buffer), 0);

            if (n == 0) {
                std::cout << "Client disconnected\n";
                break;
            }

            if (n < 0) {
                if (errno == EINTR) continue;
                perror("recv");
                break;
            }

            std::cout << "Received: ";
            std::cout.write(buffer, n);
            std::cout << std::endl;

            ssize_t total = 0;

            while (total < n) {
                ssize_t sent = send(
                    client_fd,
                    buffer + total,
                    n - total,
                    MSG_NOSIGNAL
                );

                if (sent < 0 && errno == EINTR)
                    continue;

                if (sent <= 0)
                    break;

                total += sent;
            }

            if (total != n)
                break;
        }

        close(client_fd);
    }

    close(server_fd);
    return 0;
}