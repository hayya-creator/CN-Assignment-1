import socket
import sys
import time


def test_web_server(host: str = "127.0.0.1", port: int = 8080) -> None:
    print(f"Testing web server at {host}:{port}...")

    # 1. Rapid connections sending partial/abrupt data then closing
    for i in range(25):
        try:
            with socket.create_connection((host, port), timeout=2.0) as s:
                s.sendall(b"GET / HTTP/1.0\r\nHost: localhost\r\n")
                time.sleep(0.02)
        except OSError as exc:
            print(f"[!] Connection {i} failed / server stopped responding: {exc}")
            return

    # 2. Oversized header / boundary test
    try:
        with socket.create_connection((host, port), timeout=2.0) as s:
            payload = b"GET / HTTP/1.0\r\nX-Pad: " + (b"A" * 16384) + b"\r\n\r\n"
            s.sendall(payload)
            data = s.recv(4096)
            print(f"Oversized header response ({len(data)} bytes): {data[:120]!r}")
    except OSError as exc:
        print(f"[!] Server error or crash on oversized header: {exc}")
        return

    # 3. Check if server is still alive afterward
    try:
        with socket.create_connection((host, port), timeout=2.0) as s:
            s.sendall(b"GET / HTTP/1.0\r\n\r\n")
            resp = s.recv(1024)
            print(f"Follow-up health check ({len(resp)} bytes): {resp.splitlines()[0] if resp else b'empty'}")
    except OSError as exc:
        print(f"[!] Server no longer accepting connections: {exc}")


def test_daytime_server(host: str = "127.0.0.1", port: int = 1313) -> None:
    print(f"Testing daytime server at {host}:{port}...")
    for i in range(25):
        try:
            with socket.create_connection((host, port), timeout=2.0) as s:
                s.sendall(b"\x00\xff\r\n")
                data = s.recv(256)
                if i == 0:
                    print(f"Sample response: {data!r}")
        except OSError as exc:
            print(f"[!] Daytime server stopped responding on attempt {i}: {exc}")
            return
    print("Daytime server remained responsive across all test connections.")


if __name__ == "__main__":
    mode = sys.argv[1].lower() if len(sys.argv) > 1 else "web"
    if mode == "daytime":
        test_daytime_server()
    else:
        test_web_server()