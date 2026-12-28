#pragma once

#include "database.hpp"
#include <optional>
#include <cstdint>
#include <cstring>

class MessageStore {
private:
    Database& db;

public:
    explicit MessageStore(Database& database)
        : db(database) {}

    // 保存消息并返回数据库生成的消息 ID
    std::optional<uint64_t> save(
        const std::string& sender,
        const std::string& receiver,
        const std::string& content
    ) {
        const char* sql =
            "INSERT INTO messages "
            "(sender_id, receiver_id, content) "
            "SELECT s.id, r.id, ? "
            "FROM users s CROSS JOIN users r "
            "WHERE s.username = ? AND r.username = ?";

        std::unique_ptr<
            MYSQL_STMT,
            decltype(&mysql_stmt_close)
        > stmt(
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

        MYSQL_BIND params[3]{};

        const std::string* values[3] = {
            &content,
            &sender,
            &receiver
        };

        unsigned long lengths[3]{};

        for (int i = 0; i < 3; ++i) {
            lengths[i] = values[i]->size();

            params[i].buffer_type = MYSQL_TYPE_STRING;

            params[i].buffer =
                const_cast<char*>(values[i]->data());

            params[i].buffer_length = lengths[i];
            params[i].length = &lengths[i];
        }

        if (mysql_stmt_bind_param(
                stmt.get(), params) != 0 ||
            mysql_stmt_execute(stmt.get()) != 0) {

            throw std::runtime_error(
                mysql_stmt_error(stmt.get())
            );
        }

        // 用户不存在，没有插入消息
        if (mysql_stmt_affected_rows(stmt.get()) == 0) {
            return std::nullopt;
        }

        return static_cast<uint64_t>(
            mysql_stmt_insert_id(stmt.get())
        );
    }
};