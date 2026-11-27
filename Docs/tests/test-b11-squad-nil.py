from pathlib import Path
import re, subprocess
root = Path(__file__).resolve().parents[2]
def extract(name, signature):
    source = (root/'Docs/runtime/b11'/name).read_bytes().decode('latin1')
    return re.search(re.escape(signature)+r'.*?\nend', source, re.S)[0]
source = 'simulation_board={};sim_squad_scripted={}\n'
source += '\n'.join([
    extract('utils_obj.script', 'function create_squad(section,smart_name)'),
    extract('sim_board.script', 'function simulation_board:create_squad('),
    extract('sim_board.script', 'function simulation_board:create_squad_at_named_location('),
    extract('sim_squad_scripted.script', 'function sim_squad_scripted:add_squad_member(')])
source += r'''
function tostring(v)return v end
string={find=function()return nil end}
function check(v,msg)if not v then error(msg)end end
local fail=true
local assigned,registered,created,callbacks=0,0,0,0
local squad={id=17,create_npc=function()created=created+1 end,squad_members=function()return function()end end}
local obj={id=23}
function alife_create(section,...) if fail then return nil end if section=="group" then return squad else return obj end end
ini_sys={section_exist=function()return true end,r_string_ex=function()return nil end}
utils_data={read_from_ini=function()return "1" end}
function ini_file()return {}end
function vector()return {set=function(self,...)return self end}end
function printf(...)end
function printe(...)end
function callstack()error("unexpected invalid config")end
function SendScriptCallback(...)callbacks=callbacks+1 end
function alife()return {actor=function()return {}end}end
simulation_objects={is_on_the_same_level=function()return false end}
local board={assign_squad_to_smart=function()assigned=assigned+1 end}
local smart={id=5,position={},m_level_vertex_id=6,m_game_vertex_id=7}
local group={register_member=function()registered=registered+1 end}
check(simulation_board.create_squad(board,smart,"group")==nil,"failed squad returned value")
check(simulation_board.create_squad_at_named_location(board,"location","group")==nil,"failed named squad returned value")
check(sim_squad_scripted.add_squad_member(group,"npc",{},6,7)==nil,"failed member returned value")
check(assigned==0 and registered==0 and created==0 and callbacks==0,"failure mutated group or called callback")
fail=false
check(simulation_board.create_squad(board,smart,"group")==squad,"success squad lost")
check(simulation_board.create_squad_at_named_location(board,"location","group")==squad,"success named squad lost")
check(sim_squad_scripted.add_squad_member(group,"npc",{},6,7)==23,"success member lost")
check(assigned==1 and registered==1 and created==2 and callbacks==1,"success paths changed")
SIMBOARD={smarts_by_names={test=smart},create_squad=function()return alife_create("group")end}
fail=true
check(create_squad("group","test")==nil and squad.scripted_target==nil,"utils failed squad dereferenced/mutated")
fail=false
check(create_squad("group","test")==squad and squad.scripted_target=="test","utils success changed")
io.write("PASS actual Lua squad functions: nil creation stops before population/registration/callbacks; all three success paths preserved\n")
'''
out = root/'.graphify-build/b11-squad-nil.lua'
for prefix in ['coop=nil\n', 'coop={population_allowed=function()return true end}\n']:
    out.write_bytes((prefix+source).encode('latin1'))
    subprocess.run([str(root/'Engine/xray-monolith/src/3rd party/luajit-2/src/host/minilua.exe'), str(out)], check=True)
