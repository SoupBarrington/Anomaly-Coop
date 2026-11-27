"""Frame intervals from the actual DX11 game loop, using disposable B1 profiles."""
import argparse
import contextlib
import hashlib
import importlib.util
import math
import re
import shutil
import struct
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

runner = Path(__file__).with_name("b1-game-pickup.py")
spec = importlib.util.spec_from_file_location("b1_game", runner)
game = importlib.util.module_from_spec(spec)
spec.loader.exec_module(game)


def equip(actor, weapon):
    actor.step("equip_pm")
    game.wait(lambda: f"gun {weapon} " in actor.step("gun"), f"{weapon} in hands")
    actor.step("perf_ammo")
    time.sleep(1)


def phase(name, shooter, observers=(), fire=True, target_id=None):
    games = [shooter, *observers]
    with ThreadPoolExecutor(max_workers=len(games)) as pool:
        work = [pool.submit(actor.step, "perf_begin " + name +
                            (" fire" if fire and actor is shooter else " watch") +
                            (" "+str(target_id) if target_id and actor is shooter else "")) for actor in games]
        for job in work:
            job.result()
    for actor in games:
        trace = actor.profile / ("perf_" + name + ".txt")
        def captured():
            if actor.process.poll() is not None:
                raise RuntimeError(f"{actor.base.name} exited during {name}; see archived game log")
            return trace.exists() and trace.stat().st_size
        game.wait(captured, str(trace), 40)
        shutil.copyfile(trace, game.ARCHIVE / (actor.base.name + "-" + trace.name))
        rows = [list(map(int, line.split())) for line in trace.read_text().splitlines()]
        skipped = sum(b[0]-a[0]-1 for a, b in zip(rows, rows[1:]))
        assert skipped == 0, ("unsampled game frames", skipped)
        times = sorted(b[1]-a[1] for a, b in zip(rows, rows[1:]) if b[1]>=800 and a[1]<=2600)
        assert times
        rounds = rows[0][2] - rows[-1][2] if actor is shooter and fire else 0
        print(f"{actor.base.name} {name} n={len(times)} p50={times[len(times)//2]} "
              f"p95={times[math.ceil(len(times)*.95)-1]} max={max(times)} "
              f"over50={sum(t>50 for t in times)} shots={rounds}", flush=True)
        if fire and actor is shooter:
            assert rows[-1][2]>=0 and rounds>0, "weapon changed or no real shot"


def target(host, populated):
    if populated:
        local = int(re.search(r"owner (\d+)", host.step("find_npc"))[1])
        host.step(f"firing_npc {local}")
    else:
        local = int(re.search(r"dog (\d+)", host.step("dog dog_weak"))[1])
        game.wait(lambda: "runtime=true" in host.step(f"inspect {local}"), "living target")
    assert "alive=true" in host.step(f"hold_dog {local}")
    host.step(f"anchor_target {local}")
    return local


def aim(actor, dog):
    def on_target():
        actor.step(f"aim_dog {dog}")
        return f"aim {dog}\n" in actor.step("aim")
    game.wait(on_target, "reticle on living target", 12)


def walk(host, client, npc, cleanup):
    host.step(f"firing_npc {npc}")
    host.step("host")
    life = int(re.search(r"life=(\d+)", host.step(f"hold_dog {npc}"))[1])
    wire = []
    def observe(kind, data):
        if kind != 37:
            return
        offset = 25
        for _ in range(data[24]):
            row_life = struct.unpack_from("<I", data, offset)[0]
            mask = data[offset + 28]
            if row_life == life:
                wire.append((time.perf_counter(), *struct.unpack_from("<fff", data, offset + 12)))
            offset += 29 + 18 * (mask & 15).bit_count()
    link = game.PickupLink(observe)
    cleanup.callback(link.close)
    game.join_from_menu(client, True, link.port)
    client.step(f"line_up {npc}")
    aim(client,npc)
    started=time.perf_counter()
    with ThreadPoolExecutor(max_workers=2) as pool:
        calls = [pool.submit(actor.step, f"perf_walk {role} {npc}") for actor,role in ((host,"drive"),(client,"watch"))]
        for job in calls:
            job.result()
    for actor in (host,client):
        trace = actor.profile/"perf_walk.txt"
        game.wait(lambda: trace.exists() and trace.stat().st_size, "walk samples")
        shutil.copyfile(trace, game.ARCHIVE/(actor.base.name+"-walk.txt"))
        rows = [list(map(float,line.split())) for line in trace.read_text().splitlines()]
        rows = [row for row in rows if 1100<=row[1]<=2900]
        gaps = [b[1]-a[1] for a,b in zip(rows,rows[1:])]
        assert all(b[0]==a[0]+1 for a,b in zip(rows,rows[1:]))
        distance = math.dist(rows[0][2:],rows[-1][2:])
        stopped = sum(math.dist(a[2:],b[2:])<.0001 for a,b in zip(rows,rows[1:]))
        print(f"{actor.base.name} walk frames={len(gaps)} stationary={stopped} "
              f"percent={100*stopped/len(gaps):.1f} distance={distance:.2f}m max_frame={max(gaps)}ms",flush=True)
        assert distance>1.5, "walk fixture obstructed"
    samples=[point for point in wire if started<=point[0]<=started+4.3]
    gaps=sorted((b[0]-a[0])*1000 for a,b in zip(samples,samples[1:]))
    assert gaps, "no NPC presentation packets"
    print(f"wire samples={len(samples)} median={gaps[len(gaps)//2]:.1f}ms "
          f"p95={gaps[math.ceil(.95*len(gaps))-1]:.1f}ms max={max(gaps):.1f}ms",flush=True)
    (game.ARCHIVE/"walk-wire.txt").write_text("\n".join(" ".join(map(str,point)) for point in samples))
    host.step("leave")
    client.status_until("status Idle")


def run():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--weapon", choices=("wpn_mp5","wpn_pm","wpn_bm16"), default="wpn_mp5")
    area = parser.add_mutually_exclusive_group()
    area.add_argument("--populated", action="store_true")
    area.add_argument("--motion-only", action="store_true")
    args = parser.parse_args()
    # The common B1 fixture uses this option for both equipment and the admission kit.
    if "--weapon" not in sys.argv:
        sys.argv.extend(["--weapon", args.weapon])
    game.ARCHIVE.mkdir()
    print(game.ARCHIVE, flush=True)
    with contextlib.ExitStack() as cleanup:
        host, client = game.Game("Game"), game.Game("Game copy")
        for actor in (host, client):
            cleanup.callback(actor.close)
        exe = host.base/"bin/AnomalyDX11AVX.exe"
        print("exe", hashlib.sha256(exe.read_bytes()).hexdigest(), flush=True)
        print("weapon", args.weapon, flush=True)
        host.start()
        host.step("load")
        time.sleep(14)
        host.step("resume", 100)
        host.step("perf_safe")
        npc = int(re.search(r"owner (\d+)",host.step("find_npc"))[1])
        if args.motion_only:
            host.step("quiet_site")
            client.start()
            return walk(host, client, npc, cleanup)
        if args.populated:
            population=host.step("perf_population")
            count=int(re.search(r"nearby stalkers=(\d+)",population)[1])
            assert count>=2, "save does not cover a populated area"
            print(f"populated control: {count} living stalkers within 60m",flush=True)
        else:
            host.step("quiet_site")
        host.step("perf_weapon")
        equip(host, args.weapon)
        host.step("perf_sky")
        phase("solo_idle", host, fire=False)
        phase("solo_first", host)
        phase("solo_repeat", host)
        host.step("perf_ammo")
        host.step(f"firing_npc {npc}")
        host.step(f"hold_dog {npc}")
        host.step(f"line_up {npc}")
        time.sleep(.8)
        aim(host,npc)
        def solo_health():
            return float(re.search(r"health=([-\d.]+)",host.step(f"dog_state {npc}"))[1])
        initial = solo_health()
        phase("solo_target", host, target_id=npc)
        if solo_health()>=initial:
            host.step(f"line_up_again {npc}")
            aim(host,npc)
            phase("solo_target_retry", host, target_id=npc)
        print("solo target", initial, "->", solo_health(), flush=True)
        assert solo_health()<initial, "missing solo impact"
        client.start()
        dog = target(host, args.populated)
        host.step("host")
        life = int(re.search(r"life=(\d+)", host.step(f"hold_dog {dog}"))[1])
        assert life
        def confirmed_hit():
            return re.search(rf"coop shot contact number=\d+ life={life}\b", host.log())
        game.join_from_menu(client, True)
        client.step("perf_safe")
        equip(client, args.weapon)
        client.step(f"line_up {dog}")
        client.step("perf_sky")
        phase("coop_idle", client, [host], False)
        phase("client_first", client, [host])
        phase("client_repeat", client, [host])
        client.step("perf_ammo")
        aim(client,dog)
        time.sleep(.5)
        phase("target_idle", client, [host], fire=False, target_id=dog)
        phase("client_target", client, [host], target_id=dog)
        host.step("status")
        if not confirmed_hit():
            client.step(f"line_up_again {dog}")
            aim(client,dog)
            phase("client_target_retry", client, [host], target_id=dog)
            host.step("status")
        assert confirmed_hit(), f"missing confirmed host impact on life {life}"
        print(f"confirmed host contact life={life}", flush=True)
        host.step("perf_ammo")
        host.step("perf_sky")
        phase("host_air", host, [client])
        host.status_until(game.IN_MAP)
        client.status_until(game.IN_MAP)
        host.step("leave")
        client.status_until("status Idle")


if __name__ == "__main__":
    run()
