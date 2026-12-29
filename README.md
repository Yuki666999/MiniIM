# MiniIM

基于 C++17 和 Linux Reactor 的即时通信后台原型。支持 TCP 长连接、消息编解码、数据库认证、在线私聊、离线消息拉取、ACK 确认以及幂等消息存储。

## 技术栈

- C++17、Linux、epoll LT、非阻塞 Socket、Reactor
- MariaDB（MySQL 兼容数据库）、Redis、hiredis
- OpenSSL、PBKDF2-HMAC-SHA256
- Python 3、CMake、Git

## 系统架构

```mermaid
flowchart TD
    A[Python 聊天客户端] <-->|TCP 长度前缀协议| B[C++ 单线程 Reactor]
    B --> C[ChatRouter 业务路由]
    C --> D[MariaDB 用户与消息持久化]
    C --> E[Redis 在线状态与 TTL]
    C --> F[本地会话 Hash 表]
```

## 核心功能

- 非阻塞 TCP 长连接与 epoll LT 事件驱动；独立的读写缓冲区，处理部分发送和应用层半包、粘包。
- 4 字节网络字节序长度包头，限制最大消息体为 16 KiB。
- MariaDB 预处理语句与 RAII 资源管理；密码使用随机盐和 PBKDF2 哈希保存。
- 本地会话映射、在线消息路由；消息先持久化，再尝试在线转发。
- Redis 在线状态 TTL、客户端心跳与连接空闲超时清理。
- 离线消息主动拉取与接收者 ACK 确认。
- 通过发送者 ID 与客户端请求 ID 的联合唯一索引实现幂等写入；重复请求返回原消息 ID。

## 项目结构

```text
MiniIM/
├── src/server.cpp
├── include/
│   ├── protocol.hpp
│   ├── chat.hpp
│   ├── database.hpp
│   ├── auth.hpp
│   ├── password.hpp
│   ├── message_store.hpp
│   └── redis_client.hpp
├── client/chat_client.py
├── config/schema.sql
├── config/migration_002.sql
├── tests/
├── scripts/start.sh
├── reports/
└── CMakeLists.txt
```

## 安装依赖与数据库初始化

以 Ubuntu 22.04 为例：

```bash
sudo apt update
sudo apt install g++ cmake pkg-config mariadb-server libmariadb-dev redis-server libhiredis-dev libssl-dev python3
sudo systemctl start mariadb redis-server
sudo mysql < config/schema.sql
sudo mysql < config/migration_002.sql
```

进入 `sudo mysql` 交互界面，创建项目专用账号（将示例密码替换为自选密码）：

```sql
CREATE USER 'miniim_app'@'localhost' IDENTIFIED BY 'ReplaceWithYourOwnPassword';
GRANT SELECT, INSERT, UPDATE ON miniim.* TO 'miniim_app'@'localhost';
```

不要将实际密码提交到 Git 仓库。

## 编译与运行

```bash
cmake -S . -B build
cmake --build build -j2
bash scripts/start.sh
```

启动时输入数据库密码。服务默认监听本机 `127.0.0.1:8091`。在另外两个终端分别登录：

```bash
python3 client/chat_client.py Alice
python3 client/chat_client.py Bob
```

首次使用请先注册。

| 命令 | 功能 |
|---|---|
| `SEND Bob Hello` | 发送消息并自动生成请求 ID |
| `RETRY` | 重试当前客户端会话的上一条发送请求 |
| `PULL` | 拉取一条未确认消息 |
| `ACK ID` | 确认指定消息 |
| `PING` | 心跳续期 |
| `quit` | 退出客户端 |

## 性能测试

测试环境：Ubuntu 22.04 虚拟机，Intel Core i5-13500H，4 vCPU，约 2 GiB 内存。测试场景为已登录客户端向离线用户发送不同请求 ID 的消息，并等待持久化确认；登录与预热不计入计时。

每种并发运行三轮、每轮 1000 次请求，以下为各指标在三轮结果中的中位数：

| 并发数 | QPS | 平均延迟 (ms) | P95 (ms) | P99 (ms) |
|---:|---:|---:|---:|---:|
| 1 | 820.49 | 1.21 | 1.95 | 2.87 |
| 4 | 1001.51 | 3.50 | 6.81 | 8.32 |
| 8 | 936.77 | 7.77 | 14.97 | 18.85 |
| 16 | 963.43 | 15.61 | 28.60 | 34.96 |

三轮累计 12000 次正式请求，成功率 100%，最高单轮吞吐量 1022.08 QPS。

额外进行 16 并发、10000 次请求的连续测试：成功率 100%，893.73 QPS，平均延迟 17.03 ms，P95 30.19 ms，P99 39.05 ms，最大延迟 393.10 ms。这些指标衡量离线消息持久化确认链路，不代表在线送达吞吐量或最大长连接数。

```bash
python3 tests/benchmark.py 16 10000
python3 tests/test_integration.py
```

## 已知不足与优化方向

- 当前为单实例 Reactor，同步访问 MariaDB 与 Redis，耗时业务可能阻塞事件循环；可进一步引入业务线程池、连接池与结果回投机制。
- Redis 保存在线状态，尚未实现跨实例消息路由。
- 离线消息需主动 PULL；客户端手动重试仅限当前会话，不提供自动持久化重试或端到端恰好一次保证。
- 尚未实现 TLS、完整的登录限流和生产级公网安全措施，建议仅在本地演示和测试环境使用。

本项目用于 Linux 后台开发学习与工程实践。
