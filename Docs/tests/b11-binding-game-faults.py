"""Real protocol-8 host: old version, interrupted snapshot, fresh reconnect."""
import importlib.util
from pathlib import Path
import socket
import struct
import time

spec = importlib.util.spec_from_file_location('probe', Path(__file__).with_name('b11-binding-game-probe.py'))
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)
wire = probe.wire

with socket.create_connection(('127.0.0.1', 5447), 5) as s:
    s.settimeout(10)
    s.sendall(wire.frame(1, struct.pack('<H', 8)))
    _, reason = wire.receive(s, 4)
    assert struct.unpack('<H', reason)[0] == 1
print('PASS protocol 8 refused by real host', flush=True)
time.sleep(1)

s, faction, spawn, gear, _, scope = probe.open_choice()
with s:
    payload = probe.choice(faction, spawn, gear)
    s.sendall(wire.frame(22, payload))
    wire.receive(s, 23)
    _, manifest = wire.receive(s, 15)
    assert len(manifest) == 82 and bytes(manifest[:16]) == scope
    _, chunk = wire.receive(s, 16)
    assert len(chunk) > 5 and chunk[0] == 0
    # Close with an incomplete stream: no WorldLoaded/CharacterReady/profile commit.
print('PASS interrupted snapshot after first chunk', flush=True)
time.sleep(2)

s, faction, spawn, gear, _, again = probe.open_choice()
with s:
    assert again == scope
    s.sendall(wire.frame(22, probe.choice(faction, spawn, gear)))
    wire.receive(s, 23)
    files = wire.pair(s, again, file_count=3)
    probe.binding_wire.validate_table(files[2])
    s.sendall(wire.frame(18) + wire.frame(19))
    _, body = wire.receive(s, 20)
    assert not body
    s.sendall(wire.frame(7))
print('PASS reconnect kept Scope and transferred a complete fresh snapshot', flush=True)
print('DONE B1.1 real-host faults; no test character profile committed', flush=True)
