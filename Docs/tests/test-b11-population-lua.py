from pathlib import Path
import re,subprocess
root=Path(__file__).resolve().parents[2]
runtime=root/'Docs/runtime/b11'
def extract(name,signature):
    source=(runtime/name).read_bytes().decode('latin1')
    return re.search(re.escape(signature)+r'.*?\nend',source,re.S)[0]
functions=extract('smart_terrain.script','function se_smart_terrain:try_respawn()')+'\n'+extract('sim_board.script','function simulation_board:fill_start_position()')
script='''function check(ok,msg) if not ok then error(msg) end end
se_smart_terrain={};simulation_board={}
local available_sects={}
'''+functions+'''
local callbacks,created,fill_calls=0,0,0
function SendScriptCallback(...)callbacks=callbacks+1 end
function has_alife_info(...)return false end
function IsSurvivalMode()return false end
function iempty_table(t)for k in pairs(t)do t[k]=nil end end
simulation_objects={available_by_id={}}
game={get_game_time=function()return {diffSec=function()return 100 end} end}
ui_options={get=function()return 1 end}
xr_logic={pick_section_from_condlist=function()return 1 end}
db={actor={}}
ini_sys={r_bool_ex=function()return false end}
math={random=function(a,b)return a end}
SIMBOARD={create_squad=function()created=created+1;return {id=10,squad_members=function()return function()end end}end}
axr_main={config={r_value=function()return false end}}
function ini_file()return {section_for_each=function()fill_calls=fill_calls+1 end}end
local function smart()return {id=1,respawn_params={population={num=1,squads={"simulation_cat"}}},already_spawned={population={num=0}},default_faction="monster",respawn_idle=1}end
coop={population_allowed=function()return false end}
local denied=smart();se_smart_terrain.try_respawn(denied)
local board={};simulation_board.fill_start_position(board)
check(callbacks==0 and created==0 and fill_calls==0,"mirror callback/spawn escaped")
check(denied.last_respawn_update==nil and denied.already_spawned.population.num==0 and board.start_position_filled==nil,"mirror mutated population state")
coop.population_allowed=function()return true end
local allowed=smart();se_smart_terrain.try_respawn(allowed);simulation_board.fill_start_position(board)
check(callbacks==2 and created==1 and fill_calls==1,"authority population changed")
check(allowed.last_respawn_update~=nil and allowed.already_spawned.population.num==1 and board.start_position_filled==true,"authority counters missing")
coop=nil;local solo=smart();se_smart_terrain.try_respawn(solo)
check(created==2 and solo.already_spawned.population.num==1,"legacy engine fallback changed")
io.write("PASS real Lua population: denial before callbacks/timers/creation, authority respawn and initial fill, legacy fallback\\n")
'''
out=root/'.graphify-build/b11-population-lua.lua';out.write_bytes(script.encode('latin1'))
subprocess.run([str(root/'Engine/xray-monolith/src/3rd party/luajit-2/src/host/minilua.exe'),str(out)],check=True)
