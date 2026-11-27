from pathlib import Path
import re, subprocess
root=Path(__file__).resolve().parents[2]
source='generic_object_binder={};item_binder={}\nlocal item_uses={}\nlocal item_condition={}\n'
for name, signatures in [('bind_monster.script',['generic_object_binder:net_spawn','generic_object_binder:net_destroy']),('bind_item.script',['item_binder:net_spawn','item_binder:update','item_binder:net_destroy'])]:
    text=(root/'Docs/runtime/b11'/name).read_bytes().decode('latin1')
    for sig in signatures:
        source+=re.search('function '+re.escape(sig)+r'\(.*?\nend',text,re.S)[0]+'\n'
source+=r'''
function check(v,msg)if not v then error(msg)end end
local mirror=true
coop={is_mirror_object=function()return mirror end}
local spawned,destroyed,updates,added,removed,enemies,deleted,callbacks=0,0,0,0,0,0,0,0
object_binder={net_spawn=function()spawned=spawned+1;return true end,net_destroy=function()destroyed=destroyed+1 end,update=function()updates=updates+1 end}
local obj={id=function()return 7 end,alive=function()return true end,set_callback=function()end,section=function()return "medkit"end,name=function()return "fixture"end}
local se={id=7}
function alife_object()return se end
function SendScriptCallback()callbacks=callbacks+1 end
db={add_obj=function()added=added+1 end,add_enemy=function()enemies=enemies+1 end,del_obj=function()removed=removed+1 end,delete_enemy=function()deleted=deleted+1 end,offline_objects={},spawned_vertex_by_id={}}
callback={};xr_sound={stop_sounds_by_id=function()end};xr_combat_ignore={fighting_with_actor_npcs={}}
USE_MARSHAL=false
local mob={object=obj}
check(generic_object_binder.net_spawn(mob,se)==true and added==1 and enemies==1 and callbacks==0,"mirror spawn side effects/registration")
mirror=false
generic_object_binder.net_destroy(mob)
check(removed==1 and deleted==1 and destroyed==1 and callbacks==0,"cleanup after classification lost")
local setups=0
smart_terrain={setup_gulag_and_logic_on_spawn=function()setups=setups+1 end};modules={stype_mobile=1}
local ordinary={object=obj}
check(generic_object_binder.net_spawn(ordinary,se)==true and callbacks==1 and setups==1,"authority monster path changed")
local state={device_condition={[7]=0.5}}
alife_storage_manager={get_state=function()return state end}
function print_dbg()end
function IsItem()return true end
obj.set_condition=function()error("mirror condition mutation")end
mirror=true
local item={object=obj}
check(item_binder.net_spawn(item,se),"item base spawn failed")
item_binder.update(item,1)
mirror=false;item_binder.update(item,1)
check(updates==0 and state.device_condition[7]==0.5 and item.first_update==nil,"mirror migrated cached state")
item_binder.net_destroy(item)
check(destroyed==2 and item.coop_mirror==nil,"item cleanup failed")
local conditions=0;obj.set_condition=function(_,v)check(v==0.5,"wrong condition");conditions=conditions+1 end
local personal={object=obj};item_binder.net_spawn(personal,se);item_binder.update(personal,1)
check(updates==1 and conditions==1 and state.device_condition[7]==nil and personal.multiuse==true,"personal restore changed")
io.write("PASS full Lua binders: common registration without simulation callbacks, cleanup after registry reset, item cache isolation, authority monster and personal item restoration\n")
'''
out=root/'.graphify-build/b11-mirror-binders.lua';out.write_bytes(source.encode('latin1'))
subprocess.run([str(root/'Engine/xray-monolith/src/3rd party/luajit-2/src/host/minilua.exe'),str(out)],check=True)
