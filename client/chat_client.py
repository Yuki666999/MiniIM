import socket
import struct
import threading
import sys
import getpass
import uuid


def encode(text):
    body = text.encode("utf-8")

    if not 1 <= len(body) <= 16384:
        raise ValueError("Invalid message length")

    return struct.pack("!I", len(body)) + body


def recv_exact(sock, size):
    data = b""

    while len(data) < size:
        chunk = sock.recv(size - len(data))

        if not chunk:
            raise ConnectionError("Disconnected")

        data += chunk

    return data


def receive(sock):
    header = recv_exact(sock, 4)
    length = struct.unpack("!I", header)[0]

    if not 1 <= length <= 16384:
        raise ValueError("Invalid packet length")

    return recv_exact(sock, length).decode("utf-8")


def receive_loop(sock, stop):
    while not stop.is_set():
        try:
            message = receive(sock)

            if message != "PONG":
                print("\n[Server]", message, flush=True)

        except (OSError, ValueError):
            print("\nConnection closed.")
            stop.set()
            break


def heartbeat_loop(sock, lock, stop):
    while not stop.wait(15):
        try:
            with lock:
                sock.sendall(encode("PING"))

        except OSError:
            stop.set()
            break


def main():
    if len(sys.argv) != 2:
        print("Usage: python3 chat_client.py USERNAME")
        return

    username = sys.argv[1]

    register = input("Register new user? [y/N]: ")
    password = getpass.getpass("Password: ")

    with socket.create_connection(
        ("127.0.0.1", 8091), timeout=10
    ) as sock:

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

        del password

        result = receive(sock)
        print(result)

        if result != "OK LOGIN":
            return

        sock.settimeout(None)

        stop = threading.Event()
        lock = threading.Lock()

        threading.Thread(
            target=receive_loop,
            args=(sock, stop),
            daemon=True
        ).start()

        threading.Thread(
            target=heartbeat_loop,
            args=(sock, lock, stop),
            daemon=True
        ).start()

        print("Usage: SEND USERNAME MESSAGE")
        print("Commands: PULL, ACK ID, RETRY, quit")
        print("Automatic heartbeat enabled.")

        last_send = None

        try:
            while not stop.is_set():
                command = input("> ")

                if command == "quit" or stop.is_set():
                    break

                if not command:
                    continue

                if command.startswith("SEND "):
                    parts = command.split(" ", 2)

                    if len(parts) != 3 or not parts[1] or not parts[2]:
                        print("Usage: SEND USERNAME MESSAGE")
                        continue

                    request_id = uuid.uuid4().hex

                    command = (
                        f"SENDID {request_id} "
                        f"{parts[1]} {parts[2]}"
                    )

                    last_send = command

                    print("Request ID:", request_id)

                elif command.startswith("SENDID "):
                    last_send = command

                elif command == "RETRY":
                    if last_send is None:
                        print("No message to retry")
                        continue

                    command = last_send
                    print("Retrying last message")

                try:
                    packet = encode(command)
                except ValueError as e:
                    print(e)
                    continue

                with lock:
                    sock.sendall(packet)

        except (KeyboardInterrupt, EOFError, OSError):
            pass

        finally:
            stop.set()

            try:
                sock.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass


if __name__ == "__main__":
    main()
