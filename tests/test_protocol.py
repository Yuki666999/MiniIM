import socket
import struct
import time


def encode(text):
    body = text.encode()
    return struct.pack("!I", len(body)) + body


def recv_exact(sock, size):
    data = b""

    while len(data) < size:
        chunk = sock.recv(size - len(data))

        if not chunk:
            raise ConnectionError("Connection closed")

        data += chunk

    return data


def receive(sock):
    header = recv_exact(sock, 4)
    length = struct.unpack("!I", header)[0]

    return recv_exact(sock, length).decode()


with socket.create_connection(
    ("127.0.0.1", 8091), timeout=5
) as sock:

    # 1. 普通消息测试
    sock.sendall(encode("Hello MiniIM"))
    assert receive(sock) == "Hello MiniIM"
    print("Normal test: PASS")

    # 2. 分段发送测试
    packet = encode("Fragmented message")

    sock.sendall(packet[:2])
    time.sleep(0.2)

    sock.sendall(packet[2:7])
    time.sleep(0.2)

    sock.sendall(packet[7:])

    assert receive(sock) == "Fragmented message"
    print("Half packet test: PASS")

    # 3. 合并发送多条消息
    sock.sendall(
        encode("Message A") +
        encode("Message B") +
        encode("Message C")
    )

    assert receive(sock) == "Message A"
    assert receive(sock) == "Message B"
    assert receive(sock) == "Message C"

    print("Sticky packet test: PASS")

print("All protocol tests passed!")