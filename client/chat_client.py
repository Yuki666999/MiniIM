import socket
import struct
import threading
import sys
import getpass


def encode(text):
    body = text.encode("utf-8")

    return struct.pack("!I", len(body)) + body


def recv_exact(sock, size):
    data = b""

    while len(data) < size:
        chunk = sock.recv(size - len(data))

        if not chunk:
            raise ConnectionError("Server disconnected")

        data += chunk

    return data


def receive(sock):
    header = recv_exact(sock, 4)
    length = struct.unpack("!I", header)[0]

    if not 1 <= length <= 16384:
        raise ValueError("Invalid packet length")

    return recv_exact(sock, length).decode("utf-8")


def receive_loop(sock):
    while True:
        try:
            message = receive(sock)

            print("\n[Server]", message, flush=True)

        except (OSError, ConnectionError, ValueError):
            print("\nConnection closed.")
            break


def main():
    if len(sys.argv) != 2:
        print("Usage: python3 chat_client.py USERNAME")
        return

    username = sys.argv[1]

    with socket.create_connection(
        ("127.0.0.1", 8091), timeout=5
    ) as sock:

        # 登录
        register = input("Register new user? [y/N]: ")

        password = getpass.getpass("Password: ")

        if register.lower() == "y":
            sock.sendall(
            encode(f"REGISTER {username} {password}")
            )

            result = receive(sock)
            print(result)

            if result != "OK REGISTER":
                return

            sock.sendall(
                encode(f"LOGIN {username} {password}")
            )

        result = receive(sock)
        print(result)

        if result != "OK LOGIN":
            return

        # 长连接不使用登录阶段的超时
        sock.settimeout(None)

        # 启动接收线程
        receiver = threading.Thread(
            target=receive_loop,
            args=(sock,),
            daemon=True
        )

        receiver.start()

        print("Usage: SEND USERNAME MESSAGE")
        print("Input quit to exit.")

        while True:
            try:
                command = input("> ")

                if command == "quit":
                    break

                if not command:
                    continue

                sock.sendall(encode(command))

            except (KeyboardInterrupt, EOFError, OSError):
                break


if __name__ == "__main__":
    main()