#include <iostream>
#include <cassert>
#include "password.hpp"

int main() {
    std::string password = "TestPassword123";

    std::string hash1 = Password::hash(password);
    std::string hash2 = Password::hash(password);

    // 正确密码
    assert(Password::verify(password, hash1));
    std::cout << "Correct password: PASS\n";

    // 错误密码
    assert(!Password::verify("WrongPassword", hash1));
    std::cout << "Wrong password: PASS\n";

    // 相同密码使用不同随机盐
    assert(hash1 != hash2);
    std::cout << "Random salt: PASS\n";

    // 非法哈希格式
    assert(!Password::verify(password, "invalid"));
    std::cout << "Invalid hash: PASS\n";

    std::cout << "All password tests passed!\n";

    return 0;
}