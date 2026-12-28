#pragma once

#include <string>
#include <unordered_map>

class ChatRouter {
private:
    // 用户名 -> 文件描述符
    std::unordered_map<std::string, int> online_users;

    // 文件描述符 -> 用户名
    std::unordered_map<int, std::string> sessions;

public:
    // 一条需要转发的消息
    struct Delivery {
        int target_fd;
        std::string message;
    };

    Delivery handle(int fd, const std::string& body) {

        // 处理身份绑定
        if (body.rfind("LOGIN ", 0) == 0) {
            std::string username = body.substr(6);

            if (username.empty() ||
                username.size() > 24 ||
                username.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyz"
                    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                    "0123456789_"
                ) != std::string::npos) {

                return {fd, "ERROR Invalid username"};
            }

            if (sessions.count(fd)) {
                return {fd, "ERROR Already logged in"};
            }

            if (online_users.count(username)) {
                return {fd, "ERROR Username already online"};
            }

            online_users[username] = fd;
            sessions[fd] = username;

            return {fd, "OK LOGIN"};
        }

        // 处理私聊命令
        if (body.rfind("SEND ", 0) == 0) {

            auto sender = sessions.find(fd);

            if (sender == sessions.end()) {
                return {fd, "ERROR Please login first"};
            }

            size_t pos = body.find(' ', 5);

            if (pos == std::string::npos ||
                pos == 5 || pos + 1 == body.size()) {
                return {fd, "ERROR Invalid SEND format"};
            }

            std::string target = body.substr(5, pos - 5);
            std::string message = body.substr(pos + 1);

            auto receiver = online_users.find(target);

            if (receiver == online_users.end()) {
                return {fd, "ERROR User offline"};
            }

            return {
                receiver->second,
                "MSG " + sender->second + " " + message
            };
        }

        return {fd, "ERROR Unknown command"};
    }

    // 客户端断开时清理在线状态
    void remove(int fd) {
        auto it = sessions.find(fd);

        if (it != sessions.end()) {
            online_users.erase(it->second);
            sessions.erase(it);
        }
    }
};