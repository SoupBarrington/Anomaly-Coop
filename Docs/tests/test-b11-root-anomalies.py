from pathlib import Path
import re, subprocess
root = Path(__file__).resolve().parents[2]
source = 'anomaly_zone_binder={}\n'
for name, signature in [('bind_anomaly_zone.script','function anomaly_zone_binder:spawn_artefact_randomly()'),('bind_anomaly_field.script','function dyn_anomalies_spawn()')]:
    text = (root/'Docs/runtime/b11'/name).read_bytes().decode('latin1')
    source += re.search(re.escape(signature)+r'.*?\nend', text, re.S)[0]+'\n'
source += r'''
local calls=0
coop={population_allowed=function()calls=calls+1;return false end}
anomaly_zone_binder.spawn_artefact_randomly(nil)
dyn_anomalies_spawn()
if calls~=2 then error("source gate missing")end
coop.population_allowed=function()return true end
arty_collection={test={"af_test"}}
artefact_ways_by_id={};artefact_points_by_id={};parent_zones_by_artefact_id={}
math={random=function(n)return 1 end}
function print_debug()end
function patrol()return {count=function()return 2 end,point=function()return {y=0}end}end
local success=false
function alife_create_item()if success then return {id=99}end end
local function zone()return {cur_layer=1,forced_spawn_override=true,forced_artefact="test",spawned_count=0,
 ini={r_string_ex=function()return "field"end},get_artefact_path=function()return "path"end,
 object={level_vertex_id=function()return 7 end,game_vertex_id=function()return 1 end},artefact_ways_by_id={},artefact_points_by_id={}}end
local denied=zone();anomaly_zone_binder.spawn_artefact_randomly(denied)
if denied.spawned_count~=0 or artefact_ways_by_id[99]~=nil then error("nil artefact registered")end
success=true
local accepted=zone();anomaly_zone_binder.spawn_artefact_randomly(accepted)
if accepted.spawned_count~=1 or artefact_ways_by_id[99]~="path" or parent_zones_by_artefact_id[99]~=accepted then error("authority artefact path changed")end
coop=nil
local legacy=zone();anomaly_zone_binder.spawn_artefact_randomly(legacy)
if legacy.spawned_count~=1 then error("legacy fallback changed")end
io.write("PASS real anomaly sources: mirror refusal before state/access, nil artefact safe, authority success and legacy fallback\n")
'''
out = root/'.graphify-build/b11-root-anomalies.lua'
out.write_bytes(source.encode('latin1'))
subprocess.run([str(root/'Engine/xray-monolith/src/3rd party/luajit-2/src/host/minilua.exe'), str(out)], check=True)
