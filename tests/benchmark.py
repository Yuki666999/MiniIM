import socket
import struct
import time
import uuid
import sys
import math
import threading
import statistics
from concurrent.futures import ThreadPoolExecutor


def request(sock, text):
    body = text.encode()
    sock.sendall(struct.pack("!I", len(body)) + body)

    def read_exact(size):
        data = b""

        while len(data) < size:
            chunk = sock.recv(size - len(data))

            if not chunk:
                raise ConnectionError("Disconnected")

            data += chunk

        return data

    size = struct.unpack("!I", read_exact(4))[0]

    if not 1 <= size <= 16384:
        raise ValueError("Invalid response")

    return read_exact(size).decode()


def connect():
    return socket.create_connection(
        ("127.0.0.1", 8091), timeout=20
    )


def require(actual, expected):
    if actual != expected:
        raise RuntimeError(
            f"Expected {expected}, got {actual}"
        )


def percentile(values, p):
    if not values:
        return 0

    index = max(0, math.ceil(len(values) * p) - 1)
    return sorted(values)[index]


def benchmark(concurrency, total):
    suffix = uuid.uuid4().hex[:10]
    receiver = "bench_r_" + suffix
    password = "BenchPassword123"

    clients = []

    try:
        # Prepare an offline receiver
        with connect() as sock:
            require(
                request(sock, f"REGISTER {receiver} {password}"),
                "OK REGISTER"
            )

        # Register and login before timing
        for i in range(concurrency):
            sock = connect()
            clients.append(sock)

            username = f"b{i}_{suffix}"

            require(
                request(sock, f"REGISTER {username} {password}"),
                "OK REGISTER"
            )

            require(
                request(sock, f"LOGIN {username} {password}"),
                "OK LOGIN"
            )

            # Warm up
            for j in range(3):
                result = request(
                    sock,
                    f"SENDID warmup_{j} {receiver} Warmup"
                )

                assert result.startswith("OK STORED ")

        print("Warmup completed", flush=True)

        gate = threading.Event()
        ready = threading.Barrier(concurrency + 1)

        def worker(index):
            sock = clients[index]
            count = total // concurrency

            if index < total % concurrency:
                count += 1

            latencies = []
            errors = 0

            ready.wait()
            gate.wait()

            for j in range(count):
                try:
                    begin = time.perf_counter()

                    response = request(
                        sock,
                        f"SENDID req_{j} {receiver} BenchmarkMessage"
                    )

                    elapsed = (
                        time.perf_counter() - begin
                    ) * 1000

                    if response.startswith("OK STORED "):
                        latencies.append(elapsed)
                    else:
                        errors += 1

                except (OSError, ValueError):
                    errors += count - j
                    break

            return latencies, errors

        with ThreadPoolExecutor(
            max_workers=concurrency
        ) as executor:

            tasks = [
                executor.submit(worker, i)
                for i in range(concurrency)
            ]

            ready.wait()

            start = time.perf_counter()
            gate.set()

            results = [task.result() for task in tasks]

            duration = time.perf_counter() - start

        latencies = []
        errors = 0

        for records, failed in results:
            latencies.extend(records)
            errors += failed

        success = len(latencies)

        print("\n------ MiniIM Benchmark ------")
        print("Concurrency:", concurrency)
        print("Total requests:", total)
        print("Successful requests:", success)
        print("Failed requests:", errors)
        print(f"Success rate: {success / total * 100:.2f}%")
        print(f"QPS: {success / duration:.2f}")

        if latencies:
            print(f"Average: {statistics.mean(latencies):.2f} ms")
            print(f"P50: {percentile(latencies, 0.50):.2f} ms")
            print(f"P95: {percentile(latencies, 0.95):.2f} ms")
            print(f"P99: {percentile(latencies, 0.99):.2f} ms")
            print(f"Maximum: {max(latencies):.2f} ms")

    finally:
        for sock in clients:
            sock.close()


if __name__ == "__main__":
    if len(sys.argv) != 3:
        print("Usage: python3 benchmark.py CONCURRENCY TOTAL")
        sys.exit(1)

    concurrency = int(sys.argv[1])
    total = int(sys.argv[2])

    if concurrency < 1 or total < concurrency:
        raise ValueError("Invalid benchmark parameters")

    benchmark(concurrency, total)