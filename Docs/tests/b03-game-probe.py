"""Protocol 7 real-host Lua validation and transfer, without committing test profiles."""
import importlib.util
import json
from pathlib import Path
import socket
import struct
import time
import uuid

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('world_probe', Path(__file__).with_name('b02-game-probe.py'))
wire = importlib.util.module_from_spec(spec)
spec.loader.exec_module(wire)
configs = json.loads((ROOT / '.graphify-build/b03-lua-tests/configs.json').read_text())

def string(value):
    data = value.encode('ascii')
    return struct.pack('<H', len(data)) + data

def open_choice():
    s = socket.create_connection(('127.0.0.1', 5447), 5)
    s.settimeout(30)
    s.sendall(wire.frame(1, struct.pack('<H', 7)) + wire.frame(12, uuid.uuid4().hex.encode()))
    _, welcome = wire.receive(s, 13)
    level = welcome[34:].decode()
    _, request = wire.receive(s, 21)
    assert len(request) == 1 and 1 <= request[0] <= 3
    eco = request[0]
    locations = configs['plugins/new_game_start_locations.ltx']
    candidates = [(f, spawn) for f in ('stalker', 'army', 'bandit', 'csky', 'dolg', 'freedom', 'ecolog', 'killer', 'monolith')
                  for spawn, value in locations.get(f + '_start_locations', {}).items()
                  if value.split(',')[0].strip() == level and spawn in locations]
    assert candidates, 'No supported start on host map'
    faction, spawn = candidates[0]
    rules = configs['items/settings/new_game_loadouts.ltx'][faction + '_loadout']
    base, all_items = [], []
    for item, value in rules.items():
        parts = [p.strip() for p in value.split(',')]
        if len(parts) > 3 and eco > int(parts[3]):
            continue
        all_items += [item] * int(parts[1])
        if parts[0] == 'false':
            base += [item] * int(parts[1])
    print(f'host level={level} economy={eco} faction={faction} spawn={spawn}', flush=True)
    return s, faction, spawn, ','.join(sorted(base)), ','.join(sorted(all_items))

def choice(faction, spawn, gear):
    return b''.join(string(v) for v in ('CoopProbe', faction, spawn, 'ui_inGame2_no_data', gear))

for case in ('wrong_start', 'over_budget', 'valid'):
    s, faction, spawn, gear, expensive = open_choice()
    with s:
        if case == 'wrong_start':
            spawn = 'not_a_real_start'
        if case == 'over_budget':
            gear = expensive
        payload = choice(faction, spawn, gear)
        assert len(payload) < 2048
        s.sendall(wire.frame(22, payload))
        if case != 'valid':
            try:
                kind, body = wire.receive(s)
                assert kind == 4, f'invalid choice accepted: {kind}'
            except (EOFError, ConnectionResetError):
                pass
            print('PASS rejected ' + case, flush=True)
        else:
            _, accepted = wire.receive(s, 23)
            assert accepted[:len(payload)] == payload and accepted[-1] == 0
            wire.pair(s)
            s.sendall(wire.frame(18) + wire.frame(19))
            _, body = wire.receive(s, 20)
            assert not body
            s.sendall(wire.frame(7))
            print('PASS Lua validated choice, snapshot transfer and loaded boundary; no test profile committed', flush=True)
    time.sleep(1)
print('DONE B0.3 host probe; actual UI/application/replica remain game acceptance', flush=True)
