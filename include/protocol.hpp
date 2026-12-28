#pragma once

#include <string>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <arpa/inet.h>

namespace Protocol {

constexpr size_t HEADER_SIZE = 4;
constexpr uint32_t MAX_BODY_SIZE = 16384;

// 消息解析结果
enum class ParseResult {
    Complete,
    Incomplete,
    Invalid
};

// 编码：消息内容 -> 完整数据包
inline std::string encode(const std::string& body) {
    if (body.empty() || body.size() > MAX_BODY_SIZE) {
        throw std::invalid_argument("Invalid body size");
    }

    uint32_t length = htonl(
        static_cast<uint32_t>(body.size())
    );

    std::string packet;

    packet.append(
        reinterpret_cast<const char*>(&length),
        HEADER_SIZE
    );

    packet.append(body);

    return packet;
}

// 解码：从接收缓冲区提取一条完整消息
inline ParseResult decode(
    std::string& buffer,
    std::string& body
) {
    // 包头还没收完整
    if (buffer.size() < HEADER_SIZE) {
        return ParseResult::Incomplete;
    }

    uint32_t length;

    std::memcpy(
        &length,
        buffer.data(),
        HEADER_SIZE
    );

    length = ntohl(length);

    // 检查消息长度是否合法
    if (length == 0 || length > MAX_BODY_SIZE) {
        return ParseResult::Invalid;
    }

    // 包体还没收完整
    if (buffer.size() < HEADER_SIZE + length) {
        return ParseResult::Incomplete;
    }

    // 取出包体
    body = buffer.substr(HEADER_SIZE, length);

    // 删除已经处理的完整数据包
    buffer.erase(0, HEADER_SIZE + length);

    return ParseResult::Complete;
}

}