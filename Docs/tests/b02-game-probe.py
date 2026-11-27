"""Protocol 6 world transfer probe against a real, loaded game host.
Receives the real snapshot; does not claim to load an engine world itself.
"""
import argparse
import socket
import struct
import time
import uuid
import zlib


def frame(kind, body=b""):
    return struct.pack("<HH", len(body), kind) + body


def exact(s, size):
    result = bytearray()
    while len(result) < size:
        data = s.recv(size - len(result))
        if not data:
            raise EOFError("truncated frame")
        result.extend(data)
    return result


def receive(s, expected=None):
    while True:
        size, kind = struct.unpack("<HH", exact(s, 4))
        assert size <= 8258, "oversized frame"
        body = exact(s, size)
        if kind == 14:
            assert not body
            s.sendall(frame(14))
            continue
        if expected is not None:
            assert kind == expected, (kind, expected)
        return kind, body


def open_menu(port):
    s = socket.create_connection(("127.0.0.1", port), 5)
    s.settimeout(30)
    s.sendall(frame(1, struct.pack("<H", 6)) + frame(12, uuid.uuid4().hex.encode()))
    _, offer = receive(s, 13)
    assert len(offer) >= 35 and len(offer) == 34 + struct.unpack_from("<H", offer, 32)[0]
    print("host map:", offer[34:].decode(), flush=True)
    return s


def pair(s, expected_scope=None, file_count=2):
    assert file_count in (2, 3)
    prefix = 8 * file_count
    _, manifest = receive(s, 15)
    if expected_scope is not None:
        assert len(manifest) == 16 + prefix + 42 and bytes(manifest[:16]) == expected_scope, "snapshot scope mismatch"
        manifest = manifest[16:]
    assert len(manifest) == prefix + 42
    name = manifest[prefix:].decode("ascii")
    assert name.startswith("coop_boot_") and all(c in "0123456789abcdef" for c in name[10:])
    sizes, hashes = [], []
    for i in range(file_count):
        size, crc = struct.unpack_from("<II", manifest, i * 8)
        assert 0 < size <= (8 if i == 2 else 64) * 1024 * 1024
        sizes.append(size)
        hashes.append(crc)
    result = []
    for i in range(file_count):
        data = bytearray()
        while len(data) < sizes[i]:
            _, chunk = receive(s, 16)
            assert 5 < len(chunk) <= 4101 and chunk[0] == i
            assert struct.unpack_from("<I", chunk, 1)[0] == len(data)
            data.extend(chunk[5:])
            assert len(data) <= sizes[i]
        assert zlib.crc32(data) == hashes[i], "CRC mismatch"
        result.append(data)
    _, end = receive(s, 17)
    assert not end
    assert struct.unpack_from("<II", result[0]) == (0xffffffff, 6)
    print("PASS coherent framing and CRC: sizes=" + str(sizes), flush=True)
    return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--port", type=int, default=5447)
    args = parser.parse_args()
    with open_menu(args.port) as s:
        pair(s)
        with socket.create_connection(("127.0.0.1", args.port), 5) as third:
            third.settimeout(5)
            _, reason = receive(third, 4)
            assert struct.unpack("<H", reason)[0] == 3
        print("PASS waiting client reserves connection slot", flush=True)
        s.sendall(frame(18))
        # Engine loader can stop OnFrame/heartbeats for longer than 30 seconds.
        time.sleep(35)
        s.sendall(frame(19))
        _, body = receive(s, 20)
        assert not body
        print("PASS 35-second loading silence and loaded acknowledgement (simulated loader)", flush=True)
        s.sendall(frame(7))
    time.sleep(2)
    with open_menu(args.port) as s:
        receive(s, 15)
        # Close in the middle of the stream; reconnect must start a fresh pair.
    time.sleep(2)
    with open_menu(args.port) as s:
        pair(s)
        s.sendall(frame(7))
    print("PASS stream interruption and fresh reconnect", flush=True)
    print("DONE B0.2 real-host transport probe; actual engine loading requires two-game acceptance", flush=True)


if __name__ == "__main__":
    main()
