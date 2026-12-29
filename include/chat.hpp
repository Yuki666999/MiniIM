#pragma once

#include <string>
#include <unordered_map>
#include <charconv>
#include "auth.hpp"
#include "message_store.hpp"
#include "redis_client.hpp"

class ChatRouter {
private:
    AuthService& auth;
    MessageStore& message_store;
    RedisClient& redis;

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
    ChatRouter(AuthService& service, MessageStore& store, RedisClient& cache)
        : auth(service), message_store(store), redis(cache) {}

    struct Delivery {
        int target_fd;
        std::string message;
        std::string sender_ack{};
    };

    Delivery handle(int fd, const std::string& body) {

        bool is_register =
            body.rfind("REGISTER ", 0) == 0;

        bool is_login =
            body.rfind("LOGIN ", 0) == 0;

        // 1. Register and login
        if (is_register || is_login) {

            size_t start = is_register ? 9 : 6;
            size_t pos = body.find(' ', start);

            if (pos == std::string::npos)
                return {fd, "ERROR Invalid command"};

            std::string username =
                body.substr(start, pos - start);

            std::string password = body.substr(pos + 1);

            if (!valid_username(username))
                return {fd, "ERROR Invalid username"};

            if (password.size() < 8 ||
                password.size() > 128)
                return {fd, "ERROR Invalid password length"};

            if (sessions.count(fd))
                return {fd, "ERROR Already logged in"};

            try {
                if (is_register) {
                    if (!auth.register_user(username, password))
                        return {fd, "ERROR Username exists"};

                    return {fd, "OK REGISTER"};
                }

                if (!auth.login(username, password))
                    return {fd, "ERROR Invalid credentials"};

                if (online_users.count(username))
                    return {fd, "ERROR Username already online"};

                redis.set("miniim:online:" + username, "server-1", 60);
                online_users[username] = fd;
                sessions[fd] = username;

                return {fd, "OK LOGIN"};

            } catch (const std::exception&) {
                return {fd, "ERROR Authentication unavailable"};
            }
        }

        // 2. Send message
        
        if (body.rfind("SENDID ", 0) == 0) {

            auto sender = sessions.find(fd);

            if (sender == sessions.end())
                return {fd, "ERROR Please login first"};

            size_t first = body.find(' ', 7);

            if (first == std::string::npos)
                return {fd, "ERROR Invalid SENDID format"};

            size_t second = body.find(' ', first + 1);

            if (second == std::string::npos)
                return {fd, "ERROR Invalid SENDID format"};

            std::string request_id =
                body.substr(7, first - 7);

            std::string target =
                body.substr(first + 1, second - first - 1);

            std::string message = body.substr(second + 1);

            if (request_id.empty() ||
                request_id.size() > 64 ||
                request_id.find_first_not_of(
                    "abcdefghijklmnopqrstuvwxyz"
                    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                    "0123456789_-"
                ) != std::string::npos ||
                !valid_username(target) ||
                message.empty() ||
                message.size() > 8192) {

                return {fd, "ERROR Invalid message"};
            }

            try {
                auto result = message_store.save_once(
                    sender->second,
                    target,
                    message,
                    request_id
                );

                using Status = MessageStore::SaveStatus;

                if (result.status == Status::Conflict)
                    return {fd, "ERROR Request ID conflict"};

                if (result.status == Status::UserNotFound)
                    return {fd, "ERROR User not found"};

                std::string id =
                    std::to_string(result.id);

                std::string ack = "OK STORED " + id;

                if (result.status == Status::Duplicate)
                    return {fd, ack};

                auto receiver = online_users.find(target);

                if (receiver == online_users.end())
                    return {fd, ack};

                return {
                    receiver->second,
                    "MSG " + id + " " +
                    sender->second + " " + message,
                    ack
                };

            } catch (const std::exception&) {
                return {fd, "ERROR Message storage unavailable"};
            }
        }

        if (body.rfind("SEND ", 0) == 0) {

            auto sender = sessions.find(fd);

            if (sender == sessions.end())
                return {fd, "ERROR Please login first"};

            size_t pos = body.find(' ', 5);

            if (pos == std::string::npos ||
                pos == 5 || pos + 1 == body.size())
                return {fd, "ERROR Invalid SEND format"};

            std::string target = body.substr(5, pos - 5);
            std::string message = body.substr(pos + 1);

            if (!valid_username(target) ||
                message.size() > 8192)
                return {fd, "ERROR Invalid message"};

            try {
                auto id = message_store.save(
                    sender->second,
                    target,
                    message
                );

                if (!id.has_value())
                    return {fd, "ERROR User not found"};

                std::string message_id =
                    std::to_string(id.value());

                auto receiver = online_users.find(target);

                if (receiver == online_users.end())
                    return {fd, "OK STORED " + message_id};

                return {
                    receiver->second,
                    "MSG " + message_id + " " +
                    sender->second + " " + message
                };

            } catch (const std::exception&) {
                return {fd, "ERROR Message storage unavailable"};
            }
        }

        // 3. Pull pending message
        if (body == "PULL") {

            auto user = sessions.find(fd);

            if (user == sessions.end())
                return {fd, "ERROR Please login first"};

            try {
                auto msg =
                    message_store.next_pending(user->second);

                if (!msg.has_value())
                    return {fd, "OK NO_MESSAGE"};

                return {
                    fd,
                    "MSG " + std::to_string(msg->id) +
                    " " + msg->sender +
                    " " + msg->content
                };

            } catch (const std::exception&) {
                return {fd, "ERROR Pull failed"};
            }
        }

        // 4. Acknowledge message
        if (body.rfind("ACK ", 0) == 0) {

            auto user = sessions.find(fd);

            if (user == sessions.end())
                return {fd, "ERROR Please login first"};

            std::string text = body.substr(4);

            uint64_t id = 0;

            auto parsed = std::from_chars(
                text.data(),
                text.data() + text.size(),
                id
            );

            if (parsed.ec != std::errc{} ||
                parsed.ptr != text.data() + text.size() ||
                id == 0) {
                return {fd, "ERROR Invalid message ID"};
            }

            try {
                if (message_store.acknowledge(
                        id, user->second)) {
                    return {
                        fd,
                        "OK ACK " + std::to_string(id)
                    };
                }

                return {
                    fd,
                    "ERROR Message not found or already acked"
                };

            } catch (const std::exception&) {
                return {fd, "ERROR ACK failed"};
            }
        }

        if (body == "PING") {
            auto user = sessions.find(fd);

            if (user == sessions.end())
                return {fd, "ERROR Please login first"};

            try {
                redis.set(
                    "miniim:online:" + user->second,
                    "server-1",
                    60
                );

                return {fd, "PONG"};

            } catch (const std::exception&) {
                return {fd, "ERROR Heartbeat failed"};
            }
        }

        return {fd, "ERROR Unknown command"};
    }

    // 5. Remove disconnected session
    void remove(int fd) {
        auto it = sessions.find(fd);

        if (it != sessions.end()) {
            try {
                redis.del("miniim:online:" + it->second);
            } catch (const std::exception&) {
                // Let the Redis key expire naturally.
            }

            online_users.erase(it->second);
            sessions.erase(it);
        }
    }
};