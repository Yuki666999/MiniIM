
# MiniIM

基于 C++17 和 Linux Reactor 的即时通信后台服务系统。

支持 TCP 长连接、自定义应用层协议、用户认证、
在线私聊、离线消息、ACK 确认及消息幂等存储。

## 技术栈

- C++17 / Linux / epoll
- 非阻塞 Socket / Reactor
- MariaDB / Redis / hiredis
- OpenSSL / PBKDF2
- Python / CMake / Git

## 系统架构

```text
Python Chat Client
        |
    TCP Protocol
        |
C++ Reactor Server
        |
    ChatRouter
     /      \
MariaDB     Redis
持久化存储   在线状态
```

## 核心功能

- epoll LT 事件驱动与非阻塞读写缓冲区。
- 4字节长度包头协议，处理TCP半包及粘包。
- MariaDB预处理语句、用户注册与密码哈希验证。
- 基于Hash表的在线用户管理与消息路由。
- Redis在线状态、TTL和心跳续期。
- 消息持久化、离线拉取和应用层ACK。
- 联合唯一索引、UUID及消息发送幂等去重。
- 连接超时清理、异常处理及自动化测试。

## 项目结构

```text
MiniIM/
├── src/
│   └── server.cpp
├── include/
│   ├── protocol.hpp
│   ├── chat.hpp
│   ├── database.hpp
│   ├── auth.hpp
│   ├── password.hpp
│   ├── message_store.hpp
│   └── redis_client.hpp
├── client/
│   └── chat_client.py
├── config/
│   ├── schema.sql
│   └── migration_002.sql
├── tests/
├── scripts/
│   └── start.sh
├── reports/
├── CMakeLists.txt
└── README.md
```

## 环境准备

以 Ubuntu 22.04 为例：

```bash
sudo apt update
sudo apt install g++ cmake pkg-config mariadb-server \
    libmariadb-dev redis-server libhiredis-dev \
    libssl-dev python3
```

## 数据库初始化

```bash
sudo mysql < config/schema.sql
sudo mysql < config/migration_002.sql
```

创建 miniim_app 本地数据库账号，授予 miniim 数据库
SELECT、INSERT、UPDATE 权限，并自行设置密码。

## 编译与运行

```bash
cmake -S . -B build
cmake --build build -j2
./scripts/start.sh
```

在启动时输入数据库密码。

## 客户端使用

```bash
python3 client/chat_client.py Alice
python3 client/chat_client.py Bob
```

支持的业务命令：

| 命令 | 功能 |
|---|---|
| SEND Bob Hello | 发送消息并自动生成请求ID |
| RETRY | 重试当前会话的上一条发送请求 |
| PULL | 拉取未确认消息 |
| ACK ID | 确认消息 |
| PING | 心跳检测 |
| quit | 退出 |

## 性能测试

测试环境：

- Ubuntu 22.04 虚拟机
- Intel Core i5-13500H
- 4 vCPU
- 约2GB内存

测试场景：多个已登录客户端向离线用户发送
不同请求ID的消息，等待服务端持久化确认。
登录与预热阶段不计入正式测试。

三轮重复实验的指标中位数：

| 并发数 | QPS | P95 | P99 |
|---|---:|---:|---:|
| 1 | 820.49 | 1.95 ms | 2.87 ms |
| 4 | 1001.51 | 6.81 ms | 8.32 ms |
| 8 | 936.77 | 14.97 ms | 18.85 ms |
| 16 | 963.43 | 28.60 ms | 34.96 ms |

三轮累计12000次正式请求成功率100%，
单轮最高吞吐量1022.08 QPS。

额外进行16并发、10000次请求的连续压测：

- 成功率：100%
- QPS：893.73
- 平均延迟：17.03 ms
- P95：30.19 ms
- P99：39.05 ms

复现命令：

```bash
python3 tests/benchmark.py 16 10000
```

功能集成测试：

```bash
python3 tests/test_integration.py
```

## 已知不足与改进方向

- 当前为单实例Reactor架构，数据库和Redis采用同步调用。
- 计划引入业务线程池与数据库连接池。
- Redis目前仅用于在线状态，尚未实现跨实例消息路由。
- 离线消息需要主动拉取，未实现完整的自动重投系统。
- 幂等存储不等于端到端恰好一次投递。
- 尚未实现TLS及完整的公网访问安全防护。

本项目用于Linux后台开发学习与工程实践。
