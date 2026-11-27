local timers, messages = {}, {}
local se = {parent_id=2}
local item = {id=function() return 3 end,section=function() return "medkit" end}
local npc = {id=function() return 2 end,alive=function() return true end,
 position=function() return {distance_to=function() return 1 end} end,
 object=function() return item end,
 drop_item=function() se.parent_id=65535 end,take_item=function() se.parent_id=2 end}
db={actor={id=function() return 1 end,position=function() return {} end},storage={{object=npc}}}
local lives={[1]=101,[2]=102,[3]=103}
coop={population_allowed=function() return true end,object_life=function(id) return lives[id] or 0 end}
function alife() return {object=function() return se end} end
function IsStalker() return true end
local runtime_meta={__eq=function() error('game_object has no __eq') end}
local function wrapper(object)
 local copy={};for k,v in pairs(object) do copy[k]=v end
 return setmetatable(copy,runtime_meta)
end
level={object_by_id=function(id) return wrapper(id==2 and npc or item) end}
function printf(format,...) messages[#messages+1]=string.format(format,...) end
function CreateTimeEvent(_,_,delay,callback) timers[#timers+1]={delay,callback} end
dofile('../../Docs/runtime/b12/coop_parent_probe.script')
prepare();auto_drop_take()
assert(#timers==1 and timers[1][1]==3)
assert(timers[1][2]()==true and se.parent_id==65535)
assert(timers[2][1]==15 and timers[2][2]()==true and se.parent_id==2)
assert(timers[3][1]==5 and timers[3][2]()==true)
assert(messages[#messages]:find('HOST PASS'))
timers={};auto_drop_take();stop_auto();timers[1][2]();assert(#timers==1 and se.parent_id==2)
timers={};auto_drop_take();se.parent_id=9;timers[1][2]();assert(#timers==1 and messages[#messages]:find('failed'))
se.parent_id=2;timers={};auto_drop_take();lives[3]=104;timers[1][2]();assert(#timers==1 and se.parent_id==2 and messages[#messages]:find('stopped'))
timers={};auto_drop_take();lives[2]=105;timers[1][2]();assert(#timers==1 and se.parent_id==2 and messages[#messages]:find('stopped'))
timers={};auto_drop_take();db.actor={id=function() return 9 end};timers[1][2]();assert(#timers==1 and messages[#messages]:find('stopped'))
print('PASS parent auto: timing, completion, cancellation, mismatch, changed world')
local root_server, root_runtime, releases
local expected_section, kills="medkit",0
local root_life=0
local server_meta={__eq=function() error('server userdata has no __eq') end}
coop.object_life=function(id) if id==1 then return lives[1] end return root_server and root_life or 0 end
db.actor={id=function() return 1 end,position=function() return {} end,level_vertex_id=function() return 1 end,game_vertex_id=function() return 2 end}
function alife() return {
 create=function(_,section,_,node,graph,parent)
  assert(section==expected_section and node==1 and graph==2 and parent==nil)
  root_life=root_life+1;root_server=setmetatable({id=42,parent_id=65535},server_meta)
  root_runtime={alive=function() return true end,kill=function() kills=kills+1 end};return root_server
 end,
 object=function() if root_server then return setmetatable({id=root_server.id,parent_id=root_server.parent_id},server_meta) end end,
 release=function(_,object,force) assert(object.id==root_server.id and force);releases=releases+1;root_server=nil;root_runtime=nil end
} end
level.object_by_id=function() return root_runtime end
timers={};releases=0;auto_root_lifecycle()
for i,delay in ipairs({3,3,15,5}) do assert(timers[i][1]==delay and timers[i][2]()==true) end
assert(releases==1 and messages[#messages]:find('HOST PASS'))
timers={};auto_root_lifecycle();stop_auto();timers[1][2]();assert(#timers==1 and releases==1)
timers={};auto_root_lifecycle();timers[1][2]();timers[2][2]();root_server.parent_id=9;timers[3][2]();assert(releases==1 and #timers==3)
timers={};auto_root_lifecycle();timers[1][2]();timers[2][2]();root_life=root_life+1;timers[3][2]();assert(releases==1 and #timers==3)
timers={};auto_root_lifecycle();lives[1]=201;timers[1][2]();assert(#timers==1 and releases==1)
print('PASS root auto: spawn/wait/delete/verify, cancellation, ownership change')
print('PASS server wrapper without equality and recycled ID life mismatch')
expected_section="dog_weak";timers={};auto_dog_lifecycle()
for i=1,4 do assert(timers[i][2]()==true) end
assert(kills==0 and releases==2)
timers={};auto_dog_death()
for i=1,4 do assert(timers[i][2]()==true) end
assert(kills==1 and releases==3 and messages[#messages]:find('HOST PASS'))
print('PASS dog lifecycle and death probes')
