CREATE DATABASE IF NOT EXISTS miniim
CHARACTER SET utf8mb4
COLLATE utf8mb4_unicode_ci;

USE miniim;

CREATE TABLE IF NOT EXISTS users (
    id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,

    username VARCHAR(24)
        CHARACTER SET ascii
        COLLATE ascii_bin
        NOT NULL UNIQUE,

    password_hash VARBINARY(255) NOT NULL,

    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
) ENGINE=InnoDB;

CREATE TABLE IF NOT EXISTS messages (
    id BIGINT UNSIGNED AUTO_INCREMENT PRIMARY KEY,

    sender_id BIGINT UNSIGNED NOT NULL,

    receiver_id BIGINT UNSIGNED NOT NULL,

    content TEXT NOT NULL,

    created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP,

    acked_at TIMESTAMP NULL DEFAULT NULL,

    INDEX idx_sender (sender_id, id),

    INDEX idx_receiver_ack
        (receiver_id, acked_at, id),

    FOREIGN KEY (sender_id) REFERENCES users(id),

    FOREIGN KEY (receiver_id) REFERENCES users(id)
) ENGINE=InnoDB;