#include <iostream>
#include <cassert>
#include "auth.hpp"

int main() {
    try {
        Database db;
        AuthService auth(db);

        std::string username = "test_alice";
        std::string password = "TestPassword123";

        bool registered = auth.register_user(
            username, password
        );

        if (registered) {
            std::cout << "Register: PASS\n";
        } else {
            std::cout << "User already exists\n";
        }

        assert(!auth.register_user(username, password));
        std::cout << "Duplicate register: PASS\n";

        assert(auth.login(username, password));
        std::cout << "Correct login: PASS\n";

        assert(!auth.login(username, "WrongPassword"));
        std::cout << "Wrong password: PASS\n";

        assert(!auth.login("'", password));
        std::cout << "SQL parameter test: PASS\n";

        std::cout << "All auth tests passed!\n";

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}