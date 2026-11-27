"""Run against an already loaded game hosting slice-a (no world mutation)."""
import socket
import struct
import subprocess
import pathlib
import time

PROBE = pathlib.Path(__file__).resolve().parents[1] / "stage3-probe.ps1"


def connect():
    connection = socket.create_connection(("127.0.0.1", 5447), timeout=3)
    connection.settimeout(13)
    return connection


def frame(kind, body=b""):
    return struct.pack("<HH", len(body), kind) + body


def recovery():
    result = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", str(PROBE)],
                            capture_output=True, timeout=10)
    if result.returncode:
        raise RuntimeError(result.stdout)


with connect() as connection:
    start = time.monotonic()
    assert connection.recv(1) == b"", "silent handshake did not close"
    elapsed = time.monotonic() - start
    assert 9 <= elapsed <= 13, f"unexpected timeout {elapsed}"
print(f"PASS silent peer released after {elapsed:.2f}s")
recovery()
for size in (1, 3, 5):
    with connect() as connection:
        connection.sendall(frame(1, b"\x02\x00")[:size])
        connection.shutdown(socket.SHUT_WR)
        assert connection.recv(1) == b"", "partial frame kept alive"
    recovery()
    print(f"PASS partial frame EOF bytes={size}, subsequent join succeeds")
with connect() as connection:
    connection.sendall(frame(1, b"\x63\x00"))
    time.sleep(0.1)
    name = b"l01_escape"
    connection.sendall(frame(2, struct.pack("<H",len(name))+name+bytes(8192)))
    connection.shutdown(socket.SHUT_WR)
    response = b""
    while len(response) < 6:
        part = connection.recv(6-len(response))
        assert part, "truncated refusal"
        response += part
    assert response == frame(4,b"\x01\x00"), response
recovery()
print("PASS late Join after bad Hello preserves Refuse; subsequent join succeeds")
with connect() as connection:
    connection.sendall(frame(1,b"\x02\x00"))
    connection.sendall(frame(2,struct.pack("<H",len(name))+name+b"\xff"*8192))
    assert connection.recv(1)==b"", "exhausted namespace accepted"
recovery()
print("PASS exhausted advertised namespace closes cleanly; subsequent join succeeds")
print("DONE six actual-game fault scenarios")
