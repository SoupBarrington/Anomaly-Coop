from pathlib import Path
import re
import subprocess

root=Path(__file__).resolve().parents[2]
runtime=root/'Docs/runtime/b11'
death=(runtime/'death_manager.script').read_bytes().decode('latin1')
item=(runtime/'itms_manager.script').read_bytes().decode('latin1')
fn=re.search(r'function spawn_with_condition\(.*?\nend',death,re.S)[0]
ammo=re.search(r'local num_in_box = ini_sys:r_u32\(section, "box_size"\).*?return se_tbl',item,re.S)[0]
test='''function print(s) io.write(s,'\\n') end
function check(ok,msg) if not ok then error(msg) end end
local mode=false
local reads, registers=0,0
local obj={id=42}
function alife_create(...) if mode then return obj end end
local npc={position=function()return 0 end,level_vertex_id=function()return 0 end,game_vertex_id=function()return 0 end,id=function()return 1 end}
utils_stpk={get_item_data=function(o) check(o==obj,"nil passed to packet parser");reads=reads+1;return {} end,set_item_data=function(d,o)check(d.condition==0.5 and o==obj,"condition lost")end}
local sim={register=function(s,o)check(o==obj,"wrong register");registers=registers+1 end}
function alife()return sim end
'''+fn+'''
check(spawn_with_condition(npc,"test",0.5)==nil and reads==0 and registers==0,"nil refusal mutated state")
mode=true;check(spawn_with_condition(npc,"test",0.5)==42 and reads==1 and registers==1,"normal condition spawn changed")
ini_sys={r_u32=function()return 2 end}
local calls,records=0,0
function alife_record(o)check(o~=nil,"nil record");records=records+1 end
sim.create_ammo=function()calls=calls+1;if mode and calls~=2 then return {id=calls} end end
function ammo_spawn()
local section="ammo";local t={ammo=5};local self={Debug=false};local pid=1
'''+ammo+'''
end
mode=false;local a=ammo_spawn();check(#a==0 and records==0 and calls==3,"refusal ammo accounting")
mode=true;calls=0;local a=ammo_spawn();check(#a==2 and records==2 and a[1].id==1 and a[2].id==3,"mixed refusal counted stale item")
print("PASS real Lua spawn rejection: no nil packet/register, normal condition preserved, ammo counts only successful objects")
'''
out=root/'.graphify-build/b11-spawn-lua-test.lua'
out.write_bytes(test.encode('latin1'))
exe=root/'Engine/xray-monolith/src/3rd party/luajit-2/src/host/minilua.exe'
subprocess.run([str(exe),str(out)],check=True)
