#pragma once
#include "message_store.hpp"
#include <string>
#include <unordered_map>
#include "auth.hpp"

class ChatRouter {
private:
    AuthService& auth;
    MessageStore& message_store;

    std::unordered_map<std::string, int> online_users;
    std::unordered_map<int, std::string> sessions;

    bool valid_username(const std::string& username) {
        return !username.empty() &&
               username.size() <= 24 &&
               username.find_first_not_of(
                   "abcdefghijklmnopqrstuvwxyz"
                   "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                   "0123456789_"
               ) == std::string::npos;
    }

public:
    ChatRouter(AuthService& service, MessageStore& store)
    : auth(service), message_store(store) {}

    struct Delivery {
        int target_fd;
        std::string message;
    };

    Delivery handle(int fd, const std::string& body) {

        bool is_register =
            body.rfind("REGISTER ", 0) == 0;

        bool is_login =
            body.rfind("LOGIN ", 0) == 0;

        // 注册与登录
        if (is_register || is_login) {

            size_t start = is_register ? 9 : 6;
            size_t pos = body.find(' ', start);

            if (pos == std::string::npos) {
                return {fd, "ERROR Invalid command"};
            }

            std::string username =
                body.substr(start, pos - start);

            std::string password = body.substr(pos + 1);

            if (!valid_username(username)) {
                return {fd, "ERROR Invalid username"};
            }

            if (password.size() < 8 ||
                password.size() > 128) {
                return {fd, "ERROR Invalid password length"};
            }

            if (sessions.count(fd)) {
                return {fd, "ERROR Already logged in"};
            }

            try {

                // 注册账号
                if (is_register) {

                    if (!auth.register_user(
                            username, password)) {
                        return {fd, "ERROR Username exists"};
                    }

                    return {fd, "OK REGISTER"};
                }

                // 验证密码
                if (!auth.login(username, password)) {
                    return {fd, "ERROR Invalid credentials"};
                }

                if (online_users.count(username)) {
                    return {fd, "ERROR Username already online"};
                }

                // 登录成功，建立会话
                online_users[username] = fd;
                sessions[fd] = username;

                return {fd, "OK LOGIN"};

            } catch (const std::exception&) {
                return {fd, "ERROR Authentication unavailable"};
            }
        }

        // 私聊
        // 私聊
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

    if (!valid_username(target) || message.size() > 8192) {
        return {fd, "ERROR Invalid message"};
    }

    try {
        // 1. 先将消息写入数据库
        auto id = message_store.save(
            sender->second,
            target,
            message
        );

        if (!id.has_value()) {
            return {fd, "ERROR User not found"};
        }

        std::string message_id =
            std::to_string(id.value());

        // 2. 检查接收者是否在线
        auto receiver = online_users.find(target);

        if (receiver == online_users.end()) {

            // 离线时消息已经保存
            return {
                fd,
                "OK STORED " + message_id
            };
        }

        // 3. 在线时尝试立即转发
        return {
            receiver->second,
            "MSG " + message_id + " " +
            sender->second + " " + message
        };

    } catch (const std::exception&) {
        return {fd, "ERROR Message storage unavailable"};
    }
}

        return {fd, "ERROR Unknown command"};
    }

    void remove(int fd) {
        auto it = sessions.find(fd);

        if (it != sessions.end()) {
            online_users.erase(it->second);
            sessions.erase(it);
        }
    }
};