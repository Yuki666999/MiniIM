#include <iostream>
#include <cassert>
#include <thread>
#include <chrono>
#include <unistd.h>
#include "redis_client.hpp"

int main() {
    try {
        RedisClient redis;

        assert(redis.ping());
        std::cout << "Redis PING: PASS\n";

        std::string key =
            "miniim:test:" + std::to_string(getpid());

        // SET
        redis.set(key, "server-1", 60);
        std::cout << "Redis SET: PASS\n";

        // GET
        auto value = redis.get(key);

        assert(value.has_value());
        assert(value.value() == "server-1");

        std::cout << "Redis GET: PASS\n";

        // TTL
        std::cout << "TTL: "
                  << redis.ttl(key)
                  << " seconds\n";

        // DEL
        assert(redis.del(key));
        assert(!redis.get(key).has_value());

        std::cout << "Redis DEL: PASS\n";

        // Expiration
        redis.set(key, "server-1", 2);

        std::this_thread::sleep_for(
            std::chrono::seconds(3)
        );

        assert(!redis.get(key).has_value());

        std::cout << "Redis expiration: PASS\n";
        std::cout << "All Redis tests passed!\n";

    } catch (const std::exception& e) {
        std::cerr << "Redis error: "
                  << e.what() << std::endl;
        return 1;
    }

    return 0;
}