"""Compile real guard prefixes; fail if any monster update override lacks a gate."""
import re
from pathlib import Path

root = Path(__file__).resolve().parents[2]
src = root / 'Engine/xray-monolith/src/xrGame'
entries = []
for path in sorted((src / 'ai/monsters').rglob('*.cpp')):
    text = path.read_bytes().decode('latin1')
    for m in re.finditer(r'void (\w+)::(UpdateCL|shedule_Update)\(([^)]*)\)\s*\{', text):
        end = text.find('// End coop monster gate.', m.end())
        assert end >= 0 and end-m.end() < 550, f'Missing entry guard: {path}:{m[1]}::{m[2]}'
        entries.append((m[1], m[2], m[3], text[m.start():end] + '\n ++simulation_calls;\n}\n'))
text = (src / 'CustomMonster.cpp').read_bytes().decode('latin1')
for method in ('UpdateCL', 'shedule_Update', 'Exec_Visibility', 'update_sound_player'):
    m = re.search(r'void (CCustomMonster)::(' + method + r')\(([^)]*)\)\s*\{', text)
    end = text.find('// End coop monster gate.', m.end())
    assert end >= 0 and end-m.end() < 650, method
    entries.append((m[1], m[2], m[3], text[m.start():end] + '\n ++simulation_calls;\n}\n'))
assert len(entries) >= 22
world = (src / 'coop_world.cpp').read_text(encoding='utf-8-sig')
helpers = '\n'.join(re.search(r'(?:bool|void) ' + name + r'\(.*?\n\}', world, re.S)[0]
                    for name in ('coop_world_block_monster_ai', 'coop_world_monster_ran', 'coop_world_block_stalker_ai'))
code = '''#include "coop_mirror_audit.h"
#include "coop_offline_schedule_gate.h"
#include <cstdio>
#include <stdexcept>
using u32=unsigned;
void check(bool v,const char* m) { if(!v) throw std::runtime_error(m); }
struct CObject { virtual ~CObject()=default; int spatial=0; void UpdateCL(){++spatial;} void shedule_Update(u32){++spatial;} };
struct CGameObject:CObject { int simulation_calls=0; };
'''
classes = {e[0] for e in entries}
for cls in ['CCustomMonster', 'CBaseMonster'] + sorted(classes - {'CCustomMonster', 'CBaseMonster'}):
    parent = 'CGameObject' if cls == 'CCustomMonster' else ('CCustomMonster' if cls in ('CBaseMonster','CAI_Rat') else 'CBaseMonster')
    methods = ''.join(f'void {method}({args});' for c,method,args,_ in entries if c==cls)
    if cls=='CPoltergeist':methods+='void update_mirror_particles(){}'
    code += f'struct {cls}:{parent} {{ {methods} }};\n'
code += '''struct CAI_Stalker:CCustomMonster {};
struct CActor:CGameObject {};
template<class T> T smart_cast(CGameObject* o){return dynamic_cast<T>(o);}
coop_world::OfflineScheduleGate offline_gate;
coop_world::MirrorAudit mirror_audit;
'''+helpers+'\n'+''.join(e[3] for e in entries)
code += 'int main(){try {\n'
for cls,method,args,_ in entries:
    call=f'o.{cls}::{method}('+('1' if args else '')+');'
    code += f'''{{ {cls} o; int registry=0;
        {call} check(o.simulation_calls==1,"standalone entry");
        check(offline_gate.prepare() && mirror_audit.prepare(),"prepare");
        check(offline_gate.attach(&registry) && mirror_audit.attach(&registry),"attach");
        {call}
        offline_gate.cancel_pending(); mirror_audit.cancel_pending();
        {call} check(o.simulation_calls==1,"mirror or deferred unload ran simulation");
        check(o.spatial=={2 if method in ('UpdateCL','shedule_Update') else 0},"spatial maintenance");
        coop_world::MirrorAudit::Counts c{{}}; check(mirror_audit.snapshot(&registry,c),"snapshot");
        for(unsigned i=20;i<=22;++i) check(c[i]==0,"mirror simulation counter");
        check(c[16]+c[17]+c[18]+c[19]==2,"missing blocked counter");
        check(offline_gate.unload(&registry) && mirror_audit.detach(&registry),"unload");
        {call} check(o.simulation_calls==2,"solo recovery");
    }}\n'''
code += '''int registry=0; CActor actor; CAI_Stalker stalker;
check(offline_gate.prepare() && offline_gate.attach(&registry),"type gate");
check(!coop_world_block_monster_ai(&actor,coop_world::MirrorWork::MonsterFrameBlocked),"actor intercepted");
check(!coop_world_block_monster_ai(&stalker,coop_world::MirrorWork::MonsterFrameBlocked),"stalker misclassified");
puts("PASS native monster guards: all update overrides, deferred vision/sound, spatial maintenance, disconnect and solo recovery");
}catch(const std::exception& e){fprintf(stderr,"FAIL %s\\n",e.what());return 1;} return 0;}
'''
out = root / '.graphify-build/b11-tests/b11-monster-gates.cpp'
out.write_text(code, encoding='utf-8')
print(f'Generated {len(entries)} native monster entry tests')
