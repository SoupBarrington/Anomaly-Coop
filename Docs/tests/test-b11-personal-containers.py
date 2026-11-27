from pathlib import Path
import re, subprocess
root = Path(__file__).resolve().parents[2]
source = 'UICreateStash={};containers={[43]={}}\n'
for file, signature in [('bind_container.script','function access_inventory('),('item_backpack.script','function actor_on_item_use('),('item_backpack.script','function UICreateStash:OnAccept(')]:
    text = (root/'Docs/runtime/b11'/file).read_bytes().decode('latin1')
    source += re.search(re.escape(signature)+r'.*?\nend', text, re.S)[0]+'\n'
source += r'''
local released,events,legacy,requests,closed=0,0,0,0,0
local allowed=false
local created={id=90,clsid=function()return 1 end}
local pack={id=function()return 42 end,section=function()return "backpack" end}
local tool={id=function()return 43 end,section=function()return "itm_actor_backpack" end}
db={actor={item_in_slot=function()return pack end,position=function()return {}end,level_vertex_id=function()return 7 end,game_vertex_id=function()return 1 end,character_name=function()return "player" end}}
level={get_bounding_volume=function()return {min={y=0}}end,vertex_id=function()return 7 end,map_add_object_spot_ser=function()end}
function vec_set(v)return {y=v.y}end
function alife_object()return nil end
function IsInvbox()return true end
function alife()return {set_switch_online=function()end,set_switch_offline=function()end}end
function alife_release()released=released+1 end
function alife_release_id()released=released+1 end
function CreateTimeEvent()events=events+1 end
function SendScriptCallback()end
function strformat(a,b)return a end
game={translate_string=function(s)return s end}
actor_menu={set_msg=function()end}
local storage={}
alife_storage_manager={get_state=function()return storage end}
function alife_create()legacy=legacy+1;return created end
coop={create_personal_container=function(id,section,pos,lv,gv)
 requests=requests+1
 if (section=="hidden_box" and id~=43) or (section=="inv_backpack" and id~=42) or lv~=7 or gv~=1 then error("wrong source/placement")end
 if allowed then return created end
end}
local ui={id=42,section="backpack",input={GetText=function()return ""end},Close=function()closed=closed+1 end}
local function run()containers[43]={};access_inventory(tool);actor_on_item_use(tool);UICreateStash.OnAccept(ui)end
run()
if requests~=3 or legacy~=0 or released~=0 or events~=0 or containers[43].id~=nil then error("denied request consumed item, scheduled action or fell back")end
allowed=true;run()
if requests~=6 or legacy~=0 or released~=2 or events~=2 or containers[43].id~=90 then error("success path changed")end
coop=nil;run()
if legacy~=3 or released~=4 or events~=4 or closed~=3 then error("old engine fallback changed")end
io.write("PASS real personal-container Lua: correct source IDs, no fallback/consumption on denial, success actions and old-engine fallback\n")
'''
out = root/'.graphify-build/b11-personal-containers.lua'
out.write_bytes(source.encode('latin1'))
subprocess.run([str(root/'Engine/xray-monolith/src/3rd party/luajit-2/src/host/minilua.exe'), str(out)], check=True)
