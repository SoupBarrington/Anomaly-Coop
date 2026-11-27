from pathlib import Path
import hashlib, subprocess, sys
root=Path(__file__).resolve().parents[2]
source=Path(sys.argv[1]) if len(sys.argv)>1 else root/'Game/gamedata/scripts/bind_item.script'
raw=source.read_bytes()
test=(root/'Docs/tests/b12-item-roundtrip.lua').read_text()
test=test.replace("local expect_old=arg[2]=='--expect-stale'",'local expect_old='+str('--expect-stale' in sys.argv).lower())
test=test.replace("local source=arg[1] or 'Game/gamedata/scripts/bind_item.script'",'')
test=test.replace('dofile(source)',raw.decode('latin1'))
out=root/'.graphify-build/b12-item-roundtrip.lua';out.write_bytes(test.encode('latin1'))
print('Source:',source,'SHA256:',hashlib.sha256(raw).hexdigest(),flush=True)
result=subprocess.run([str(root/'Engine/xray-monolith/src/3rd party/luajit-2/src/host/minilua.exe'),str(out)],capture_output=True,text=True)
print(result.stdout,end='');print(result.stderr,end='')
if result.returncode or 'PASS bind_item roundtrip:' not in result.stdout: sys.exit(1)
