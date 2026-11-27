local checks=0
function check(ok,msg) checks=checks+1; if not ok then error(msg) end end
function class(name) return function(base) _G[name]={}; setmetatable(_G[name],{__index=base}) end end
object_binder={update=function()end,net_spawn=function()return true end,net_destroy=function()end}
function super()end
function printf()end
function time_global()return 0 end
USE_MARSHAL=true
local callbacks={}
function RegisterScriptCallback(name,fn)callbacks[name]=fn end
local mirror=false
coop={is_mirror_object=function()return mirror end}
local state={}
alife_storage_manager={get_state=function()return state end}
function IsItem(kind,section)return kind=='multiuse' and section=='medkit' end
ini_sys={r_bool_ex=function(_,section,key)return section=='degradable_fixture' and key=='use_condition' end}
local function copy(t)
    if type(t)~='table' then return t end
    local out={};for k,v in pairs(t)do out[k]=copy(v)end;return out
end
local function object(section,uses,condition)
    return {uses=uses,cond=condition,sets=0,
        id=function()return 42 end,section=function()return section end,name=function()return section end,
        get_remaining_uses=function(self)return self.uses end,
        condition=function(self)return self.cond end,
        set_remaining_uses=function(self,v)self.uses=v;self.sets=self.sets+1 end,
        set_condition=function(self,v)self.cond=v;self.sets=self.sets+1 end}
end
local source=arg[1] or 'Game/gamedata/scripts/bind_item.script'
local expect_old=arg[2]=='--expect-stale'
dofile(source)
on_game_start()
local function binder(obj) return setmetatable({object=obj},{__index=item_binder}) end
local function reset(saved) state={};callbacks.load_state(copy(saved or {})) end
local function snapshot(b)
    b:save({}) -- ClientSave precedes save_state
    local data={};callbacks.save_state(data);return copy(data)
end
for _,section in ipairs({'medkit','degradable_fixture'})do
    mirror=false;reset()
    local obj=object(section,2,.9);local b=binder(obj)
    check(b:net_spawn({}),'spawn');b:update(0);b:update(0)
    obj.uses=1;obj.cond=.25
    local saved=snapshot(b)
    local cached=section=='medkit' and saved.item_remaining_uses[42] or saved.item_condition[42]
    local wanted=section=='medkit' and 1 or .25
    local old=section=='medkit' and 2 or .9
    check(cached==(expect_old and old or wanted),'save cache freshness '..section)
    check(obj.sets==0,'save must not mutate gameplay')
    reset(saved)
    local restored=object(section,5,1);local loaded=binder(restored)
    loaded:net_spawn({});loaded:load({});loaded:update(0)
    local actual=section=='medkit' and restored.uses or restored.cond
    check(actual==(expect_old and old or wanted),'roundtrip '..section)
    if section=='medkit' and not expect_old then
        check(saved.item_condition[42]==.25 and restored.cond==.25,'medkit condition alongside uses')
    end
    io.write(section..' saved='..cached..' restored='..actual..'\n')
    reset(saved);mirror=true
    local common=object(section,7,.6);local mb=binder(common);mb:net_spawn({});mb:load({});mb:update(0)
    check(common.uses==7 and common.cond==.6 and common.sets==0,'mirror restore gate')
    local unchanged=snapshot(mb)
    if section=='medkit' and not expect_old then
        check(unchanged.item_condition[42]==.25,'mirror keeps saved medkit condition')
    end
    check((section=='medkit' and unchanged.item_remaining_uses[42] or unchanged.item_condition[42])==cached,'mirror must not overwrite host cache')
end
mirror=false;reset({item_remaining_uses={[42]=2}})
local pending=object('medkit',9,.5);local pb=binder(pending);pb:net_spawn({})
check(snapshot(pb).item_remaining_uses[42]==2,'save before first update must retain pending restore')
pb:update(0);check(pending.uses==2 and pending.cond==.5,'legacy uses-only save preserves native condition')
pending.uses=0;local zero=snapshot(pb)
if not expect_old then check(zero.item_remaining_uses[42]==0,'zero uses retained')end
reset(zero);local z=object('medkit',5,.5);local zb=binder(z);zb:net_spawn({});zb:update(0)
check(z.uses==(expect_old and 2 or 0),'zero roundtrip')
callbacks.server_entity_on_unregister({id=42})
local removed={};callbacks.save_state(removed);check(removed.item_remaining_uses[42]==nil and removed.item_condition[42]==nil,'unregister cleanup')
if not expect_old then
    reset();mirror=false
    local personal=object('medkit',4,.5);local b=binder(personal);b:net_spawn({});b:update(0);b:update(0)
    personal.uses=3;check(snapshot(b).item_remaining_uses[42]==3,'first save refresh')
    personal.uses=2;check(snapshot(b).item_remaining_uses[42]==2,'repeated save refresh')
    local oldcoop=coop;coop=nil;personal.uses=1
    check(snapshot(b).item_remaining_uses[42]==1,'legacy engine no coop API')
    coop=oldcoop;mirror=true;personal.uses=0
    check(snapshot(b).item_remaining_uses[42]==1,'dynamic mirror classification')
    mirror=false;b.coop_mirror=true
    check(snapshot(b).item_remaining_uses[42]==1,'latched mirror classification')
    b.coop_mirror=false;USE_MARSHAL=false
    check(snapshot(b).item_remaining_uses[42]==1,'non-marshal unchanged')
    USE_MARSHAL=true
    check(snapshot(b).item_remaining_uses[42]==0,'marshal resumes')
    reset();local ordinary=object('ordinary_fixture',5,.4);local ob=binder(ordinary)
    ob:net_spawn({});ob:update(0);ob:update(0);local data=snapshot(ob)
    check(data.item_remaining_uses[42]==nil and data.item_condition[42]==nil,'ordinary item excluded')
end
io.write('PASS bind_item roundtrip: '..checks..' checks; expect_stale='..(expect_old and 'true' or 'false')..'\n')


