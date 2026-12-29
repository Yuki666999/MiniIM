#include <iostream>
#include <cassert>
#include "auth.hpp"
#include "message_store.hpp"

int main() {
    try {
        Database db;
        AuthService auth(db);
        MessageStore store(db);

        using Status = MessageStore::SaveStatus;

        // Dedicated test accounts
        auth.register_user(
            "idem_test_sender", "TestPassword123"
        );

        auth.register_user(
            "idem_test_receiver", "TestPassword123"
        );

        unsigned char random_id[16];

        if (RAND_bytes(random_id, 16) != 1)
            throw std::runtime_error("Random ID failed");

        std::string request_id =
            Password::to_hex(random_id, 16);

        auto first = store.save_once(
            "idem_test_sender",
            "idem_test_receiver",
            "Hello idempotency",
            request_id
        );

        assert(first.status == Status::Saved);
        std::cout << "First insert: PASS\n";

        auto second = store.save_once(
            "idem_test_sender",
            "idem_test_receiver",
            "Hello idempotency",
            request_id
        );

        assert(second.status == Status::Duplicate);
        assert(first.id == second.id);

        std::cout << "Duplicate detection: PASS\n";
        std::cout << "Same message ID: PASS\n";

        auto third = store.save_once(
            "idem_test_sender",
            "idem_test_receiver",
            "Different content",
            request_id
        );

        assert(third.status == Status::Conflict);

        std::cout << "Conflict detection: PASS\n";
        std::cout << "All idempotency tests passed!\n";

    } catch (const std::exception& e) {
        std::cerr << e.what() << std::endl;
        return 1;
    }

    return 0;
}
