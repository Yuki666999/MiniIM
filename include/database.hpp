#pragma once

#include <mysql.h>
#include <memory>
#include <string>
#include <stdexcept>
#include <cstdlib>

class Database {
private:
    std::unique_ptr<MYSQL, decltype(&mysql_close)> conn;

public:
    Database()
        : conn(mysql_init(nullptr), &mysql_close) {

        if (!conn) {
            throw std::runtime_error("mysql_init failed");
        }

        // 从环境变量获取数据库密码
        const char* password = std::getenv("MINIIM_DB_PASSWORD");

        if (!password) {
            throw std::runtime_error(
                "MINIIM_DB_PASSWORD is not set"
            );
        }

        unsigned int timeout = 3;

        mysql_options(conn.get(),
                      MYSQL_OPT_CONNECT_TIMEOUT, &timeout);

        // 建立数据库连接
        if (!mysql_real_connect(
                conn.get(),
                "localhost",
                "miniim_app",
                password,
                "miniim",
                0,
                nullptr,
                0
            )) {

            throw std::runtime_error(
                mysql_error(conn.get())
            );
        }

        if (mysql_set_character_set(
                conn.get(), "utf8mb4") != 0) {

            throw std::runtime_error(
                mysql_error(conn.get())
            );
        }
    }

    // 禁止复制数据库连接
    Database(const Database&) = delete;

    Database& operator=(const Database&) = delete;

    // 检查数据库连接状态
    bool ping() {
        return mysql_ping(conn.get()) == 0;
    }

    MYSQL* native_handle() {
        return conn.get();
    }

    // unique_ptr 自动调用 mysql_close
    ~Database() = default;
};