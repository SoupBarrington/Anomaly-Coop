local Items, LootTable = {}, {medkit=true}
local UseCorpseLootTable = false
local runtime_parent, tracked, takes, creates, releases = nil, 100, 0, 0, 0
local se = {parent_id=65535, clsid=function() return 0 end}
local item = {section=function() return "medkit" end, parent=function() return runtime_parent end}
local npc = {
    id=function() return 2 end,
    take_item=function(_, obj) assert(obj==item); takes=takes+1 end
}
local st = {}
db = {actor={}, storage={[2]={gather_items=st}}}
level = {object_by_id=function(id) assert(id==3);return item end}
coop = {tracked_medkit_life=function(id) assert(id==3);return tracked end}
function alife_object(id) assert(id==3);return se end
function IsArtefact() return false end
function IsWeapon() return false end
function alife_create_item(section, target) assert(section=="medkit" and target==npc); creates=creates+1 end
function alife_release(object) assert(object==se); releases=releases+1 end

-- GATHER_FUNCTION

local function run(selected, life, parent, object_parent)
    tracked, se.parent_id, runtime_parent = life, parent, object_parent
    st.selected_id, st.coop_medkit_life = 3, selected
    gather_item(npc)
    assert(not st.selected_id and not st.coop_medkit_life)
end
run(100,100,65535,nil)
assert(takes==1 and creates==0 and releases==0)
run(100,100,7,npc)
run(100,100,65535,npc)
run(100,100,7,nil)
run(100,101,65535,nil)
run(100,0,65535,nil)
run(nil,100,65535,nil)
assert(takes==1 and creates==0 and releases==0)
run(0,0,65535,nil)
assert(takes==1 and creates==1 and releases==1)
io.write("PASS NPC gather: tracked pickup, competing owner, stale life, original untracked path\n")
