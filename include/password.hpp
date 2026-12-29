#pragma once

#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>

#include <string>
#include <stdexcept>

namespace Password {

constexpr int SALT_SIZE = 16;
constexpr int HASH_SIZE = 32;
constexpr int ITERATIONS = 600000;

// 二进制数据转换为十六进制字符串
inline std::string to_hex(
    const unsigned char* data, int size
) {
    const char* digits = "0123456789abcdef";

    std::string result;

    for (int i = 0; i < size; ++i) {
        result += digits[data[i] >> 4];
        result += digits[data[i] & 15];
    }

    return result;
}

// 十六进制字符转换为数字
inline int hex_value(char c) {
    if (c >= '0' && c <= '9')
        return c - '0';

    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;

    return -1;
}

// 十六进制字符串转换为二进制
inline bool from_hex(
    const std::string& text,
    unsigned char* data,
    int size
) {
    if (text.size() != static_cast<size_t>(size) * 2)
        return false;

    for (int i = 0; i < size; ++i) {
        int high = hex_value(text[i * 2]);
        int low = hex_value(text[i * 2 + 1]);

        if (high < 0 || low < 0)
            return false;

        data[i] = static_cast<unsigned char>(
            (high << 4) | low
        );
    }

    return true;
}

// 计算密码哈希
inline void derive(
    const std::string& password,
    const unsigned char* salt,
    unsigned char* output
) {
    if (PKCS5_PBKDF2_HMAC(
            password.data(),
            static_cast<int>(password.size()),
            salt,
            SALT_SIZE,
            ITERATIONS,
            EVP_sha256(),
            HASH_SIZE,
            output
        ) != 1) {

        throw std::runtime_error("Password hashing failed");
    }
}

// 生成包含随机盐的密码哈希
inline std::string hash(const std::string& password) {

    if (password.size() < 8 || password.size() > 128) {
        throw std::invalid_argument("Invalid password length");
    }

    unsigned char salt[SALT_SIZE];
    unsigned char output[HASH_SIZE];

    if (RAND_bytes(salt, SALT_SIZE) != 1) {
        throw std::runtime_error("Random salt failed");
    }

    derive(password, salt, output);

    return "pbkdf2-sha256$600000$" +
           to_hex(salt, SALT_SIZE) + "$" +
           to_hex(output, HASH_SIZE);
}

// 验证密码
inline bool verify(
    const std::string& password,
    const std::string& stored
) {
    if (password.size() < 8 || password.size() > 128)
        return false;

    const std::string prefix = "pbkdf2-sha256$600000$";

    if (stored.rfind(prefix, 0) != 0)
        return false;

    size_t pos = stored.find('$', prefix.size());

    if (pos == std::string::npos)
        return false;

    unsigned char salt[SALT_SIZE];
    unsigned char expected[HASH_SIZE];
    unsigned char actual[HASH_SIZE];

    if (!from_hex(
            stored.substr(prefix.size(),
                          pos - prefix.size()),
            salt, SALT_SIZE
        ))
        return false;

    if (!from_hex(
            stored.substr(pos + 1),
            expected, HASH_SIZE
        ))
        return false;

    derive(password, salt, actual);

    return CRYPTO_memcmp(
        actual, expected, HASH_SIZE
    ) == 0;
}

}