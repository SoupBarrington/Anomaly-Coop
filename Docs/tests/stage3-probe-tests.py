"""Exercise the external probe against controlled complete/truncated/wrong replies."""
import pathlib
import socket
import struct
import subprocess
import threading

PROBE = pathlib.Path(__file__).resolve().parents[1] / "stage3-probe.ps1"


def exact(connection, size):
    data = b""
    while len(data) < size:
        part = connection.recv(size - len(data))
        if not part:
            raise RuntimeError("unexpected EOF in test client")
        data += part
    return data


def read_frame(connection):
    length, kind = struct.unpack("<HH", exact(connection, 4))
    return kind, exact(connection, length)


def case(name, reply, expected_code, args=(), valid_welcome=False):
    errors = []
    with socket.socket() as server:
        server.bind(("127.0.0.1", 0))
        server.listen(1)
        server.settimeout(10)

        def serve():
            try:
                with server.accept()[0] as connection:
                    connection.settimeout(10)
                    read_frame(connection)
                    if "protocol" not in args:
                        read_frame(connection)
                    connection.sendall(reply)
                    if valid_welcome:
                        assert read_frame(connection) == (9, reply[-4:]), "expected client IdReady"
                        connection.sendall(struct.pack("<HH",4,9)+reply[-4:])
                        assert read_frame(connection) == (7, b""), "expected Leave"
                    connection.shutdown(socket.SHUT_WR)
            except Exception as error:
                errors.append(error)

        thread = threading.Thread(target=serve)
        thread.start()
        result = subprocess.run(
            ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(PROBE),
             "-Port", str(server.getsockname()[1]), *args],
            capture_output=True, timeout=15,
        )
        thread.join(11)
        if errors or thread.is_alive() or result.returncode != expected_code:
            raise RuntimeError(f"{name}: code={result.returncode} errors={errors} output={result.stdout!r}")
        print(f"PASS {name} exit={expected_code}")


welcome = struct.pack("<9H", 14, 3, 2, 1, 1, 1, 2, 10, 11)
case("valid Welcome and Leave", welcome, 0, valid_welcome=True)
case("truncated header", welcome[:3], 1)
case("truncated body", welcome[:-1], 1)
case("unexpected refusal", struct.pack("<3H", 2, 4, 1), 1)
case("expected refusal", struct.pack("<3H", 2, 4, 1), 0, ("-Version", "99", "-Expect", "protocol"))
case("wrong map owner", struct.pack("<9H", 14, 3, 2, 1, 1, 2, 2, 10, 11), 1)
case("oversized response", struct.pack("<2H", 8259, 3), 1)
print("DONE 7 probe checks")
