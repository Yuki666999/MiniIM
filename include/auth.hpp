#pragma once

#include "database.hpp"
#include "password.hpp"

#include <optional>
#include <cstring>

class AuthService {
private:
    Database& db;

    using Statement = std::unique_ptr<
        MYSQL_STMT,
        decltype(&mysql_stmt_close)
    >;

    Statement prepare(const char* sql) {

        Statement stmt(
            mysql_stmt_init(db.native_handle()),
            &mysql_stmt_close
        );

        if (!stmt) {
            throw std::runtime_error("Statement init failed");
        }

        if (mysql_stmt_prepare(
                stmt.get(), sql, std::strlen(sql)) != 0) {

            throw std::runtime_error(
                mysql_stmt_error(stmt.get())
            );
        }

        return stmt;
    }

public:
    explicit AuthService(Database& database)
        : db(database) {}

    // ×¢²á
    bool register_user(
        const std::string& username,
        const std::string& password
    ) {
        std::string hash = Password::hash(password);

        auto stmt = prepare(
            "INSERT INTO users(username, password_hash) "
            "VALUES(?, ?)"
        );

        MYSQL_BIND params[2]{};

        unsigned long username_len = username.size();
        unsigned long hash_len = hash.size();

        params[0].buffer_type = MYSQL_TYPE_STRING;
        params[0].buffer = const_cast<char*>(username.data());
        params[0].buffer_length = username_len;
        params[0].length = &username_len;

        params[1].buffer_type = MYSQL_TYPE_BLOB;
        params[1].buffer = hash.data();
        params[1].buffer_length = hash_len;
        params[1].length = &hash_len;

        if (mysql_stmt_bind_param(
                stmt.get(), params) != 0) {

            throw std::runtime_error(
                mysql_stmt_error(stmt.get())
            );
        }

        if (mysql_stmt_execute(stmt.get()) != 0) {

            // 1062: Î¨Ò»Ë÷Òý³åÍ»
            if (mysql_stmt_errno(stmt.get()) == 1062)
                return false;

            throw std::runtime_error(
                mysql_stmt_error(stmt.get())
            );
        }

        return true;
    }

    // ²éÑ¯ÓÃ»§ÃÜÂë¹þÏ£
    std::optional<std::string> find_hash(
        const std::string& username
    ) {
        auto stmt = prepare(
            "SELECT password_hash FROM users "
            "WHERE username = ?"
        );

        MYSQL_BIND param{};

        unsigned long username_len = username.size();

        param.buffer_type = MYSQL_TYPE_STRING;
        param.buffer = const_cast<char*>(username.data());
        param.buffer_length = username_len;
        param.length = &username_len;

        if (mysql_stmt_bind_param(
                stmt.get(), &param) != 0 ||
            mysql_stmt_execute(stmt.get()) != 0) {

            throw std::runtime_error(
                mysql_stmt_error(stmt.get())
            );
        }

        char buffer[255]{};
        unsigned long length = 0;

        MYSQL_BIND result{};
        result.buffer_type = MYSQL_TYPE_BLOB;
        result.buffer = buffer;
        result.buffer_length = sizeof(buffer);
        result.length = &length;

        if (mysql_stmt_bind_result(
                stmt.get(), &result) != 0) {

            throw std::runtime_error(
                mysql_stmt_error(stmt.get())
            );
        }

        int status = mysql_stmt_fetch(stmt.get());

        if (status == MYSQL_NO_DATA)
            return std::nullopt;

        if (status != 0 || length > sizeof(buffer)) {
            throw std::runtime_error("Failed to fetch hash");
        }

        return std::string(buffer, length);
    }

    // µÇÂ¼ÑéÖ¤
    bool login(
        const std::string& username,
        const std::string& password
    ) {
        auto hash = find_hash(username);

        if (!hash.has_value())
            return false;

        return Password::verify(password, hash.value());
    }
};