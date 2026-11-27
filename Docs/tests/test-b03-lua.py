"""Run the real B0.3 Lua logic against config-derived fixtures and engine boundaries."""
from pathlib import Path
import json
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]
ui_source = (ROOT / 'Docs/runtime/b03/ui_mm_faction_select.script').read_text(encoding='utf-8')
relation_lines = [line for line in ui_source.splitlines() if 'str_stats = str_stats .. "%c[0,150,150,150]' in line]
assert len(relation_lines) == 3 and all(line.isascii() and '150]- %c[' in line for line in relation_lines), 'corrupt relation markers'
CONFIG = ROOT / '.graphify-build/b0-configs/configs'
OUT = ROOT / '.graphify-build/b03-lua-tests'
OUT.mkdir(exist_ok=True)

def parse(path):
    sections, parents, current = {}, {}, None
    for raw in path.read_text(encoding='utf-8-sig', errors='replace').splitlines():
        line = raw.split(';', 1)[0].strip()
        match = re.match(r'\[([^]]+)\](?::(.*))?', line)
        if match:
            current = match[1]
            sections.setdefault(current, {})
            parents[current] = [p.strip() for p in (match[2] or '').split(',') if p.strip()]
        elif current and '=' in line:
            key, value = line.split('=', 1)
            sections[current][key.strip()] = value.strip()
    def resolved(name):
        result = {}
        for parent in parents.get(name, []):
            result.update(resolved(parent))
        result.update(sections[name])
        return result
    return {name: resolved(name) for name in sections}

def lua(value):
    if isinstance(value, dict):
        return '{' + ','.join('[' + lua(k) + ']=' + lua(v) for k, v in value.items()) + '}'
    return json.dumps(value, ensure_ascii=False)

fixtures = {name: parse(CONFIG / name) for name in (
    'items/settings/new_game_loadouts.ltx', 'plugins/new_game_start_locations.ltx', 'plugins/player_icons.ltx')}
(OUT / 'configs.json').write_text(json.dumps(fixtures), encoding='utf-8')
prefix = 'fixtures = ' + lua(fixtures) + '\n'
body = r'''
-- Bundled minilua omits these standard Lua base helpers.
function tostring(v) return type(v)=='string' and v or string.format('%g',v) end
function print(s) io.write(s,'\n') end
function ini_file(path)
    local data = assert(fixtures[path:gsub("\\","/")],path)
    local obj = {}
    function obj:section_exist(s) return data[s] ~= nil end
    function obj:line_exist(s,k) return data[s] and data[s][k] ~= nil end
    function obj:r_float_ex(s,k) return data[s] and tonumber(data[s][k]) end
    obj.r_float = obj.r_float_ex
    function obj:r_string_ex(s,k) return data[s] and data[s][k] end
    function obj:line_count(s) local n=0;for k in pairs(data[s] or {}) do n=n+1 end;return n end
    function obj:r_line(s,i)
        local keys={};for k in pairs(data[s] or {}) do keys[#keys+1]=k end;table.sort(keys)
        return true,keys[i+1],data[s][keys[i+1]]
    end
    return obj
end
function str_explode(text,sep)
    local result={};for s in (text..sep):gmatch('(.-)'..sep) do result[#result+1]=s:match('^%s*(.-)%s*$') end;return result
end
ini_sys={section_exist=function(_,s) return s ~= 'invalid' end}
local eco=1
game_difficulties={get_eco_factor=function() return eco end}
local state={}
alife_storage_manager={get_state=function() return state end}
function vector() return {set=function(self,x,y,z) self.x=x;self.y=y;self.z=z;return self end} end
local logs={}
function printf(fmt,...)
    local args={...};local i=0
    logs[#logs+1]=(fmt:gsub('%%s',function() i=i+1;return tostring(args[i]) end))
end
local sim=nil
function alife() return sim end
local graph_levels={[454]='l01_escape',[5341]='y04_pole',[5328]='y04_pole'}
function game_graph() return {
 valid_vertex_id=function(_,id) return graph_levels[id]~=nil end,
 vertex=function(_,id) return {level_id=function() return graph_levels[id] end} end} end
local function level_name(_,id) return id end
assert(loadfile('Docs/runtime/b03/ui_mm_faction_select.script'))
assert(loadfile('Docs/runtime/b03/ui_coop_character_create.script'))()
local function kit(faction)
    local items={}
    for item,value in pairs(fixtures['items/settings/new_game_loadouts.ltx'][faction..'_loadout']) do
        local v=str_explode(value,',')
        if v[1]=='false' and (not v[4] or eco<=tonumber(v[4])) then for i=1,tonumber(v[2]) do items[#items+1]=item end end
    end
    table.sort(items);return table.concat(items,',')
end
local points=starts('stalker','l01_escape');assert(#points>0)
local spawn=points[1];local gear=kit('stalker')
assert(#points==1 and spawn=='rookie_village','menu offered Meadow start on Cordon')
assert(starts('stalker','y04_pole')[1]=='pole_stalker_village')
assert(not validate('Tester','stalker',spawn,'ui_inGame2_no_data',gear,'l01_escape'),'validation without host graph')
sim={level_name=level_name}
assert(start_level('pole_stalker_village','l01_escape')=='y04_pole')
assert(not validate('Tester','stalker','pole_stalker_village','ui_inGame2_no_data',gear,'l01_escape'))
-- The authoritative graph wins even if the menu image/override was wrong.
graph_levels[454]='y04_pole'
assert(not validate('Tester','stalker',spawn,'ui_inGame2_no_data',gear,'l01_escape'))
graph_levels[454]=nil
assert(not validate('Tester','stalker',spawn,'ui_inGame2_no_data',gear,'l01_escape'))
graph_levels[454]='l01_escape'
print('PASS menu image aliases and authoritative graph validation (wrong map/invalid vertex)')
assert(validate('Tester','stalker',spawn,'ui_inGame2_no_data',gear,'l01_escape'))
assert(not validate('Tester','stalker',spawn,'ui_inGame2_no_data',gear,'l02_garbage'))
assert(not validate('Tester','stalker','default','ui_inGame2_no_data',gear,'l01_escape'))
assert(not validate('Tester','stalker',spawn,'bad_icon',gear,'l01_escape'))
assert(not validate('Tester','stalker',spawn,'ui_inGame2_no_data',gear..',invalid','l01_escape'))
assert(not validate('Tester','stalker',spawn,'ui_inGame2_no_data',gear..','..gear,'l01_escape'))
assert(not validate('Tester','stalker',spawn,'ui_inGame2_no_data','wpn_pm','l01_escape'))
for i=1,3 do eco=i;assert(validate('Tester','stalker',spawn,'ui_inGame2_no_data',kit('stalker'),'l01_escape')) end
assert(not validate('Tester','stalker',spawn,'ui_inGame2_no_data',kit('stalker')..',wpn_bm16','l01_escape'))
local expensive={kit('stalker')}
for item,value in pairs(fixtures['items/settings/new_game_loadouts.ltx'].stalker_loadout) do
    local v=str_explode(value,',')
    if v[1]=='true' and (not v[4] or eco<=tonumber(v[4])) then for i=1,tonumber(v[2]) do expensive[#expensive+1]=item end end
end
assert(not validate('Tester','stalker',spawn,'ui_inGame2_no_data',table.concat(expensive,','),'l01_escape'))
print('PASS config-derived starts, faction loadout, quantities, economy and icon checks')
assert(lookup('player')=='');assert(store('player','profile'));assert(lookup('player')=='profile')
state={};assert(lookup('player')=='');print('PASS profiles scoped to host world state')
local seen, count, removed={},0,{}
local old={id=function() return 99 end,section=function() return 'old_item' end};seen[99]=old
local actor_pos=vector():set(10,20,30)
local placements,camera_yaw=0,nil
local actor={id=function() return 1 end,iterate_inventory=function(self,fn) fn(self,old) end,
 set_character_community=function() end,set_character_icon=function() end,
 position=function() return actor_pos end,
 set_actor_position=function(self,pos,skip_collision,keep_speed)
    assert(skip_collision==false and keep_speed==false)
    placements=placements+1;actor_pos=vector():set(pos.x,pos.y,pos.z)
 end,
 set_actor_direction=function(self,yaw) camera_yaw=yaw end,
 money=function() return 123 end,give_money=function(self,n) assert(n==4877) end}
local server={set_character_name=function() end,set_profile_name=function() end}
db={actor=actor}
old.parent=function() return actor end
function alife() return {level_name=level_name,actor=function() return server end,object=function(_,id) return {id=id} end} end
function alife_release(obj) removed[obj.id]=true end
level={name=function() return 'l01_escape' end,object_by_id=function(id) return seen[id] end}
local owned=false
function alife_create_item(item) count=count+1;seen[count]={section=function() return item end,parent=function() return owned and actor or nil end};return {id=count} end
ini_sys.r_string_ex=function() return nil end
ini_sys.r_float_ex=function() return nil end
local notified=false;news_manager={send_tip=function() notified=true end}
assert(not apply('Tester','stalker','pole_stalker_village','ui_inGame2_no_data','wpn_pm',vector():set(1,2,3),0,true,5000))
assert(placements==0 and not removed[99],'bad saved start mutated actor/inventory')
assert(apply('Tester','stalker',spawn,'ui_inGame2_no_data','wpn_pm,novice_outfit',vector():set(1,2,3),1.25,true,5000))
assert(placements==1 and actor_pos.x==1 and actor_pos.y==2 and actor_pos.z==3 and camera_yaw==-1.25)
assert(removed[99] and notified)
assert(applied()==0 and count==0);seen[99]=nil
assert(applied()==0 and count==2);assert(applied()==0);owned=true;assert(applied()==1)
assert(placements==1,'inventory application must not teleport the actor again')
local found_coordinates=false
for _,line in ipairs(logs) do
    assert(not line:find('%%.4f'),'unsupported printf numeric format')
    if line:find('requested=(1,2,3)',1,true) then found_coordinates=true end
end
assert(found_coordinates,'placement coordinates not logged by real printf convention')
print('PASS inherited inventory removed before kit creation; returning player notified')
-- A runtime-only bolt has no A-Life entry. It must not be silently skipped.
local destroyed=false
local bolt={id=function() return 1012 end,section=function() return 'bolt' end,
 parent=function() return actor end,destroy_object=function() destroyed=true end}
seen[1012]=bolt
actor.iterate_inventory=function(self,fn) fn(self,bolt) end
function alife() return {level_name=level_name,actor=function() return server end,object=function(_,id) return nil end} end
assert(apply('Tester','stalker',spawn,'ui_inGame2_no_data','wpn_pm',vector():set(1,2,3),0,false,5000))
assert(placements==2 and camera_yaw==0)
assert(destroyed,'runtime bolt was not sent destroy')
local before=count
assert(applied()==0 and count==before,'kit created before old bolt released')
-- Reuse of the released numeric id by a world object must not stall admission.
seen[1012]={section=function() return 'boar' end,parent=function() return nil end}
assert(applied()==0 and count==before+1)
assert(applied()==1)
print('PASS runtime-only bolt destruction and released id reuse')
print('DONE B0.3 Lua logic tests; visual UI and real engine lifecycle still require game acceptance')
'''
script = OUT / 'test.lua'
script.write_text(prefix + body, encoding='utf-8')
runtime = ROOT / 'Engine/xray-monolith/src/3rd party/luajit-2/src/host/minilua.exe'
result = subprocess.run([str(runtime), str(script)], cwd=ROOT, capture_output=True, text=True)
print(result.stdout, end='')
print(result.stderr, end='')
raise SystemExit(result.returncode)
