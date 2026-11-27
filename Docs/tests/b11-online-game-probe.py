"""Protocol 10 real-host Lua validation and transfer, without committing test profiles."""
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
binding_spec = importlib.util.spec_from_file_location('binding_wire', Path(__file__).with_name('b11-online-wire.py'))
binding_wire = importlib.util.module_from_spec(binding_spec)
binding_spec.loader.exec_module(binding_wire)
configs = json.loads((ROOT / '.graphify-build/b03-lua-tests/configs.json').read_text())

def string(value):
    data = value.encode('ascii')
    return struct.pack('<H', len(data)) + data

scopes = []

def open_choice():
    s = socket.create_connection(('127.0.0.1', 5447), 5)
    s.settimeout(30)
    s.sendall(wire.frame(1, struct.pack('<H', 10)) + wire.frame(12, uuid.uuid4().hex.encode()))
    _, welcome = wire.receive(s, 13)
    length = struct.unpack_from('<H', welcome, 32)[0]
    assert 0 < length <= 64 and len(welcome) == 50 + length
    level = welcome[34:34+length].decode()
    scope = bytes(welcome[34+length:])
    session, map_id, epoch = struct.unpack('<QII', scope)
    assert session and map_id == 1 and epoch == 1
    if scopes:
        assert scope == scopes[-1], 'host scope changed on peer reconnect'
    scopes.append(scope)
    print(f'world_scope={session:016x}/{map_id}/{epoch}', flush=True)
    _, request = wire.receive(s, 21)
    assert len(request) == 1 and 1 <= request[0] <= 3
    eco = request[0]
    locations = configs['plugins/new_game_start_locations.ltx']
    candidates = [(f, spawn) for f in ('stalker', 'army', 'bandit', 'csky', 'dolg', 'freedom', 'ecolog', 'killer', 'monolith')
                  for spawn, value in locations.get(f + '_start_locations', {}).items()
                  if {'pole_stalker_village':'y04_pole','pole_bandit_base':'y04_pole'}.get(spawn,value.split(',')[0].strip()) == level and spawn in locations]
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
    return s, faction, spawn, ','.join(sorted(base)), ','.join(sorted(all_items)), scope

def choice(faction, spawn, gear):
    return b''.join(string(v) for v in ('CoopProbe', faction, spawn, 'ui_inGame2_no_data', gear))

def main():
    for case in ('wrong_start', 'over_budget', 'valid'):
        s, faction, spawn, gear, expensive, scope = open_choice()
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
                files = wire.pair(s, scope, file_count=3)
                binding_wire.validate_table(files[2])
                s.sendall(wire.frame(18) + wire.frame(19))
                _, body = wire.receive(s, 20)
                assert not body
                s.sendall(wire.frame(7))
                print('PASS Lua validated choice, snapshot transfer and loaded boundary; no test profile committed', flush=True)
        time.sleep(1)
    print('DONE B1.1 online manifest host probe; actual materialization is not applied yet', flush=True)


if __name__ == '__main__':
    main()
