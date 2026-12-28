#include <iostream>
#include "database.hpp"

int main() {
    try {
        Database db;

        if (db.ping()) {
            std::cout << "Database connected successfully"
                      << std::endl;
        } else {
            std::cerr << "Database ping failed"
                      << std::endl;
            return 1;
        }

    } catch (const std::exception& e) {
        std::cerr << "Database error: "
                  << e.what() << std::endl;
        return 1;
    }

    return 0;
}