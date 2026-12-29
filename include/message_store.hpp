#pragma once

#include "database.hpp"
#include <optional>
#include <cstdint>
#include <cstring>

class MessageStore {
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

        if (!stmt)
            throw std::runtime_error("Statement init failed");

        if (mysql_stmt_prepare(
                stmt.get(), sql, std::strlen(sql)) != 0) {
            throw std::runtime_error(
                mysql_stmt_error(stmt.get())
            );
        }

        return stmt;
    }

    void bind_text(
        MYSQL_BIND& param,
        const std::string& value,
        unsigned long& length
    ) {
        length = value.size();

        param.buffer_type = MYSQL_TYPE_STRING;
        param.buffer = const_cast<char*>(value.data());
        param.buffer_length = length;
        param.length = &length;
    }

    void execute(MYSQL_STMT* stmt, MYSQL_BIND* params) {
        if (mysql_stmt_bind_param(stmt, params) != 0 ||
            mysql_stmt_execute(stmt) != 0) {
            throw std::runtime_error(mysql_stmt_error(stmt));
        }
    }

public:
    explicit MessageStore(Database& database)
        : db(database) {}

    struct PendingMessage {
        uint64_t id;
        std::string sender;
        std::string content;
    };

    // Save message
    std::optional<uint64_t> save(
        const std::string& sender,
        const std::string& receiver,
        const std::string& content
    ) {
        auto stmt = prepare(
            "INSERT INTO messages "
            "(sender_id, receiver_id, content) "
            "SELECT s.id, r.id, ? "
            "FROM users s CROSS JOIN users r "
            "WHERE s.username = ? AND r.username = ?"
        );

        MYSQL_BIND params[3]{};
        unsigned long lengths[3]{};

        bind_text(params[0], content, lengths[0]);
        bind_text(params[1], sender, lengths[1]);
        bind_text(params[2], receiver, lengths[2]);

        execute(stmt.get(), params);

        if (mysql_stmt_affected_rows(stmt.get()) == 0)
            return std::nullopt;

        return static_cast<uint64_t>(
            mysql_stmt_insert_id(stmt.get())
        );
    }

    // Pull pending message
    std::optional<PendingMessage> next_pending(
        const std::string& receiver
    ) {
        auto stmt = prepare(
            "SELECT m.id, s.username, m.content "
            "FROM messages m "
            "JOIN users s ON m.sender_id = s.id "
            "JOIN users r ON m.receiver_id = r.id "
            "WHERE r.username = ? "
            "AND m.acked_at IS NULL "
            "ORDER BY m.id LIMIT 1"
        );

        MYSQL_BIND param{};
        unsigned long name_len = 0;

        bind_text(param, receiver, name_len);

        execute(stmt.get(), &param);

        unsigned long long id = 0;

        char sender[25]{};
        char content[8193]{};

        unsigned long sender_len = 0;
        unsigned long content_len = 0;

        MYSQL_BIND result[3]{};

        result[0].buffer_type = MYSQL_TYPE_LONGLONG;
        result[0].buffer = &id;
        result[0].is_unsigned = 1;

        result[1].buffer_type = MYSQL_TYPE_STRING;
        result[1].buffer = sender;
        result[1].buffer_length = sizeof(sender);
        result[1].length = &sender_len;

        result[2].buffer_type = MYSQL_TYPE_STRING;
        result[2].buffer = content;
        result[2].buffer_length = sizeof(content);
        result[2].length = &content_len;

        if (mysql_stmt_bind_result(
                stmt.get(), result) != 0) {
            throw std::runtime_error(
                mysql_stmt_error(stmt.get())
            );
        }

        int status = mysql_stmt_fetch(stmt.get());

        if (status == MYSQL_NO_DATA)
            return std::nullopt;

        if (status != 0 ||
            sender_len > 24 ||
            content_len > 8192) {
            throw std::runtime_error("Fetch failed");
        }

        return PendingMessage{
            static_cast<uint64_t>(id),
            std::string(sender, sender_len),
            std::string(content, content_len)
        };
    }

    // Acknowledge message
    bool acknowledge(
        uint64_t message_id,
        const std::string& receiver
    ) {
        auto stmt = prepare(
            "UPDATE messages m "
            "JOIN users r ON m.receiver_id = r.id "
            "SET m.acked_at = CURRENT_TIMESTAMP "
            "WHERE m.id = ? "
            "AND r.username = ? "
            "AND m.acked_at IS NULL"
        );

        MYSQL_BIND params[2]{};

        unsigned long long id = message_id;
        unsigned long length = 0;

        params[0].buffer_type = MYSQL_TYPE_LONGLONG;
        params[0].buffer = &id;
        params[0].is_unsigned = 1;

        bind_text(params[1], receiver, length);

        execute(stmt.get(), params);

        return mysql_stmt_affected_rows(stmt.get()) > 0;
    }

    enum class SaveStatus {
        Saved,
        Duplicate,
        Conflict,
        UserNotFound
    };

    struct SaveResult {
        SaveStatus status;
        uint64_t id;
    };

    SaveResult save_once(
        const std::string& sender,
        const std::string& receiver,
        const std::string& content,
        const std::string& request_id
    ) {
        auto stmt = prepare(
            "INSERT INTO messages "
            "(sender_id, receiver_id, content, client_message_id) "
            "SELECT s.id, r.id, ?, ? "
            "FROM users s CROSS JOIN users r "
            "WHERE s.username = ? AND r.username = ?"
        );

        MYSQL_BIND params[4]{};
        unsigned long lengths[4]{};

        bind_text(params[0], content, lengths[0]);
        bind_text(params[1], request_id, lengths[1]);
        bind_text(params[2], sender, lengths[2]);
        bind_text(params[3], receiver, lengths[3]);

        if (mysql_stmt_bind_param(stmt.get(), params) != 0)
            throw std::runtime_error(mysql_stmt_error(stmt.get()));

        if (mysql_stmt_execute(stmt.get()) == 0) {

            if (mysql_stmt_affected_rows(stmt.get()) == 0)
                return {SaveStatus::UserNotFound, 0};

            return {
                SaveStatus::Saved,
                static_cast<uint64_t>(
                    mysql_stmt_insert_id(stmt.get())
                )
            };
        }

        // 1062 means duplicate unique key
        if (mysql_stmt_errno(stmt.get()) != 1062)
            throw std::runtime_error(mysql_stmt_error(stmt.get()));

        stmt.reset();

        // Find the original message
        auto query = prepare(
            "SELECT m.id FROM messages m "
            "JOIN users s ON m.sender_id = s.id "
            "JOIN users r ON m.receiver_id = r.id "
            "WHERE s.username = ? "
            "AND m.client_message_id = ? "
            "AND r.username = ? "
            "AND BINARY m.content = BINARY ?"
        );

        MYSQL_BIND filter[4]{};
        unsigned long filter_lengths[4]{};

        bind_text(filter[0], sender, filter_lengths[0]);
        bind_text(filter[1], request_id, filter_lengths[1]);
        bind_text(filter[2], receiver, filter_lengths[2]);
        bind_text(filter[3], content, filter_lengths[3]);

        execute(query.get(), filter);

        unsigned long long id = 0;

        MYSQL_BIND result{};
        result.buffer_type = MYSQL_TYPE_LONGLONG;
        result.buffer = &id;
        result.is_unsigned = 1;

        if (mysql_stmt_bind_result(
                query.get(), &result) != 0)
            throw std::runtime_error(mysql_stmt_error(query.get()));

        int status = mysql_stmt_fetch(query.get());

        if (status == MYSQL_NO_DATA)
            return {SaveStatus::Conflict, 0};

        if (status != 0)
            throw std::runtime_error("Fetch message ID failed");

        return {
            SaveStatus::Duplicate,
            static_cast<uint64_t>(id)
        };
    }
};