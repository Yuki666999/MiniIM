#pragma once

#include <string>
#include <unordered_map>
#include "auth.hpp"

class ChatRouter {
private:
    AuthService& auth;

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
    explicit ChatRouter(AuthService& service)
        : auth(service) {}

    struct Delivery {
        int target_fd;
        std::string message;
    };

    Delivery handle(int fd, const std::string& body) {

        bool is_register =
            body.rfind("REGISTER ", 0) == 0;

        bool is_login =
            body.rfind("LOGIN ", 0) == 0;

        // ×¢²áÓëµÇÂ¼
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

                // ×¢²áÕËºÅ
                if (is_register) {

                    if (!auth.register_user(
                            username, password)) {
                        return {fd, "ERROR Username exists"};
                    }

                    return {fd, "OK REGISTER"};
                }

                // ÑéÖ¤ÃÜÂë
                if (!auth.login(username, password)) {
                    return {fd, "ERROR Invalid credentials"};
                }

                if (online_users.count(username)) {
                    return {fd, "ERROR Username already online"};
                }

                // µÇÂ¼³É¹¦£¬½¨Á¢»á»°
                online_users[username] = fd;
                sessions[fd] = username;

                return {fd, "OK LOGIN"};

            } catch (const std::exception&) {
                return {fd, "ERROR Authentication unavailable"};
            }
        }

        // Ë½ÁÄ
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

    void remove(int fd) {
        auto it = sessions.find(fd);

        if (it != sessions.end()) {
            online_users.erase(it->second);
            sessions.erase(it);
        }
    }
};