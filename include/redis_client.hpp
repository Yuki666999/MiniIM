#pragma once

#include <hiredis/hiredis.h>
#include <memory>
#include <string>
#include <optional>
#include <stdexcept>
#include <sys/time.h>

class RedisClient {
private:
    std::unique_ptr<
        redisContext,
        decltype(&redisFree)
    > context;

    using Reply = std::unique_ptr<
        redisReply,
        decltype(&freeReplyObject)
    >;

    Reply checked_reply(void* raw) {
        Reply reply(
            static_cast<redisReply*>(raw),
            &freeReplyObject
        );

        if (!reply)
            throw std::runtime_error(context->errstr);

        if (reply->type == REDIS_REPLY_ERROR)
            throw std::runtime_error(reply->str);

        return reply;
    }

public:
    RedisClient()
        : context(nullptr, &redisFree) {

        timeval timeout{};
        timeout.tv_sec = 2;

        context.reset(
            redisConnectWithTimeout(
                "127.0.0.1", 6379, timeout
            )
        );

        if (!context)
            throw std::runtime_error("Redis init failed");

        if (context->err)
            throw std::runtime_error(context->errstr);

        if (redisSetTimeout(context.get(), timeout) != REDIS_OK)
            throw std::runtime_error("Redis timeout setup failed");
    }

    RedisClient(const RedisClient&) = delete;

    RedisClient& operator=(const RedisClient&) = delete;

    // PING
    bool ping() {
        auto reply = checked_reply(
            redisCommand(context.get(), "PING")
        );

        return reply->type == REDIS_REPLY_STATUS &&
               std::string(reply->str) == "PONG";
    }

    // SET key value EX seconds
    void set(
        const std::string& key,
        const std::string& value,
        int seconds
    ) {
        if (seconds <= 0)
            throw std::invalid_argument("Invalid expiration");

        auto reply = checked_reply(
            redisCommand(
                context.get(),
                "SET %b %b EX %d",
                key.data(), key.size(),
                value.data(), value.size(),
                seconds
            )
        );

        if (reply->type != REDIS_REPLY_STATUS ||
            std::string(reply->str) != "OK") {
            throw std::runtime_error("Redis SET failed");
        }
    }

    // GET key
    std::optional<std::string> get(
        const std::string& key
    ) {
        auto reply = checked_reply(
            redisCommand(
                context.get(),
                "GET %b",
                key.data(), key.size()
            )
        );

        if (reply->type == REDIS_REPLY_NIL)
            return std::nullopt;

        if (reply->type != REDIS_REPLY_STRING)
            throw std::runtime_error("Redis GET failed");

        return std::string(reply->str, reply->len);
    }

    // DEL key
    bool del(const std::string& key) {
        auto reply = checked_reply(
            redisCommand(
                context.get(),
                "DEL %b",
                key.data(), key.size()
            )
        );

        if (reply->type != REDIS_REPLY_INTEGER)
            throw std::runtime_error("Redis DEL failed");

        return reply->integer > 0;
    }

    // TTL key
    long long ttl(const std::string& key) {
        auto reply = checked_reply(
            redisCommand(
                context.get(),
                "TTL %b",
                key.data(), key.size()
            )
        );

        if (reply->type != REDIS_REPLY_INTEGER)
            throw std::runtime_error("Redis TTL failed");

        return reply->integer;
    }

    ~RedisClient() = default;
};