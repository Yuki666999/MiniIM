import socket
import struct
import uuid
import time
import subprocess


def connect():
    return socket.create_connection(
        ("127.0.0.1", 8091), timeout=10
    )


def send(sock, text):
    body = text.encode()
    sock.sendall(struct.pack("!I", len(body)) + body)


def recv_exact(sock, size):
    data = b""

    while len(data) < size:
        chunk = sock.recv(size - len(data))

        if not chunk:
            raise ConnectionError("Disconnected")

        data += chunk

    return data


def receive(sock):
    length = struct.unpack("!I", recv_exact(sock, 4))[0]

    if not 1 <= length <= 16384:
        raise ValueError("Invalid packet length")

    return recv_exact(sock, length).decode()


def request(sock, text):
    send(sock, text)
    return receive(sock)


def check(name, actual, expected):
    assert actual == expected, (actual, expected)
    print(name + ": PASS", flush=True)


def wait_offline(username):
    deadline = time.monotonic() + 5

    while time.monotonic() < deadline:
        result = subprocess.check_output(
            ["redis-cli", "EXISTS", "miniim:online:" + username],
            text=True
        ).strip()

        if result == "0":
            return

        time.sleep(0.1)

    raise AssertionError("Presence was not cleared")


def main():
    suffix = uuid.uuid4().hex[:10]
    alice_name = "qa_a_" + suffix
    bob_name = "qa_b_" + suffix
    password = "TestPassword123"

    with connect() as alice:

        check(
            "Alice register",
            request(alice, f"REGISTER {alice_name} {password}"),
            "OK REGISTER"
        )

        check(
            "Wrong password rejection",
            request(alice, f"LOGIN {alice_name} WrongPassword"),
            "ERROR Invalid credentials"
        )

        check(
            "Alice login",
            request(alice, f"LOGIN {alice_name} {password}"),
            "OK LOGIN"
        )

        with connect() as bob:

            check(
                "Bob register",
                request(bob, f"REGISTER {bob_name} {password}"),
                "OK REGISTER"
            )

            check(
                "Bob login",
                request(bob, f"LOGIN {bob_name} {password}"),
                "OK LOGIN"
            )

            check("Heartbeat", request(bob, "PING"), "PONG")

            command = f"SENDID test001 {bob_name} Hello"

            response = request(alice, command)
            assert response.startswith("OK STORED ")
            message_id = response.split()[-1]

            check(
                "Online messaging",
                receive(bob),
                f"MSG {message_id} {alice_name} Hello"
            )

            check(
                "Idempotent retry",
                request(alice, command),
                response
            )

            check(
                "Request ID conflict",
                request(alice,
                        f"SENDID test001 {bob_name} Other"),
                "ERROR Request ID conflict"
            )

            check(
                "ACK permission",
                request(alice, f"ACK {message_id}"),
                "ERROR Message not found or already acked"
            )

            check(
                "Message ACK",
                request(bob, f"ACK {message_id}"),
                f"OK ACK {message_id}"
            )

            check(
                "No pending message",
                request(bob, "PULL"),
                "OK NO_MESSAGE"
            )

        wait_offline(bob_name)
        print("Redis disconnect cleanup: PASS")

        response = request(
            alice,
            f"SENDID test002 {bob_name} OfflineHello"
        )

        assert response.startswith("OK STORED ")
        offline_id = response.split()[-1]

        print("Offline message storage: PASS")

        with connect() as bob:

            check(
                "Bob reconnect",
                request(bob, f"LOGIN {bob_name} {password}"),
                "OK LOGIN"
            )

            check(
                "Offline message pull",
                request(bob, "PULL"),
                f"MSG {offline_id} {alice_name} OfflineHello"
            )

            check(
                "Offline message ACK",
                request(bob, f"ACK {offline_id}"),
                f"OK ACK {offline_id}"
            )

            check(
                "Pending queue empty",
                request(bob, "PULL"),
                "OK NO_MESSAGE"
            )

    print("\nALL INTEGRATION TESTS PASSED!")


if __name__ == "__main__":
    main()