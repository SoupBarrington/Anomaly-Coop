"""Exercise B1 pickup via two real Anomaly processes and isolated appdata."""
import contextlib
from concurrent.futures import ThreadPoolExecutor
import math
import os
import re
import shutil
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path
from b1_pickup_link import PickupLink

ROOT = Path(__file__).resolve().parents[2]
TESTS = Path(__file__).parent
ARCHIVE = ROOT / ".graphify-build" / ("b13-game-" + datetime.now().strftime("%Y%m%d-%H%M%S"))
session_source = ROOT / "Engine/xray-monolith/src/xrGame/coop_session.cpp"
source_protocol = re.search(rb"\bCOOP_PROTO\s*=\s*(\d+)\s*;", session_source.read_bytes()).group(1)
expected_protocol = int(os.environ.get("B1_GAME_PROTOCOL", source_protocol))
IN_MAP = rf"status InMap .*protocol={expected_protocol}\b"


def wait(check, label, timeout=90):
    until = time.monotonic() + timeout
    while time.monotonic() < until:
        value = check()
        if value:
            return value
        time.sleep(.25)
    raise RuntimeError("timeout: " + label)


class Game:
    def __init__(self, name):
        self.base = ROOT / name
        self.profile = self.base / "b1gameapp"
        self.steps = self.profile / "step.txt"
        self.evidence = self.profile / "evidence.txt"
        self.fs = self.base / "b1gametest.ltx"
        self.process = None
        self.restore = {}
        self.created = False

    def override(self, path, contents):
        original = path.read_bytes() if path.exists() else None
        self.restore[path] = original
        if original is not None:
            (ARCHIVE / (self.base.name + "-" + path.name + ".bak")).write_bytes(original)
        path.write_bytes(contents)

    def start(self):
        if self.profile.exists() or self.fs.exists():
            raise RuntimeError(f"existing scratch profile in {self.base}")
        self.profile.mkdir()
        self.created = True
        (self.profile / "savedgames").mkdir()
        shutil.copy2(self.base / "appdata/user.ltx", self.profile)
        if self.base.name == "Game":
            for ext in ("dds", "scoc", "scop"):
                shutil.copy2(self.base / ("appdata/savedgames/player - autosave." + ext), self.profile / "savedgames")
        fs = (self.base / "fsgame.ltx").read_bytes()
        assert fs.count(b"appdata\\") == 1
        self.override(self.fs, fs.replace(b"appdata\\", b"b1gameapp\\"))
        scripts = self.base / "gamedata/scripts"
        for name, entry in (("ui_main_menu", "main_menu"), ("ui_mm_faction_select", "UINewGame")):
            path = scripts / (name + ".script")
            source = path if path.exists() else ROOT / ".graphify-build/b0-scripts/scripts" / path.name
            data = source.read_bytes()
            marker = ("function " + entry + ":Update()").encode()
            assert data.count(marker) == 1
            self.override(path, data.replace(marker, marker + b"\r\n    b1_game_probe.menu_tick(self)"))
        probe = scripts / "b1_game_probe.script"
        if probe.exists():
            raise RuntimeError("unexpected installed test probe")
        code=(TESTS / probe.name).read_bytes()
        if "--medical" in sys.argv:
            section=sys.argv[sys.argv.index("--medical")+1]
            if not re.fullmatch(r"[a-z0-9_]{1,63}",section):
                raise ValueError("invalid consumable fixture section")
            code=code.replace(b'local medical_section="medkit"',f'local medical_section="{section}"'.encode("ascii"))
        if "--weapon" in sys.argv:
            weapon=sys.argv[sys.argv.index("--weapon")+1]
            if weapon not in ("wpn_pm","wpn_mp5","wpn_bm16"):raise ValueError("unknown test gun")
            code=code.replace(b'local test_weapon="wpn_pm"',f'local test_weapon="{weapon}"'.encode("ascii"))
        self.override(probe,code)
        startup = subprocess.STARTUPINFO()
        startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
        startup.wShowWindow = 0
        self.process = subprocess.Popen([str(self.base / "bin/AnomalyDX11AVX.exe"), "-dbg", "-nointro",
                                         "-b1gametest", "-fsltx", self.fs.name], cwd=self.base, startupinfo=startup)
        self.step("ping", timeout=120)

    def evidence_text(self):
        return self.evidence.read_text(errors="replace") if self.evidence.exists() else ""

    def log(self):
        logs = sorted((self.profile / "logs").glob("*.log"), key=lambda path: path.stat().st_mtime)
        return logs[-1].read_bytes().decode("cp1251", errors="replace") if logs else ""

    def step(self, action, timeout=40):
        before = self.evidence_text()
        tmp = self.steps.with_suffix(".new")
        tmp.write_text(action + "\n", encoding="ascii")
        def publish():
            try:
                os.replace(tmp,self.steps)
                return True
            except PermissionError:
                # Lua briefly opens the mailbox without FILE_SHARE_DELETE.
                return False
        wait(publish,self.base.name+" publish "+action,5)
        def completed():
            delta = self.evidence_text()[len(before):]
            if "FATAL ERROR" in self.log():
                raise RuntimeError(f"{self.base.name}: engine fatal during {action}; see archived game log")
            if "failed " + action in delta:
                raise RuntimeError(f"{self.base.name}: {delta}")
            if self.process.poll() is not None:
                raise RuntimeError(f"{self.base.name}: game exited during {action}")
            return delta if ("done " + action + "\n") in delta else ""
        return wait(completed, self.base.name + " " + action, timeout)

    def status_until(self, pattern, timeout=80):
        def matches():
            before = len(self.log())
            self.step("status", timeout)
            time.sleep(.4)
            report=self.log()[before:]
            match=re.search(pattern,report)
            if match and pattern=="status Idle" and expected_protocol>=68 and "status Idle common_world=0" not in report:return None
            if match and pattern==IN_MAP:
                if not re.search(r"coop world_scope=\S+ common_world=1",report):return None
                if self.base.name=="Game copy" and not re.search(r"coop bundle_rx complete=1 [^\n]*applied=1",report):return None
            return match
        return wait(matches, self.base.name + " " + pattern, timeout)

    def close(self):
        if not self.created:
            return
        if self.process and self.process.poll() is None:
            self.steps.write_text("quit\n", encoding="ascii")
            try:
                self.process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                self.process.terminate()
                self.process.wait(timeout=15)
        (ARCHIVE / (self.base.name + ".log")).write_text(self.log(), encoding="utf-8")
        (ARCHIVE / (self.base.name + ".txt")).write_text(self.evidence_text(), encoding="utf-8")
        for path, data in reversed(list(self.restore.items())):
            if data is None:
                path.unlink(missing_ok=True)
            else:
                path.write_bytes(data)
                assert path.read_bytes() == data
                (ARCHIVE / (self.base.name + "-" + path.name + ".bak")).unlink(missing_ok=True)
        assert self.profile.resolve() == self.base.resolve() / "b1gameapp"
        assert self.base.resolve().parent == ROOT and not self.profile.is_symlink()
        shutil.rmtree(self.profile)


def shots(host,client,cleanup):
    human="--npc-shot" in sys.argv
    if human:
        dog=int(re.search(r"owner (\d+)",host.step("find_npc")).group(1))
    host.step("quiet_site")
    time.sleep(1)
    if human:
        host.step(f"firing_npc {dog}")
    else:
        command="dog "+sys.argv[sys.argv.index("--species")+1] if "--species" in sys.argv else "dog"
        dog=int(re.search(r"dog (\d+)",host.step(command)).group(1))
    time.sleep(.7)
    held=host.step(f"hold_dog {dog}")
    assert "dog alive=true" in held
    if not human:
        host.step(f"anchor_target {dog}")
    host.step("host")
    link=PickupLink()
    cleanup.callback(link.close)
    client.step(f"join {link.port}")
    time.sleep(3)
    client.step("character")
    time.sleep(12)
    client.step("resume",100)
    client.status_until(IN_MAP)
    client.step("equip_pm")
    weapon=sys.argv[sys.argv.index("--weapon")+1] if "--weapon" in sys.argv else "wpn_pm"
    wait(lambda: f"gun {weapon} " in client.step("gun"),"client equipped kit weapon")
    client.step(f"line_up {dog}")
    time.sleep(.8)
    def on_target():
        client.step(f"aim_dog {dog}")
        return f"aim {dog}\n" in client.step("aim")
    wait(on_target,"reticle on living target",12)
    def state(game):
        match=re.search(r"health=(-?[\d.]+) alive=(\w+) last=(\w+) killer=(\w+)",game.step(f"dog_state {dog}"))
        return float(match[1]),match[2]=="true",match[3],match[4]
    healthy=state(host)
    assert healthy[1] and healthy[0]>0
    link.arm("repeat_shot")
    client.step("fire_down")
    time.sleep(.16)
    client.step("fire_up")
    assert link.seen.wait(8),"game did not send a shot"
    host.status_until(IN_MAP)
    client.status_until(IN_MAP)
    assert host.log().count("coop shot host number=1 fired=1")==1,host.log()[-1000:]
    assert "coop shot decision number=1 fired=1" in client.log()
    launch=re.search(r"coop shot host number=1 fired=1 rounds=\d+ weapon=(\S+) cartridge=(\S+) projectiles=(\d+)",host.log())
    assert launch and launch[1]==weapon and int(launch[3])>=(2 if weapon=="wpn_bm16" else 1),launch
    def shoot():
        wait(on_target,"reticle on target",5)
        time.sleep(.4)
        client.step("fire_down")
        time.sleep(.14)
        client.step("fire_up")
        time.sleep(.5)
    # Cadence/dedup concerns the shot, whether it hits or misses. Damage still
    # requires an actual host collision on this specific life.
    time.sleep(.5)
    if state(host)[0]>=healthy[0]:
        client.step(f"line_up_again {dog}")
        time.sleep(.8)
    for _ in range(3):
        if state(host)[0]<healthy[0]:
            break
        shoot()
    host.step("status")
    target_life=re.search(r"life=(\d+)",held).group(1)
    assert re.search(rf"coop shot contact number=\d+ life={target_life} ",host.log())
    wounded=state(host)
    assert wounded[0]<healthy[0] and (wounded[2]!="nil" or wounded[3]!="nil"),wounded
    wait(lambda: state(client)[0]<healthy[0],"host damage reached mirror",12)
    for _ in range(7):
        if not state(host)[1]:
            break
        shoot()
    dead=state(host)
    assert not dead[1] and re.fullmatch(r"[a-f0-9]{32}",dead[3]),dead
    def mirrored_death():
        current=state(client)
        return not current[1] and current[3]==dead[3]
    wait(mirrored_death,"native corpse and identical attribution reached mirror",15)
    client.step("leave")
    time.sleep(4)
    client.step(f"join {link.port}")
    time.sleep(12)
    client.step("resume",100)
    client.status_until(IN_MAP)
    late=state(client)
    assert not late[1] and late[3]==dead[3],late
    host.step("leave")
    time.sleep(3)
    client.status_until("status Idle")
    host.step("save_test")
    wait(lambda:(host.profile/"savedgames/b1_shot_regression.scop").exists(),"solo save")
    host.step("reload_test")
    time.sleep(12)
    host.step("resume",100)
    restored=state(host)
    assert not restored[1] and restored[3]==dead[3],restored
    print("PASS native peer shots, deduplication, health, death, host attribution and late corpse",flush=True)


def returns(host,client,cleanup):
    fixture=int(re.search(r"fixture (\d+)",host.step("spawn")).group(1))
    time.sleep(1)
    host.step(f"condition {fixture}")
    host.step("host")
    link=PickupLink()
    cleanup.callback(link.close)
    def connect(first=False):
        client.step(f"join {link.port}")
        if first:
            time.sleep(3)
            client.step("character")
        time.sleep(12)
        client.step("resume",100)
        client.status_until(IN_MAP)
    connect(True)
    client.step(f"approach {fixture}")
    time.sleep(1.5)
    client.step(f"take {fixture}")
    def marked(number):
        return f"marked={number}" in client.step("bag")
    wait(lambda: marked(1),"first personal grant")
    for mode in ("lose_withdraw","repeat_withdraw","lose_commit"):
        before=len(host.log())
        link.arm("hold_intent" if mode=="repeat_withdraw" else mode)
        client.step("drop_marked")
        assert link.seen.wait(12),mode
        if mode=="repeat_withdraw":
            client.step("reserved_item")
            link.arm("repeat_withdraw")
            link.release.set()
            assert link.seen.wait(12),mode
        if mode=="lose_withdraw":
            client.status_until("status Idle")
            connect()
            wait(lambda: marked(1),"withdrawal lost, host restored reserved item")
            host.step("status")
            assert "coop return world item=" not in host.log()[before:]
            continue
        if mode=="lose_commit":
            client.status_until("status Idle")
            connect()
        else:
            wait(lambda: marked(0),"client gave up personal item")
        host.status_until(IN_MAP)
        ids=re.findall(r"coop return world item=(\d+) life=(\d+)",host.log()[before:])
        assert len(ids)==1,(mode,ids)
        world_id,life=map(int,ids[0])
        client_id=world_id
        if mode=="repeat_withdraw":
            def materialized():
                client.step("status")
                return re.search(rf"coop mirror root materialized life={life} local=(\d+)",client.log())
            client_id=int(wait(materialized,"local ID for new common life")[1])
        for game,local in ((host,world_id),(client,client_id)):
            wait(lambda: "ground=true uses=1 condition=0.375" in game.step(f"world_medkit {local}"),
                 game.base.name+" materialized funded item")
        assert marked(0)
        if mode=="repeat_withdraw":
            client.step(f"approach {client_id}")
            time.sleep(1.5)
            client.step(f"take {client_id}")
            wait(lambda: marked(1),"reclaimed common medkit")
    host.step("leave")
    client.status_until("status Idle")
    print("PASS earned medkit return, repeated withdrawal, both link cuts, persisted charges and world ownership",flush=True)


def stalkers(host,client):
    host.step("protect_observer")
    local=int(re.search(r"owner (\d+)",host.step("find_npc")).group(1))
    host.step("host")
    def join(first):
        client.step("join 5447")
        if first:
            time.sleep(3)
            client.step("character")
        time.sleep(12)
        client.step("resume",100)
        client.status_until(IN_MAP)
    def view(game):
        line=game.step(f"view_npc {local}")
        match=re.search(r"pos ([-.\d ]+) bones ([-.\d ]+)",line)
        return tuple(map(float,match[1].split())),tuple(map(float,match[2].split()))
    def agrees():
        position,bones=view(host)
        observed,limbs=view(client)
        return math.dist(position,observed)<.75 and math.dist(bones,limbs)<.27
    join(True)
    assert "mirror=true planner=false" in client.step(f"npc_binder {local}")
    assert "mirror=false planner=true" in host.step(f"npc_binder {local}")
    client.status_until(r"coop stalker view .*received=[1-9]\d* animated=[1-9]")
    wait(agrees,"initial stalker root and articulated hand/head distances",15)
    before=view(client)[0]
    host.step(f"move_npc {local}")
    wait(lambda:math.dist(before,view(client)[0])>2 and agrees(),"same NPC moved with matching skeleton",15)
    client.step("leave")
    time.sleep(4)
    join(False)
    wait(agrees,"late join moves and animates the same stalker",15)
    if "--npc-life" in sys.argv:
        def vitals(game):
            match=re.search(r"npc health=([-.\d]+) alive=(\w+) shell=(\d+) at ([-.\d ]+)",game.step(f"npc_vitals {local}"))
            return float(match[1]),match[2]=="true",int(match[3]),tuple(map(float,match[4].split()))
        host.step(f"wound_npc {local}")
        wait(lambda: .64<vitals(client)[0]<.74,"journaled stalker health",10)
        host.step("kill_npc")
        def body():
            h,m=vitals(host),vitals(client)
            return not h[1] and not m[1] and h[0]<=0 and m[0]<=0 and h[2]==m[2] and h[2]>1 and math.dist(h[3],m[3])<2
        wait(body,"same human corpse and number of physical elements",15)
        client.step("leave")
        time.sleep(4)
        join(False)
        wait(body,"late join to the looted-world corpse",15)
        assert "mirror=true planner=false" in client.step(f"npc_binder {local}")
        print("PASS shared stalker wound, physical death and late corpse",flush=True)
    host.step("leave")
    client.status_until("status Idle")
    print("PASS living stalker presentation, actual bones and root displacement, late join",flush=True)


def switched_stalker(host,client):
    npc=int(re.search(r"dog (\d+)",host.step("offline_dog sim_default_stalker_1"))[1])
    def state(game,obj,online):
        return "runtime="+str(online).lower()+" server=true" in game.step(f"inspect {obj}")
    wait(lambda:state(host,npc,False),"stalker begins offline")
    item=int(re.search(r"child (\d+)",host.step(f"seed_offline_medkit {npc}"))[1])
    host.step("host")
    def join(first):
        client.step("join 5447")
        if first:
            time.sleep(3)
            client.step("character")
        time.sleep(12)
        client.step("resume",100)
        client.status_until(IN_MAP)
    def gear(game):
        return re.search(r"gear ([^\r\n]*)",game.step(f"npc_inventory {npc}"))[1]
    def equipped():
        expected=gear(host)
        return f"{item}=medkit" in expected and gear(client)==expected
    join(True)
    assert state(client,npc,False) and state(client,item,False)
    for i in range(2):
        host.step(f"allow_online {npc}")
        wait(lambda:state(host,npc,True) and state(client,npc,True),"stalker online",25)
        wait(equipped,"same real stalker inventory",12)
        assert "mirror=true planner=false" in client.step(f"npc_binder {npc}")
        if i==0:
            gun=int(re.search(r"(\d+)=wpn_",gear(host))[1])
            host.step(f"allow_offline {npc}")
            wait(lambda:all(state(g,who,False) for g in (host,client) for who in (npc,item)),
                 "stalker and item persist offline",25)
            assert "offline gun 0.4219 2" in host.step(f"wear_offline_gun {gun}")
        else:
            def contents(game):
                return re.search(r"gun contents ([\d.]+) (\d+)",game.step(f"gun_contents {gun}")).groups()
            def matches():
                expected=contents(host)
                return .39<float(expected[0])<.45 and contents(client)==expected
            wait(matches,"worn weapon and cartridge count after returning online",12)
    client.step("leave")
    time.sleep(4)
    join(False)
    wait(equipped,"late join to equipped stalker")
    host.step("leave")
    client.status_until("status Idle")
    print("PASS saved stalker and full inventory online/offline/online, late join",flush=True)


def gear_listing(game,section):
    data=game.step("gear_objects "+section)
    pattern=r"worldgear (\d+) parent=(-?\d+) wear=([\d.]+) ammo=(-?\d+) pos=([-\d. ]+)"
    return {int(i):(int(parent),float(wear),int(ammo),tuple(map(float,pos.split()))) for i,parent,wear,ammo,pos in re.findall(pattern,data)}


def join_from_menu(client,first,port=5447):
    client.step(f"join {port}")
    if first:
        time.sleep(3)
        client.step("character")
    time.sleep(12)
    client.step("resume",100)
    client.status_until(IN_MAP)


def cash_pickup(host,client,cleanup):
    box=int(re.search(r"fixture (\d+)",host.step("spawn_box"))[1])
    wait(lambda:"ready=true" in host.step(f"box_ready {box}"),"cash box online")
    bills=[]
    for section in ("money_100","money_50_100","money_100"):
        ident=int(re.search(r"new gear (\d+)",host.step(f"world_gear {box} {section}"))[1])
        wait(lambda:ident in gear_listing(host,section),"cash stack in shared box")
        bills.append(ident)
    host.step("host")
    link=PickupLink()
    cleanup.callback(link.close)
    join_from_menu(client,True,link.port)
    def wallet(game):
        return int(re.search(r"wallet=(\d+)",game.step("wallet"))[1])
    for mode,ident in zip(("repeat_request","lose_result","lose_ack"),bills):
        client.step(f"approach {box}")
        time.sleep(1.2)
        start=wallet(client)
        client.step("status")
        prior=client.log().count("coop cash credited")
        link.arm(mode)
        client.step(f"take {ident}")
        assert link.seen.wait(15),mode
        if mode=="repeat_request":
            wait(lambda:wallet(client)==start+100,"one fixed cash payout")
            client.step("status")
            assert client.log().count("coop cash credited")==prior+1
        else:
            client.status_until("status Idle")
            join_from_menu(client,False,link.port)
            expected=prior+(2 if mode=="lose_ack" else 1)
            def recovered():
                client.step("status")
                return client.log().count("coop cash credited")==expected
            wait(recovered,"cash receipt recovered into new actor",15)
            amounts=re.findall(r"coop cash credited request=\d+ life=\d+ amount=(\d+) balance=(\d+)",client.log())
            amount,balance=map(int,amounts[-1])
            assert wallet(client)==balance and ((mode=="lose_result" and 50<=amount<=100) or
                (mode=="lose_ack" and amount==100 and amounts[-1][0]==amounts[-2][0]))
        assert "present=false" in host.step(f"exists {ident}")
    host.step("leave")
    client.status_until("status Idle")
    print("PASS direct wallet credit, duplicate cash request, missing result and missing ACK with stock currency",flush=True)


def arriving_items(host,client):
    sections=("wpn_pm","medkit","cooking")
    objects={section:int(re.search(r"offmap person (\d+)",host.step("offmap_person "+section))[1]) for section in sections}
    host.step("wear_offline_gun "+str(objects["wpn_pm"]))
    host.step("host")
    join_from_menu(client,True)
    for section,ident in objects.items():
        assert ident not in gear_listing(client,section)
        host.step(f"arrive {ident}")
        def arrived():
            primary=gear_listing(host,section).get(ident)
            mirror=gear_listing(client,section).get(ident)
            return primary and mirror and primary[:3]==mirror[:3] and math.dist(primary[3],mirror[3])<.65
        wait(arrived,"same previously offline "+section+" on playable map",18)
        if section=="cooking":
            host.step(f"tool_uses {ident} 1")
            wait(lambda:"remaining=1" in client.step(f"tool_read {ident}"),"confirmed charge of common cooking tool",12)
    client.step("leave")
    client.status_until("status Idle")
    join_from_menu(client,False)
    for section,ident in objects.items():
        assert gear_listing(client,section)[ident][:3]==gear_listing(host,section)[ident][:3]
        if section=="cooking":
            for game in host,client:
                assert "remaining=1" in game.step(f"tool_read {ident}")
        host.step(f"remove_variant {ident}")
        wait(lambda:"present=false" in client.step(f"exists {ident}"),"retire arrived "+section,15)
    host.step("leave")
    client.status_until("status Idle")
    print("PASS off-map pistol, medkit and cooking tool arrived with stable identity, charges, reconnect and retirement",flush=True)


def world_gear(host,client):
    box=int(re.search(r"fixture (\d+)",host.step("spawn_box"))[1])
    wait(lambda:"ready=true" in host.step(f"box_ready {box}"),"box switched online")
    host.step("host")
    join_from_menu(client,True)
    survivors=[]
    for parent,section in ((0,"wpn_pm"),(box,"ammo_9x18_fmj"),(0,"wpn_bm16"),(box,"device_pda")):
        seen=set(gear_listing(client,section))
        source=int(re.search(r"new gear (\d+)",host.step(f"world_gear {parent} {section}"))[1])
        def equal():
            expected=gear_listing(host,section).get(source)
            if not expected or expected[0]!=(parent if parent else -1):return None
            for i,actual in gear_listing(client,section).items():
                if i not in seen and actual[:3]==expected[:3] and (parent or math.dist(actual[3],expected[3])<.7):
                    return i
            return None
        mirror=wait(equal,"gear state on ground or in box "+section,22)
        if not parent and "--ground-switch" in sys.argv:
            host.step(f"allow_offline {source}")
            wait(lambda:source not in gear_listing(host,section) and mirror not in gear_listing(client,section),
                 "both ground weapons went offline "+section,20)
            for game,ident in ((host,source),(client,mirror)):
                assert "present=true" in game.step(f"exists {ident}")
            host.step(f"wear_offline_gun {source}")
            host.step(f"allow_online {source}")
            def restored():
                expected=gear_listing(host,section).get(source)
                observed=gear_listing(client,section).get(mirror)
                return expected and observed and .39<expected[1]<.45 and expected[2]==2 and observed[:3]==expected[:3]
            wait(restored,"retained ground weapon identity and restored wear/rounds "+section,20)
            print("PASS ground weapon offline/wake with changed condition and ammunition "+section,flush=True)
        if not parent and "--ground-motion" in sys.argv:
            time.sleep(1)
            start=gear_listing(host,section)[source][3]
            host.step(f"push_gear {source}")
            wait(lambda:math.dist(start,gear_listing(host,section)[source][3])>.55,"native host shell moved",8)
            def settled():
                host_position=gear_listing(host,section)[source][3]
                replica_position=gear_listing(client,section)[mirror][3]
                return math.dist(start,host_position)>.55 and math.dist(host_position,replica_position)<.12
            wait(settled,"replicated shell transform after impulse "+section,12)
            time.sleep(.7)
            wait(settled,"stable final shell transform "+section,8)
            print("PASS host physics impulse and client final pose "+section,flush=True)
        if len(survivors)<2:
            survivors.append((source,section))
        else:
            host.step(f"remove_variant {source}")
            wait(lambda:mirror not in gear_listing(client,section),"incremental gear retirement "+section,15)
    if "--ground-switch" in sys.argv:
        gun,gun_section=survivors[0]
        host.step(f"allow_offline {gun}")
        wait(lambda:gun not in gear_listing(host,gun_section),"late-join weapon parked")
    client.step("leave")
    time.sleep(4)
    join_from_menu(client,False)
    if "--ground-switch" in sys.argv:
        assert gun not in gear_listing(client,gun_section) and "present=true" in client.step(f"exists {gun}")
        host.step(f"allow_online {gun}")
        wait(lambda:gun in gear_listing(client,gun_section),"late-join parked weapon reactivated",20)
    for source,section in survivors:
        assert gear_listing(client,section)[source][:3]==gear_listing(host,section)[source][:3]
        host.step(f"remove_variant {source}")
        wait(lambda:source not in gear_listing(client,section),"late-join gear removed",15)
    host.step("leave")
    client.status_until("status Idle")
    print("PASS native ground weapons, box contents, wear/ammo, retirement and late join",flush=True)


def equipment_trade(host,client,cleanup):
    box=int(re.search(r"fixture (\d+)",host.step("spawn_box"))[1])
    wait(lambda:"ready=true" in host.step(f"box_ready {box}"),"box switched online")
    section=sys.argv[sys.argv.index("--item")+1] if "--item" in sys.argv else "wpn_pm"
    source=int(re.search(r"new gear (\d+)",host.step(f"world_gear {box} {section}"))[1])
    wait(lambda:source in gear_listing(host,section),"source gear online")
    host.step(f"mark_gear {source}")
    expected=gear_listing(host,section)[source][1:3]
    assert expected[0]==.375 and (expected[1]==3 if section.startswith("wpn_") else expected[1]==7)
    host.step("host")
    link=PickupLink()
    cleanup.callback(link.close)
    join_from_menu(client,True,link.port)
    client.step(f"approach {box}")
    time.sleep(1.2)
    def marked(game,parent):
        return [i for i,(p,wear,quantity,_) in gear_listing(game,section).items() if p==parent and (wear,quantity)==expected]
    def one(game,parent):
        found=marked(game,parent)
        return found[0] if len(found)==1 else None
    client.step(f"take {source}")
    carried=wait(lambda:one(client,0),"exact funded gun/ammo arrived in actor inventory",20)
    assert not marked(host,box) and not marked(client,box)
    link.arm("repeat_withdraw")
    client.step(f"deposit_gear {carried} {box}")
    assert link.seen.wait(8),"withdraw frame missing"
    wait(lambda:one(client,box) and one(host,box) and not marked(client,0),"one exact gear return to shared box",20)
    recovered=one(client,box)
    client.step(f"take {recovered}")
    carried=wait(lambda:one(client,0),"second funded receipt",18)
    client.step(f"drop_gear {carried}")
    wait(lambda:one(client,-1) and one(host,-1) and not marked(client,0),"native ground item with intact state",18)
    client.step("leave")
    time.sleep(4)
    join_from_menu(client,False,link.port)
    ground=wait(lambda:one(client,-1),"late join real returned gear",12)
    client.step(f"approach {ground}")
    time.sleep(1)
    link.arm("lose_result")
    client.step(f"take {ground}")
    assert link.seen.wait(10),"pickup result missing"
    client.status_until("status Idle",25)
    join_from_menu(client,False,link.port)
    wait(lambda:one(client,0) and not marked(host,-1),"recover one durable receipt after result loss",18)
    host.step("leave")
    client.status_until("status Idle")
    print("PASS funded "+section+" box pickup, duplicate deposit, ground drop, rejoin and lost-result recovery",flush=True)


def box_lifecycle(host,client):
    def boxes(game):
        return {int(i):(int(closed),int(writable),tuple(map(float,pos.split()))) for i,closed,writable,pos in
                re.findall(r"box (\d+) closed=(\d) can_take=(\d) at ([-\d. ]+)",game.step("boxes"))}
    host.step("host")
    join_from_menu(client,True)
    previous=set(boxes(client))
    source=int(re.search(r"fixture (\d+)",host.step("spawn_box"))[1])
    wait(lambda:source in boxes(host),"authority box online")
    expected=boxes(host)[source]
    def birth():
        match=[i for i,row in boxes(client).items() if i not in previous and row==expected]
        return match[0] if len(match)==1 else None
    mirror=wait(birth,"late box birth and native position",20)
    box_items={}
    for section in ("wpn_pm","ammo_9x18_fmj","medkit"):
        item=int(re.search(r"new gear (\d+)",host.step(f"world_gear {source} {section}"))[1])
        wait(lambda:item in gear_listing(host,section),"box child ready")
        def child():return [i for i,(parent,*_) in gear_listing(client,section).items() if parent==mirror]
        wait(lambda:len(child())==1,"introduced box child "+section,15)
        box_items[section]=(item,child()[0])
    if "--box-switch" in sys.argv:
        host.step(f"allow_offline {source}")
        wait(lambda:source not in boxes(host) and mirror not in boxes(client),"both boxes parked",20)
        for section,(item,replica) in box_items.items():
            for game,ident in ((host,item),(client,replica)):
                assert ident not in gear_listing(game,section)
                assert "present=true" in game.step(f"exists {ident}")
        host.step(f"wear_offline_gun {box_items['wpn_pm'][0]}")
        extra_items={}
        if "--offline-stock" in sys.argv:
            for section in ("ammo_9x19_fmj","medkit_army"):
                created=host.step(f"offmap_item {source} {section}")
                extra_items[section]=int(re.search(r"offmap item (\d+)",created)[1])
            previous_med=box_items.pop("medkit")
            host.step(f"remove_variant {previous_med[0]}")
            wait(lambda:"present=false" in client.step(f"exists {previous_med[1]}"),"offline stock retired",15)
        host.step(f"allow_online {source}")
        wait(lambda:source in boxes(host) and mirror in boxes(client),"box reactivated",20)
        for section,(item,replica) in box_items.items():
            def restored():
                authority=gear_listing(host,section).get(item)
                observed=gear_listing(client,section).get(replica)
                return authority and observed and authority[0]==source and observed[0]==mirror and authority[1:3]==observed[1:3]
            wait(restored,"same item, owner, condition and quantity after box returned "+section,15)
        for section,item in extra_items.items():
            def same_stock():
                host_item=gear_listing(host,section).get(item)
                peers=[v for v in gear_listing(client,section).values() if v[0]==mirror]
                return host_item and host_item[0]==source and len(peers)==1 and peers[0][1:3]==host_item[1:3]
            wait(same_stock,"new offline stock replicated once "+section,15)
        print("PASS nonempty box offline and online with persistent children and changed weapon",flush=True)
    host.step("lock_corpse")
    host.step("readonly")
    wait(lambda:boxes(client)[mirror][:2]==(1,0),"live lock and read-only access")
    client.step(f"approach {mirror}")
    time.sleep(1)
    gun=next(i for i,(parent,*_) in gear_listing(client,"wpn_pm").items() if parent==mirror)
    client.step(f"take {gun}")
    time.sleep(.8)
    assert gear_listing(client,"wpn_pm")[gun][0]==mirror
    host.step("unlock_corpse")
    host.step("writable")
    wait(lambda:boxes(client)[mirror][:2]==(0,1),"reopened box")
    client.step(f"take {gun}")
    wait(lambda:not any(p==mirror for p,*_ in gear_listing(client,"wpn_pm").values()),"confirmed take from new box")
    client.step("leave")
    time.sleep(4)
    join_from_menu(client,False)
    assert boxes(client)[source]==expected
    remaining=("ammo_9x18_fmj","medkit_army","ammo_9x19_fmj") if "--offline-stock" in sys.argv else ("ammo_9x18_fmj","medkit")
    for section in remaining:
        assert sum(p==source for p,*_ in gear_listing(client,section).values())==1
    host.step(f"remove_variant {source}")
    wait(lambda:source not in boxes(host) and source not in boxes(client),"retire nonempty box and its children",20)
    for section in remaining:
        assert all(parent!=source for parent,*_ in gear_listing(client,section).values())
    client.status_until(IN_MAP)
    host.step("leave")
    client.status_until("status Idle")
    print("PASS dynamic box, post-spawn equipment and medicine, access, funded take, late join, recursive retirement",flush=True)


def capture_frame(game,action,name):
    directory=game.profile/"screenshots"
    before=set(directory.glob("ss_*"))
    game.step(action)
    image=wait(lambda:next(iter(set(directory.glob("ss_*"))-before),None),"rendered "+name,10)
    shutil.copyfile(image,ARCHIVE/(name+image.suffix))


def corpse_view(host,client):
    host.step("quiet_site")
    dogs=[]
    for _ in range(2):
        dog=int(re.search(r"dog (\d+)",host.step("dog dog_weak"))[1])
        wait(lambda:"runtime=true" in host.step(f"inspect {dog}"),"test dog online")
        dogs.append(dog)
        if len(dogs)==1:
            host.step(f"kill_variant {dog}")
            host.step(f"offset_from {dog}")
    host.step("host")
    join_from_menu(client,True)
    for label,dog in zip(("already-dead","died-in-session"),dogs):
        if label=="died-in-session":host.step(f"kill_variant {dog}")
        wait(lambda:f"variant {dog} alive=false" in client.step("variants dog_weak"),"mirror sees corpse")
        time.sleep(1.5)
        client.step(f"corpse_camera {dog}")
        time.sleep(.8)
        client.step(f"harvest_look {dog}")
        time.sleep(.5)
        capture_frame(client,"photo",label)
    host.step("leave")
    client.status_until("status Idle")
    print("PASS rendered both corpse cases on client",flush=True)


def solo_regression(host,client):
    host.step("host")
    join_from_menu(client,True,5447)
    host.step("travel")
    time.sleep(1)
    host.status_until(IN_MAP)
    assert "map=l01_escape" in host.step("solo_state")
    host.step("leave")
    client.status_until("status Idle")
    client.step("new_dialog")
    client.step("new_confirm")
    time.sleep(13)
    client.step("resume",110)
    wait(lambda:"alive=true" in client.step("solo_state"),"normal new game")
    client.step("save_test")
    wait(lambda:(client.profile/"savedgames/b1_shot_regression.scop").exists(),"single player save")
    snapshot=client.step("solo_state")
    initial=re.search(r"map=(\w+)",snapshot)[1]
    target="l02_garbage" if initial!="l02_garbage" else "l01_escape"
    client.step("travel "+target)
    time.sleep(12)
    client.step("resume",110)
    wait(lambda:f"map={target} alive=true" in client.step("solo_state"),"single player map transition")
    client.step("finish_arrival")
    time.sleep(4)
    capture_frame(client,"photo","solo-before-death")
    client.step("solo_die")
    wait(lambda:"alive=false" in client.step("solo_state"),"single player actor death")
    time.sleep(.6)
    capture_frame(client,"death_screen","solo-death-start")
    time.sleep(2.6)
    capture_frame(client,"death_screen","solo-death")
    client.step("reload_test")
    time.sleep(12)
    client.step("resume",110)
    wait(lambda:f"map={initial} alive=true" in client.step("solo_state"),"restore live saved actor on original map")
    client.status_until("status Idle")
    print("PASS active-session transition gate, host leave, solo character creation, save, map change, death, load and exit",flush=True)


def dynamic_squad(host,client):
    section="simulation_dog" if "--mutant-squad" in sys.argv else "stalker_sim_squad_novice"
    host.step("quiet_site")
    arriving="--offmap-squad" in sys.argv
    if arriving:
        group=int(re.search(r"squad fixture (\d+)",host.step("offmap_squad "+section))[1])
    host.step("host")
    join_from_menu(client,True,5447)
    def member_rows(state):
        if "squad absent" in state:return None
        assert "squad section="+section+" board=true" in state,state
        return {int(i):(name,online=="true") for i,name,online in re.findall(r"unit (\d+) (\w+) online=(\w+)",state)}
    def members(game,group):
        return member_rows(game.step(f"squad_state {group}"))
    if arriving:host.step(f"arrive_squad {group}")
    else:group=int(re.search(r"squad fixture (\d+)",host.step("spawn_squad "+section))[1])
    def admitted():
        if arriving:
            authority=members(host,group)
            replica=members(client,group)
            return group if authority and replica and sorted(authority.values())==sorted(replica.values()) and all(v[1] for v in replica.values()) else None
        client.step("status")
        match=re.search(r"coop squad created life=\d+ local=(\d+) section="+section,client.log())
        if match:return int(match[1])
    local=wait(admitted,"group admitted by native registry",20)
    def matches(expected=None):
        primary=members(host,group)
        replica=members(client,local)
        return primary and (expected is None or len(primary)==expected) and replica and all(p[1] for p in primary.values()) and sorted(primary.values())==sorted(replica.values())
    wait(matches,"members became visible under the same group",30)
    initial=members(host,group)
    if "--depart-squad" in sys.argv:
        away=re.search(r"departure map=(\w+)",host.step(f"depart_squad {group}"))[1]
        def departed():
            for game,ident in ((host,group),(client,local)):
                state=game.step(f"squad_state {ident}")
                rows=member_rows(state)
                if not rows or sorted(v[0] for v in rows.values())!=sorted(v[0] for v in initial.values()):return False
                if any(v[1] for v in rows.values()) or "map="+away+" " not in state:return False
            return True
        wait(departed,"whole group arrived on the other map and left the playable level",25)
        host.step(f"arrive_squad {group}")
        wait(lambda:matches(len(initial)),"same group and members returned to the shared map",22)
        print("PASS squad departure and return "+section,flush=True)
    extra=next(iter(initial.values()))[0]
    added=int(re.search(r"added squad unit (\d+)",host.step(f"add_squad_unit {group} {extra}"))[1])
    wait(lambda:matches(len(initial)+1),"new member attached to existing shared squad",24)
    host.step(f"kill_variant {added}")
    wait(lambda:matches(len(initial)),"dead member released",24)
    client.step("leave")
    client.status_until("status Idle")
    join_from_menu(client,False,5447)
    local=group
    wait(lambda:matches(len(initial)),"squad membership after rejoin",24)
    before_client=members(client,local)
    if "--depart-squad" in sys.argv:
        away=re.search(r"departure map=(\w+)",host.step(f"depart_squad {group}"))[1]
        wait(departed,"returned squad leaves after reconnect before offline retirement",25)
    host.step(f"release_squad {group}")
    wait(lambda:members(host,group) is None and members(client,local) is None,"group and board entry retired",20)
    for unit in before_client:
        wait(lambda unit=unit:"present=false" in client.step(f"exists {unit}"),"retired live member")
    host.step("leave")
    client.status_until("status Idle")
    print("PASS dynamic squad",section,"birth, online members, enlistment, death, rejoin and retirement",flush=True)


def earned_shot(host,client,cleanup):
    host.step("quiet_site")
    time.sleep(.8)
    dog=int(re.search(r"dog (\d+)",host.step("dog dog_weak"))[1])
    wait(lambda:f"variant {dog} alive=true" in host.step("variants dog_weak"),"target online")
    host.step(f"hold_dog {dog}")
    host.step(f"anchor_target {dog}")
    box=int(re.search(r"fixture (\d+)",host.step("spawn_box"))[1])
    wait(lambda:"ready=true" in host.step(f"box_ready {box}"),"box switched online")
    weapon="wpn_mp5"
    converted="--converted" in sys.argv
    ammo="ammo_9x18_fmj" if converted else "ammo_9x19_fmj"
    sources={}
    for section in (weapon,ammo):
        source=int(re.search(r"new gear (\d+)",host.step(f"world_gear {box} {section}"))[1])
        wait(lambda:source in gear_listing(host,section),"shared "+section)
        if converted and section==weapon:host.step(f"convert_mp5 {source}")
        host.step(f"mark_gear {source}")
        sources[section]=source
    host.step("host")
    link=PickupLink()
    cleanup.callback(link.close)
    join_from_menu(client,True,link.port)
    assert not any(row[0]==0 for row in gear_listing(client,weapon).values()),"MP5 already provided by kit"
    if converted:
        client.step("clear_kit_ammo "+ammo)
        wait(lambda:not any(row[0]==0 for row in gear_listing(client,ammo).values()),"isolated issued ammunition")
    client.step(f"approach {box}")
    time.sleep(1)
    def owned(section):
        return next((i for i,(parent,wear,_,_) in gear_listing(client,section).items() if parent==0 and wear==.375),None)
    for section in (weapon,ammo):
        client.step(f"take {sources[section]}")
        wait(lambda:owned(section),"confirmed pickup "+section)
    gun=owned(weapon)
    client.step(f"equip_gear {gun}")
    wait(lambda:"gun wpn_mp5 rounds=3" in client.step("gun"),"exact weapon received and equipped")
    def reloaded():
        if "gun wpn_mp5 rounds=10" in client.step("gun"):return True
        client.step("reload_gun")
        time.sleep(.7)
        return False
    wait(reloaded,"seven paid cartridges loaded from box",15)
    client.step(f"line_up {dog}")
    def aim():
        client.step(f"aim_dog {dog}")
        return f"aim {dog}\n" in client.step("aim")
    wait(aim,"reticle on target")
    time.sleep(.6)
    link.arm("repeat_shot")
    client.step("fire_down")
    time.sleep(.09)
    client.step("fire_up")
    assert link.seen.wait(5)
    host.step("status")
    wait(lambda:re.search(r"coop shot host number=1 fired=1 rounds=\d+ weapon=wpn_mp5 cartridge="+ammo+r" ",host.log()),"host validated earned MP5")
    remaining=gear_listing(client,weapon)[gun][2]
    assert 0<remaining<10 and host.log().count("coop shot host number=1 fired=1")==1
    assert float(re.search(r"health=([-\d.]+)",host.step(f"dog_state {dog}"))[1])<1
    client.step(f"approach {box}")
    time.sleep(1)
    client.step(f"deposit_gear {gun} {box}")
    def returned(game):
        return [(i,wear) for i,(p,wear,q,_) in gear_listing(game,weapon).items() if p==box and q==remaining]
    wait(lambda:len(returned(host))==1 and len(returned(client))==1,"reloaded fired weapon deposited with exact remaining cartridges",18)
    assert not any(p==0 for p,*_ in gear_listing(client,weapon).values())
    host.step("leave")
    client.status_until("status Idle")
    print(f"PASS earned MP5 ({ammo}), seven paid reload rounds, host impact, duplicate shot and return with {remaining} cartridges",flush=True)


def busy_join(host,client,cleanup):
    host.step("quiet_site")
    time.sleep(.8)
    dog=int(re.search(r"dog (\d+)",host.step("dog dog_weak"))[1])
    wait(lambda:f"variant {dog} alive=true" in host.step("variants dog_weak"),"live combat target")
    host.step(f"hold_dog {dog}")
    host.step(f"anchor_target {dog}")
    box=int(re.search(r"fixture (\d+)",host.step("spawn_box"))[1])
    wait(lambda:"ready=true" in host.step(f"box_ready {box}"),"box switched online")
    before=int(re.search(r"new gear (\d+)",host.step(f"world_gear {box} wpn_bm16"))[1])
    pistol=int(re.search(r"new gear (\d+)",host.step(f"world_gear {box} wpn_pm"))[1])
    wait(lambda:pistol in gear_listing(host,"wpn_pm"),"host weapon ready")
    host.step(f"take {pistol}")
    wait(lambda:gear_listing(host,"wpn_pm").get(pistol,(-1,))[0]==0,"host has weapon")
    host.step("equip_pm")
    wait(lambda:"gun wpn_pm " in host.step("gun"),"host firing with pistol")
    host.step(f"line_up {dog}")
    def aim():
        host.step(f"aim_dog {dog}")
        return f"aim {dog}\n" in host.step("aim")
    wait(aim,"host aiming at target")
    host.step("host")
    link=PickupLink()
    cleanup.callback(link.close)
    link.arm("hold_snapshot")
    client.step(f"join {link.port}")
    time.sleep(3)
    client.step("character")
    assert link.seen.wait(20),"host did not start snapshot transmission"
    try:
        initial=re.search(r"health=([-\d.]+)",host.step(f"dog_state {dog}"))[1]
        for _ in range(4):
            host.step(f"aim_dog {dog}")
            host.step("fire_down")
            time.sleep(.15)
            host.step("fire_up")
            health=re.search(r"health=([-\d.]+)",host.step(f"dog_state {dog}"))[1]
            if float(health)<float(initial):break
            time.sleep(.4)
        assert float(health)<float(initial),"no host projectile hit before snapshot transfer"
        if "alive=true" in host.step(f"dog_state {dog}"):
            host.step(f"kill_variant {dog}")
        host.step(f"remove_variant {before}")
        after=int(re.search(r"new gear (\d+)",host.step(f"world_gear {box} ammo_9x18_fmj"))[1])
        wait(lambda:after in gear_listing(host,"ammo_9x18_fmj"),"host cartridge box created",3)
        host.step(f"mark_gear {after}")
    finally:
        link.release.set()
    time.sleep(12)
    client.step("resume",100)
    client.status_until(IN_MAP)
    assert "alive=false" in client.step(f"dog_state {dog}")
    assert not any(p==box for p,*_ in gear_listing(client,"wpn_bm16").values())
    matches=[i for i,(p,wear,count,_) in gear_listing(client,"ammo_9x18_fmj").items() if (p,wear,count)==(box,.375,7)]
    assert len(matches)==1,"missing or duplicate cartridge box after replay"
    host.step("leave")
    client.status_until("status Idle")
    print("PASS real host hit, death, removal, birth and new gear state while snapshot was held",flush=True)


def host_equipment(host,client,cleanup):
    section="wpn_pm"
    box=int(re.search(r"fixture (\d+)",host.step("spawn_box"))[1])
    wait(lambda:"ready=true" in host.step(f"box_ready {box}"),"box switched online")
    source=int(re.search(r"new gear (\d+)",host.step(f"world_gear {box} {section}"))[1])
    wait(lambda:source in gear_listing(host,section),"box weapon online")
    host.step("host")
    link=PickupLink()
    cleanup.callback(link.close)
    join_from_menu(client,True,link.port)
    client.step(f"approach {box}")
    host.step(f"mark_gear {source}")

    def marked(game,parent=None):
        return [i for i,(p,wear,ammo,_) in gear_listing(game,section).items()
                if (parent is None or p==parent) and wear==.375 and ammo==3]

    wait(lambda:marked(client,box)==[source],"live wear and cartridges")
    link.arm("hold_request")
    client.step(f"take {source}")
    assert link.seen.wait(8)
    host.step(f"take {source}")
    wait(lambda:marked(host,0)==[source] and not marked(client),"host wins and mirror hides shared weapon")
    link.release.set()
    time.sleep(1)
    client.status_until(IN_MAP)
    assert not marked(client)
    host.step(f"drop_gear {source}")
    wait(lambda:len(marked(client,-1))==1 and marked(host,-1)==[source],"same host weapon returns to the ground")
    host.step(f"take {source}")
    wait(lambda:marked(host,0)==[source] and not marked(client),"second host acquisition")
    client.step("leave")
    time.sleep(4)
    join_from_menu(client,False,link.port)
    assert not marked(client)
    host.step(f"deposit_gear {source} {box}")
    wait(lambda:len(marked(client,box))==1 and marked(host,box)==[source],"host deposits after private snapshot")
    host.step(f"take {source}")
    wait(lambda:marked(host,0)==[source] and not marked(client),"host takes gear from box")
    host.step(f"remove_variant {source}")
    wait(lambda:not marked(host),"host actually destroyed private item")
    client.status_until(IN_MAP)
    host.step("leave")
    client.status_until("status Idle")
    print("PASS host ownership race, ground, private snapshot, box deposit and private retirement",flush=True)


def new_stalker(host,client):
    section="sim_default_stalker_1"
    def online(game):
        text=game.step("variants "+section)
        return {int(k):alive=="true" for k,alive in re.findall(r"variant (\d+) alive=(\w+)",text)}
    def inventory(game,local):
        rows=re.findall(r"(\d+)=([^,\r\n]+)",game.step(f"npc_inventory {local}"))
        return sorted((section,int(id)) for id,section in rows)
    def identity(game,local):
        return re.search(r"identity ([^\r\n]+)",game.step(f"npc_identity {local}"))[1]
    def join(first):
        client.step("join 5447")
        if first:
            time.sleep(3)
            client.step("character")
        time.sleep(12)
        client.step("resume",100)
        client.status_until(IN_MAP)
    arriving="--offmap-stalker" in sys.argv
    withdrawn=[]
    if arriving:
        owner=int(re.search(r"offmap person (\d+)",host.step("offmap_person "+section))[1])
        if "--offmap-cleanup" in sys.argv:
            for gear_name in ("ammo_9x18_fmj","medkit"):
                withdrawn.append(int(re.search(r"offmap item (\d+)",host.step(f"offmap_item {owner} {gear_name}"))[1]))
            withdrawn.append(int(re.search(r"offmap person (\d+)",host.step("offmap_person sim_default_stalker_0"))[1]))
    host.step("host")
    join(True)
    previous=set(online(client))
    if arriving:
        assert owner not in previous
        for local in withdrawn:
            assert "present=true" in client.step(f"exists {local}")
            host.step(f"release_offmap {local}")
            wait(lambda:"present=false" in client.step(f"exists {local}"),"dormant A-Life removal "+str(local),12)
        host.step(f"arrive {owner}")
    else:
        owner=int(re.search(r"dog (\d+)",host.step("dog "+section))[1])
    wait(lambda:owner in online(host),"host native stalker online",20)
    def mirror_id():
        candidates=set(online(client))-previous
        return candidates.pop() if len(candidates)==1 else None
    mirror=wait(mirror_id,"new stalker appears on mirror",35)
    wait(lambda:identity(host,owner)==identity(client,mirror),"name, model, community, rank, reputation and money",10)
    def gear(game,obj):
        return [s for s,_ in inventory(game,obj)]
    contents=gear(host,owner)
    wait(lambda:gear(client,mirror)==contents and any(s.startswith("wpn_") for s in contents),
         "every native child belongs to the new stalker",10)
    assert "mirror=true planner=false" in client.step(f"npc_binder {mirror}")
    host.step(f"allow_offline {owner}")
    wait(lambda:owner not in online(host) and mirror not in online(client),"born stalker dormant",25)
    host.step(f"allow_online {owner}")
    wait(lambda:owner in online(host) and mirror in online(client),"born stalker reactivated",25)
    assert gear(client,mirror)==gear(host,owner)
    if "--loot-birth" in sys.argv:
        for section_name in ("wpn_pm","ammo_9x18_fmj","device_pda"):
            preexisting=gear(host,owner).count(section_name)
            host.step(f"add_gear {owner} {section_name}")
            wait(lambda:gear(client,mirror)==gear(host,owner) and gear(client,mirror).count(section_name)==preexisting+1,
                 "living NPC acquired "+section_name,15)
    host.step(f"kill_variant {owner}")
    wait(lambda:online(client).get(mirror) is False,"born stalker corpse",18)
    if "--loot-birth" in sys.argv:
        time.sleep(2)
        wait(lambda:gear(client,mirror)==gear(host,owner),"same immediate corpse inventory",18)
        host.step(f"add_gear {owner} ammo_9x18_fmj")
        wait(lambda:gear(client,mirror)==gear(host,owner),"late corpse loot attached",15)
    client.step("leave")
    time.sleep(4)
    join(False)
    wait(lambda:online(client).get(owner) is False,"late join to new stalker corpse",20)
    assert gear(client,owner)==gear(host,owner)
    host.step(f"remove_variant {owner}")
    wait(lambda:owner not in online(client),"late join corpse removed",20)
    host.step("leave")
    client.status_until("status Idle")
    print("PASS new stalker, identity, gear, two presence changes, death, late join and retirement",flush=True)


def retired_stalkers(host,client):
    def spawn(offline):
        action = "offline_dog" if offline else "dog"
        return int(re.search(r"dog (\d+)",host.step(action+" sim_default_stalker_1"))[1])
    dormant,active,neighbor = spawn(True),spawn(False),spawn(False)
    medical = int(re.search(r"child (\d+)",host.step(f"seed_offline_medkit {dormant}"))[1])
    def online(game,local):
        return "runtime=true server=true" in game.step(f"inspect {local}")
    def absent(game,local):
        return "runtime=false server=false" in game.step(f"inspect {local}")
    def inventory(game,local):
        return re.search(r"gear ([^\r\n]*)",game.step(f"npc_inventory {local}"))[1]
    wait(lambda:online(host,active) and online(host,neighbor),"population arrived")
    host.step("host")
    def enter(first):
        client.step("join 5447")
        if first:
            time.sleep(3)
            client.step("character")
        time.sleep(12)
        client.step("resume",100)
        client.status_until(IN_MAP)
    enter(True)
    gear=inventory(host,active)
    assert gear and gear==inventory(client,active)
    other=inventory(client,neighbor)
    active_items=[int(value) for value in re.findall(r"(\d+)=",gear)]
    for owner,children in ((dormant,[medical]),(active,active_items)):
        host.step(f"remove_variant {owner}")
        for game in (host,client):
            for obj in [owner]+children:
                wait(lambda:absent(game,obj),"remove owner/each child on "+game.base.name,25)
            assert online(game,neighbor) and inventory(game,neighbor)==other
    client.step("leave")
    time.sleep(4)
    enter(False)
    # After a new bootstrap the personal kit can reuse any free numeric ID.
    # The retired objects ceased to exist in both sessions before reconnect.
    for obj in [dormant,active,medical]+active_items:
        observed=client.step(f"inspect {obj}")
        assert "server=false" in observed or "mirror=false" in observed,observed
        assert "persistent=sim_default_stalker_1" not in observed,observed
    assert inventory(client,neighbor)==other
    host.step("leave")
    client.status_until("status Idle")
    print("PASS online and offline stalker retirement, child identities, neighbor inventory and late join",flush=True)


def switched_mutant(host,client):
    section="dog_normal_white"
    local=int(re.search(r"dog (\d+)",host.step("offline_dog "+section)).group(1))
    def present(game,value):
        return "runtime="+str(value).lower()+" server=true" in game.step(f"inspect {local}")
    wait(lambda: present(host,False),"offline A-Life root before hosting")
    retired=int(re.search(r"dog (\d+)",host.step("offline_dog "+section)).group(1))
    wait(lambda:"runtime=false server=true" in host.step(f"inspect {retired}"),"second root initially offline")
    host.step("host")
    client.step("join 5447")
    time.sleep(3)
    client.step("character")
    time.sleep(12)
    client.step("resume",100)
    client.status_until(IN_MAP)
    assert present(client,False)
    assert "runtime=false server=true" in client.step(f"inspect {retired}")
    host.step(f"remove_variant {retired}")
    wait(lambda:"runtime=false server=false" in client.step(f"inspect {retired}"),"remove offline root on mirror",20)
    host.step(f"allow_online {local}")
    wait(lambda:present(host,True),"host brings known root online",20)
    wait(lambda:present(client,True),"mirror brings same bound root online",20)
    for game in (host,client):
        assert f"variant {local} alive=true" in game.step("variants "+section)
    host.step(f"allow_offline {local}")
    wait(lambda:present(host,False),"host switches root offline",20)
    wait(lambda:present(client,False),"mirror retains offline registry root",20)
    host.step(f"allow_online {local}")
    wait(lambda:present(client,True),"second switch to online",20)
    host.step(f"kill_variant {local}")
    wait(lambda:f"variant {local} alive=false" in client.step("variants "+section),"same bound body")
    host.step("leave")
    client.status_until("status Idle")
    print("PASS offline snapshot root, online/offline/online and physical corpse",flush=True)


def consumables(host,client):
    configs=ROOT/".graphify-build/b0-configs/configs/items/items"
    sections=set()
    for group in ("medical","drugs","food","drink"):
        content=(configs/f"items_{group}.ltx").read_text(encoding="latin1")
        sections.update(re.findall(r"^\[([\w.-]+)\]\s*:\s*(?:booster_multi|booster)\s*(?:;[^\r\n]*)?$",content,re.M))
    assert len(sections)==76
    switching="--consumable-switch" in sys.argv
    if switching:sections={"medkit","bandage","bread"}
    host.step("host")
    client.step("join 5447")
    time.sleep(3)
    client.step("character")
    time.sleep(12)
    client.step("resume",100)
    client.status_until(IN_MAP)
    def objects(game,section):
        data=game.step("consumables "+section)
        return dict(re.findall(r"food (\d+) ([^\r\n]+)",data))
    for section in sorted(sections):
        before=objects(client,section)
        source=re.search(r"new consumable (\d+)",host.step("spawn_consumable "+section))[1]
        wait(lambda:source in objects(host,section),"host created "+section,10)
        def appears():
            delta=objects(client,section).keys()-before.keys()
            assert len(delta)<=1
            return next(iter(delta),None)
        local=wait(appears,"mirror created "+section,15)
        host.step("condition "+source)
        def matches():
            expected=objects(host,section).get(source)
            return expected and expected.endswith(" 0.3750") and expected==objects(client,section).get(local)
        wait(matches,"model, condition and uses of "+section,12)
        if switching:
            host.step("allow_offline "+source)
            wait(lambda:source not in objects(host,section) and local not in objects(client,section),
                 "both consumables parked "+section,20)
            assert "present=true" in client.step("exists "+local)
            if section=="bread":
                client.step("leave")
                client.status_until("status Idle")
                join_from_menu(client,False)
                local=source
                assert local not in objects(client,section) and "present=true" in client.step("exists "+local)
            if section!="bandage":
                host.step("wear_offline_item "+source)
                host.step("allow_online "+source)
                def awake():
                    value=objects(host,section).get(source)
                    return value and objects(client,section).get(local)==value
                wait(awake,"consumable returned with authoritative condition "+section,20)
                host.step("condition "+source)
                wait(matches,"live condition after returning from offline "+section,12)
        host.step("remove_variant "+source)
        wait(lambda:local not in objects(client,section),"remove "+section,12)
        if switching:
            wait(lambda:"present=false" in client.step("exists "+local),"retired persistent consumable "+section,15)
        print("PASS consumable",section,flush=True)
    host.step("leave")
    client.status_until("status Idle")


def variants(host,client):
    host.step("host")
    client.step("join 5447")
    time.sleep(3)
    client.step("character")
    time.sleep(12)
    client.step("resume",100)
    client.status_until(IN_MAP)

    def objects(game,section):
        result=game.step("variants "+section)
        return {int(local): (alive=="true",model.strip()) for local,alive,model in
                re.findall(r"variant (\d+) alive=(\w+) visual=([^\r\n]+)",result)}

    sections=["dog_normal_white","boar_02a_hard","flesh_03a_normal"]
    sweep="--family-sweep" in sys.argv
    if sweep:
        sections=[]
        configs=ROOT/".graphify-build/b0-configs/configs/creatures"
        families=("dog","flesh","boar")
        if "--families" in sys.argv:
            families=sys.argv[sys.argv.index("--families")+1].split(",")
        bases={}
        active=re.findall(r'^\s*#include\s+"([^"]+)"',(configs/"monsters.ltx").read_text("latin1"),re.M)
        for name in active:
            config=configs/name
            pattern=r"^\s*\[([\w.-]+)\][ \t]*(?::[ \t]*([^;\r\n]+))?"
            for name,parents in re.findall(pattern,config.read_bytes().decode("latin1"),re.M):
                bases[name]=(config.stem[2:],[p.strip() for p in parents.split(",")])
        def monster(section,path=()):
            return section=="monster_base" or (section in bases and section not in path and
                   any(monster(p,path+(section,)) for p in bases[section][1]))
        header=(ROOT/"Engine/xray-monolith/src/xrGame/coop_selected_types.h").read_text()
        allowed=set(re.findall(r'"([a-z0-9_]+)"',header.partition("const monsters[]")[2]))
        for family in families:
            group=sorted(n for n,(f,_) in bases.items() if f==family and monster(n) and n in allowed)
            if not group:raise ValueError("no admitted sections for "+family)
            sections.extend(group)
        if "--sections" in sys.argv:
            sections=sys.argv[sys.argv.index("--sections")+1].split(",")
            if not sections or not all(s in allowed and s in bases and monster(s) for s in sections):raise ValueError("unadmitted test section")
        if "--from-section" in sys.argv:
            start=sys.argv[sys.argv.index("--from-section")+1]
            sections=sections[sections.index(start):]
    for index,section in enumerate(sections):
        old=set(objects(client,section))
        spawned=int(re.search(r"dog (\d+)",host.step("dog "+section)).group(1))
        def new_object():
            found=objects(client,section)
            candidates=set(found)-old
            if len(candidates)==1:
                local=candidates.pop()
                if found[local][0]: return local
        local=wait(new_object,"native spawn "+section,20)
        wait(lambda:objects(host,section)[spawned]==objects(client,section).get(local),
             "live model and visual state "+section,8)
        released_by_script="stock death releases creature" in host.step(f"kill_variant {spawned}")
        def same_corpse():
            expected=objects(host,section).get(spawned)
            if released_by_script:
                return expected is None and local not in objects(client,section)
            return expected and not expected[0] and objects(client,section).get(local)==expected
        wait(same_corpse,"shared death and visual "+section,20)
        late_join=not sweep or index%5==0 or index+1==len(sections)
        if late_join:
            client.step("leave")
            time.sleep(4)
            client.step("join 5447")
            time.sleep(12)
            client.step("resume",100)
            client.status_until(IN_MAP)
            expected=objects(host,section)
            assert sorted(expected.values())==sorted(objects(client,section).values())
        if not released_by_script:host.step(f"remove_variant {spawned}")
        def removed():
            remaining=objects(host,section)
            return spawned not in remaining and sorted(remaining.values())==sorted(objects(client,section).values())
        wait(removed,"corpse retirement "+section,15)
        print("PASS variant",section,"birth, visual, death, removal; late join",late_join,flush=True)
    host.step("leave")
    client.status_until("status Idle")


def mutant_view(host,client):
    host.step("protect_observer")
    host.step("quiet_site")
    dog=int(re.search(r"dog (\d+)",host.step("dog")).group(1))
    time.sleep(.6)
    host.step(f"hold_dog {dog}")
    host.step("host")
    def enter(first):
        client.step("join 5447")
        if first:
            time.sleep(3)
            client.step("character")
        time.sleep(12)
        client.step("resume",100)
        client.status_until(IN_MAP)
        client.step(f"view_from {dog}")
        client.step(f"aim_dog {dog}")
    enter(True)
    def view(game):
        match=re.search(r"pos ([-.\d ]+) bones ([-.\d ]+)",game.step(f"view_mutant {dog}"))
        return tuple(map(float,match[1].split())),tuple(map(float,match[2].split()))
    def same():
        p,limbs=view(host)
        q,mirror=view(client)
        return math.dist(p,q)<.75 and math.dist(limbs,mirror)<.25
    client.status_until(r"coop mutant view animated=[1-9]\d* draws=[1-9]")
    wait(same,"feet and head in both skeletons",15)
    before=view(client)[0]
    host.step(f"move_npc {dog}")
    client.step(f"aim_dog {dog}")
    wait(lambda:math.dist(view(client)[0],before)>2 and same(),"mutant displacement and pose",18)
    client.status_until(r"coop mutant view .*interpolated=[1-9]")
    client.step("leave")
    time.sleep(4)
    enter(False)
    # Sampling sequential console commands can compare different strides of a
    # running animal. Record both native skeletons concurrently at frame rate.
    with ThreadPoolExecutor(max_workers=2) as pool:
        list(pool.map(lambda g:g.step(f"observe_mutant {dog}"),(host,client)))
    time.sleep(5)
    def samples(game):
        path=game.profile/"motion.txt"
        shutil.copy2(path,ARCHIVE/(game.base.name+"-motion.txt"))
        return [tuple(map(float,line.split())) for line in path.read_text().splitlines()]
    a,b=samples(host),samples(client)
    assert min(len(a),len(b))>=40,"insufficient simultaneous render frames"
    import bisect
    times=[row[0] for row in a]
    scores=[]
    for delay in range(-250,601,25):
        hits=paired=0
        for row in b:
            i=bisect.bisect_left(times,row[0]-delay)
            if not 0<i<len(a):continue
            nearest=min(a[i-1:i+1],key=lambda r:abs(r[0]-(row[0]-delay)))
            if abs(nearest[0]-(row[0]-delay))>45:continue
            paired+=1
            hits+=math.dist(row[1:4],nearest[1:4])<.9 and math.dist(row[4:],nearest[4:])<.32
        if paired>=35:scores.append((hits/paired,delay,hits,paired))
    assert scores and max(scores)[0]>.5,("late root and actual bones",max(scores,default=None))
    print("late-join motion score, fixed delay, matched and paired samples",max(scores),flush=True)
    host.step(f"kill_variant {dog}")
    wait(lambda: "alive=false" in client.step(f"dog_state {dog}"),"physical corpse superseded animation")
    host.step("leave")
    client.status_until("status Idle")
    print("PASS interpolated mutant render transform, separate native root, foot/head pose, rejoin and death",flush=True)


def harvest(host,client,cleanup):
    host.step("quiet_site")
    bodies=[]
    for fixture in ("empty", "parts", "natural", "parts", "parts"):
        dog=int(re.search(r"dog (\d+)",host.step("dog")).group(1))
        wait(lambda:"runtime=true" in host.step(f"inspect {dog}"),"mutant online before death",15)
        host.step(f"kill_variant {dog}")
        if fixture!="natural":
            host.step(f"harvest_fixture_{fixture} {dog}")
        bodies.append(dog)
        # Space the ragdolls so each has a clear use ray.
        host.step(f"offset_from {dog}")
    host.step("host")
    link=PickupLink()
    cleanup.callback(link.close)
    def enter(first=False):
        client.step(f"join {link.port}")
        if first:
            time.sleep(3)
            client.step("character")
        time.sleep(12)
        client.step("resume",100)
        client.status_until(IN_MAP)
        client.step("knife")
        wait(lambda:"active=wpn_knife" in client.step("harvest_ui"),"knife in hands",12)
    enter(True)
    def stock(game,action):
        result=game.step(action)
        text=re.search(r"stock=([^\s]*)",result)[1]
        return {sec:int(n) for sec,n in re.findall(r"([a-z0-9_]+)=(\d+)",text)}
    def open_body(dog):
        link.arm("observe_empty_harvest")
        client.step(f"harvest_aim {dog}")
        time.sleep(.8)
        def aimed():
            client.step(f"harvest_look {dog}")
            hit=client.step("aim")
            distance=re.search(r"target distance=([\d.]+)",hit)
            if f"aim {dog}\n" in hit and distance and float(distance[1])<1.95:return True
            client.step(f"harvest_aim {dog}")
            return False
        wait(aimed,"crosshair on physical mutant corpse",15)
        for _ in range(3):
            client.step("use")
            time.sleep(.8)
            shown=client.step("harvest_ui")
            if link.seen.is_set():
                assert "shown=false" in shown, "empty corpse opened a loot dialog"
                return {}
            if "shown=true" in shown:return stock(client,"harvest_ui")
            client.step(f"harvest_aim {dog}")
            wait(aimed,"use ray returned to the same corpse",6)
        raise RuntimeError(f"mutant loot dialog did not open for {dog}")
    tested=0
    for dog in bodies:
        before=open_body(dog)
        authoritative=stock(host,f"harvest_saved {dog}")
        assert before==authoritative,(before,authoritative)
        if dog==bodies[0]:assert not before, "empty fixture offered a part"
        if not before:continue
        client.step("harvest_close")
        assert open_body(dog)==before,"reopening rolled different parts"
        host.step(f"harvest_host_open {dog}")
        assert stock(host,"harvest_ui")==before,"host UI saw different stock"
        host.step("harvest_close")
        part=next(iter(before))
        after=before.copy()
        after[part]-=1
        if not after[part]: del after[part]
        bag=stock(client,"harvest_bag")
        mode=["repeat_harvest","lose_harvest","lose_harvest_ack"][tested]
        link.arm(mode)
        client.step(f"harvest_select {part}")
        assert link.seen.wait(12),"no real harvest transaction"
        if mode!="repeat_harvest":
            client.status_until("status Idle")
            enter()
            bag={}
        bag[part]=bag.get(part,0)+1
        wait(lambda:stock(client,"harvest_bag")==bag,"one confirmed part in actor inventory",20)
        assert stock(host,f"harvest_saved {dog}")==after,"authority consumed wrong amount"
        if mode=="repeat_harvest" and after:
            wait(lambda:stock(client,"harvest_ui")==after,"refreshed stock",12)
            client.step("harvest_all")
            for sec,n in after.items():bag[sec]=bag.get(sec,0)+n
            wait(lambda:stock(client,"harvest_bag")==bag,"take all inventory",20)
            assert not stock(host,f"harvest_saved {dog}")
        client.step("harvest_close")
        tested+=1
        if tested==3:break
    assert tested==3,"missing harvest transaction case"
    client.step("leave")
    time.sleep(3)
    enter()
    assert not stock(client,"harvest_bag"),"acknowledged portion issued again with a new kit"
    host.step("leave")
    client.status_until("status Idle")
    print("PASS shared mutant loot UI, stable stock, delivery, duplicate request and two recovery boundaries",flush=True)


def main():
    ARCHIVE.mkdir()
    print(ARCHIVE, flush=True)
    with contextlib.ExitStack() as cleanup:
        host, client = Game("Game"), Game("Game copy")
        for game in (host, client):
            cleanup.callback(game.close)
            game.start()
        host.step("load")
        time.sleep(14)
        host.step("resume", 100)
        host.step("join 54321")
        host.status_until("status Idle")
        assert "coop join requires the main menu" in host.log()
        if "--mutant-view" in sys.argv:
            return mutant_view(host,client)
        if "--harvest" in sys.argv:
            return harvest(host,client,cleanup)
        if "--stalker" in sys.argv or "--npc-life" in sys.argv:
            return stalkers(host,client)
        if "--stalker-switch" in sys.argv:
            return switched_stalker(host,client)
        if "--box-lifecycle" in sys.argv:
            return box_lifecycle(host,client)
        if "--corpse-view" in sys.argv:
            return corpse_view(host,client)
        if "--solo-regression" in sys.argv:
            return solo_regression(host,client)
        if "--dynamic-squad" in sys.argv:
            return dynamic_squad(host,client)
        if "--earned-shot" in sys.argv:
            return earned_shot(host,client,cleanup)
        if "--busy-join" in sys.argv:
            return busy_join(host,client,cleanup)
        if "--gear-host" in sys.argv:
            return host_equipment(host,client,cleanup)
        if "--gear-trade" in sys.argv:
            return equipment_trade(host,client,cleanup)
        if "--cash" in sys.argv:
            return cash_pickup(host,client,cleanup)
        if "--arriving-items" in sys.argv:
            return arriving_items(host,client)
        if "--world-gear" in sys.argv:
            return world_gear(host,client)
        if "--stalker-birth" in sys.argv or "--loot-birth" in sys.argv:
            return new_stalker(host,client)
        if "--stalker-retire" in sys.argv:
            return retired_stalkers(host,client)
        if "--consumables" in sys.argv:
            return consumables(host,client)
        if "--switch" in sys.argv:
            return switched_mutant(host,client)
        if "--variants" in sys.argv or "--family-sweep" in sys.argv:
            return variants(host,client)
        if "--shot" in sys.argv or "--npc-shot" in sys.argv:
            return shots(host,client,cleanup)
        if "--return" in sys.argv:
            return returns(host,client,cleanup)
        box = "--box" in sys.argv
        if box:
            owner = int(re.search(r"fixture (\d+)",host.step("spawn_box")).group(1))
        else:
            owner = int(re.search(r"owner (\d+)",host.step("find_npc")).group(1))
            host.step("kill_npc")
        time.sleep(3)
        children=[]
        for _ in range(2):
            child=host.step("seed_bag")
            assert "alive=false" in child, child
            children.append(int(re.search(r"child (\d+)",child).group(1)))
        fixtures = [int(re.search(r"fixture (\d+)",host.step("spawn")).group(1)) for _ in range(4)]
        wall_item,wall_vertex=map(int,re.search(r"wall item=(\d+) observer_vertex=(\d+)",host.step("wall")).groups())
        fixture = fixtures[0]
        time.sleep(2)
        for item in fixtures+children:
            host.step(f"condition {item}")
        host.step("host")
        if not box:
            host.step(f"corpse_geometry {owner}")
        link = PickupLink()
        cleanup.callback(link.close)
        join = f"join {link.port}"
        client.step(join)
        time.sleep(3)
        client.step("character")
        time.sleep(12)
        client.step("resume",100)
        client.status_until(IN_MAP)
        host.status_until(IN_MAP)
        print("both InMap, medkit", fixture, flush=True)
        client.step(f"approach {owner}")
        time.sleep(1.5)
        host.step("lock_corpse")
        client.step(f"take {children[0]}")
        def refused(reason,since=0):
            client.step("status")
            return re.search(rf"coop pickup refused .*reason={reason}\b",client.log()[since:])
        wait(lambda: refused(0),"host refused locked corpse",12)
        assert f"parent={owner}" in host.step(f"inspect {children[0]}")
        host.step("unlock_corpse")
        if not box:
            def corpse_aligned():
                def centers(game):
                    observation=game.step(f"corpse_geometry {owner}")
                    match=re.search(r"bone=([\d. -]+) physics=([\d. -]+)",observation)
                    return [tuple(map(float,group.split())) for group in match.groups()]
                return all(math.dist(a,b)<.3 for a,b in zip(centers(host),centers(client)))
            wait(corpse_aligned,"spine and physical pelvis agree with host",12)
        if "--script-loot" in sys.argv:
            client.step(f"approach {owner}")
            time.sleep(1.5)
            client.step("take_pair "+" ".join(map(str,children)))
        else:
            def aim_at_body():
                for side in range(8):
                    client.step(f"face_body {owner} {side}")
                    time.sleep(.45)
                    for _ in range(3):
                        client.step(f"look_body {owner}")
                        aim = client.step("aim")
                        distance = re.search(r"target distance=([\d.]+)", aim)
                        if f"aim {owner}\n" in aim and distance and float(distance[1]) < 1.95:
                            return
                raise RuntimeError("could not aim at corpse from any side")
            aim_at_body()
            time.sleep(1)
            def open_corpse():
                if "menu shown=true" in client.step("menu"):
                    return True
                client.step("aim")
                client.step("use")
                time.sleep(.6)
            wait(open_corpse,"opened corpse inventory",20)
            for item in children:
                assert "corpse cell=true" in client.step(f"menu {item}")
            client.step("take_all")
        wait(lambda: "marked=2" in client.step("bag"), "two items looted from corpse", 30)
        for item in children:
            assert "runtime=false server=false" in host.step(f"inspect {item}")
        if "--script-loot" not in sys.argv:
            assert "menu shown=true" in client.step("menu")
            for item in children:
                wait(lambda: "corpse cell=false" in client.step(f"menu {item}"), "corpse cell removed")
            client.step("use")
        print("PASS ordered pickup from", "box" if box else "corpse", "with both items in client inventory",flush=True)
        def reconnect():
            client.step(join)
            time.sleep(12)
            client.step("resume",100)
            client.status_until(IN_MAP)
        if "--corpse-return" in sys.argv or box:
            def open_menu():
                aim_at_body()
                time.sleep(1.2)
                wait(open_corpse,"open body to return items",20)
            def stored(game,n):
                return f"stored={n}" in game.step(f"corpse_marked {owner}")
            open_menu()
            link.arm("hold_withdraw")
            client.step("put_marked 1")
            assert link.seen.wait(12),"withdrawal not sent"
            host.step("readonly" if box else "lock_corpse")
            link.release.set()
            wait(lambda: "marked=2" in client.step("bag"),"refunded after corpse locked",20)
            assert stored(host,0) and stored(client,0)
            host.step("writable" if box else "unlock_corpse")
            time.sleep(.7)
            link.arm("repeat_withdraw")
            client.step("put_marked 2")
            assert link.seen.wait(12)
            for game in (host,client):
                wait(lambda: stored(game,2),game.base.name+" corpse holds both issued items",20)
            assert "marked=0" in client.step("bag")
            client.step("use")
            client.step("leave")
            time.sleep(4)
            reconnect()
            assert stored(host,2) and stored(client,2)
            open_menu()
            client.step("take_all")
            wait(lambda: "marked=2" in client.step("bag"),"both deposited items can be looted after rejoin",25)
            assert stored(host,0) and stored(client,0)
            host.step("leave")
            client.status_until("status Idle")
            print("PASS", "common inventory box" if box else "corpse",
                  "loot menu deposit, access revoked during withdrawal, refund, batch, duplicate and late join",flush=True)
            return
        client.step("leave")
        time.sleep(4)
        reconnect()
        if "--corpse-only" in sys.argv:
            host.step("leave")
            time.sleep(4)
            client.status_until("status Idle")
            return
        before = client.step("bag")
        assert "marked=0" in before, before
        client.step(f"stand_vertex {wall_vertex}")
        time.sleep(1.5)
        client.step(f"take {wall_item}")
        wait(lambda: "coop pickup obstructed " in host.log() or (host.step("status") and False),
             "host geometry blocked nearby item",12)
        assert "server=true" in host.step(f"inspect {wall_item}")
        assert "marked=0" in client.step("bag")
        client.step(f"far {fixture}")
        time.sleep(1)
        prior_log=len(client.log())
        client.step(f"take {fixture}")
        wait(lambda: refused(1,prior_log), "out-of-range refusal", 8)
        assert "server=true" in host.step(f"inspect {fixture}")
        prior_commits = host.log().count("coop pickup host commit")
        prior_grants = client.log().count("coop pickup inventory verified")
        client.step(f"face_item {fixture}")
        time.sleep(1.5)
        client.step(f"aim_item {fixture}")
        time.sleep(.5)
        client.step("aim")
        link.arm("repeat_request")
        client.step("use_down")
        time.sleep(.35)
        client.step("use_up")
        def received():
            return "marked=1" in client.step("bag")
        wait(received, "client owns correct medkit", 30)
        assert "marked=0" in host.step("bag")
        assert "runtime=false server=false" in host.step(f"inspect {fixture}")
        for game in (host,client):
            game.status_until(IN_MAP)
        assert "coop pickup delivered" in host.log()
        assert "coop pickup inventory verified" in client.log()
        assert link.seen.is_set() and host.log().count("coop pickup host commit")==prior_commits+1
        assert client.log().count("coop pickup inventory verified")==prior_grants+1
        client.step("leave")
        time.sleep(4)
        reconnect()
        assert "marked=0" in client.step("bag")
        for item, failure in zip(fixtures[1:3], ("lose_result","lose_ack")):
            client.step(f"approach {item}")
            time.sleep(1.5)
            link.arm(failure)
            client.step(f"take {item}")
            assert link.seen.wait(15), failure
            client.status_until("status Idle")
            assert "runtime=false server=false" in host.step(f"inspect {item}")
            reconnect()
            wait(received, "recovered exactly one medkit", 30)
            client.status_until(IN_MAP)
            host.status_until(IN_MAP)
            print("PASS recovered after",failure,flush=True)
        raced=fixtures[-1]
        client.step(f"approach {raced}")
        time.sleep(1.5)
        link.arm("hold_request")
        client.step(f"take {raced}")
        assert link.seen.wait(10)
        host.step(f"approach {raced}")
        time.sleep(1.5)
        host.step(f"take {raced}")
        wait(lambda: "marked=1" in host.step("bag"), "host wins race")
        link.release.set()
        time.sleep(2)
        client.status_until(IN_MAP)
        assert "marked=1" in client.step("bag"), "second copy awarded to loser"
        assert re.search(r"coop pickup refused .* reason=0",client.log())
        host.step("leave")
        time.sleep(4)
        client.status_until("status Idle")
        print("PASS distance, contact, duplicate request, inventory, both delivery interruptions, competing pickup, reconnect and host leave", flush=True)

if __name__ == "__main__":
    main()
