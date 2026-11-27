#include "coop_world_journal.h"
#include "coop_world_lifecycle.h"
#include "coop_world_protocol.h"
#include "coop_pose_sample.h"
#include "coop_selected_baseline.h"
#include "coop_selected_replay.h"
#include "coop_parent_queue.h"
#include "coop_runtime_ready.h"
#include "coop_capture_fields.h"
#include "coop_classified_ready.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <algorithm>
#include <cmath>
#define XRGAME_EXPORTS
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t;
void coop_world_stalker_switched(u16){}
static bool coop_append_killer(u16,std::vector<u8>&) {return true;}
template<class T, class U> T smart_cast(U* p) { return dynamic_cast<T>(p); }
int xr_strcmp(const char* a,const char* b) { return std::strcmp(a,b); }
struct Name { const char* value="medkit"; const char* operator*() const { return value; }
    bool operator!=(const Name& other) const {return std::strcmp(value,other.value)!=0;} };
struct Flags { bool player=false; bool is(int) const { return player; } };
constexpr int M_SPAWN_OBJECT_ASPLAYER=1;
class CSE_ALifeDynamicObject;
// Separate native serialization observer does not change journal/replay behavior.
namespace coop_pickup {bool finish_return_state(uint16_t){return true;}}
bool coop_world_capture_native_ready(CSE_ALifeDynamicObject*,const coop_world::SelectedState& state,std::vector<uint8_t>& out) {
    coop_world::ClassifiedReady ready;ready.state=state;
    ready.domain=state.parent_life?coop_world::ObjectDomain::Personal:(state.section==1?coop_world::ObjectDomain::CommonCreature:coop_world::ObjectDomain::CommonItem);
    if(!state.parent_life) {
        coop_world::SelectedSpawnBundle bundle;bundle.descriptor={42,ready.domain,state};bundle.native={1,0};
        if(!coop_world::encode_spawn_bundle(bundle,ready.spawn_bundle))return false;
    }
    return coop_world::encode_classified_ready(ready,out);
}
class CSE_Abstract { public:
    int visual_part=0;
    void* visual() { return &visual_part; }
    virtual ~CSE_Abstract() = default;
    u16 ID=42,ID_Parent=65535; unsigned m_tGraphID=1;
    Name s_name; Flags s_flags;
    bool m_bOnline=true;
};
namespace ALife { using OBJECT_IT=std::vector<u16>::iterator; }
class CSE_ALifeInventoryItem;
class CSE_ALifeDynamicObject : public CSE_Abstract { public:
    int o_Position=0, o_Angle=0, m_tNodeID=0, m_fDistance=0;
    std::vector<u16> children;
    void attach(CSE_ALifeInventoryItem*,bool,bool);
    void detach(CSE_ALifeInventoryItem*,ALife::OBJECT_IT*,bool,bool,bool retiring=false);
};
class CSE_ALifeInventoryItem : public CSE_ALifeDynamicObject { public:
    float m_fCondition=1.f;
    CSE_Abstract* base() { return this; }
};
#define R_ASSERT2(x,m) do { if(!(x)) { std::puts(m); std::exit(2); } } while(0)
struct CSE_ALifeMonsterAbstract : CSE_ALifeDynamicObject {u16 m_group_id=65535;};
struct CSE_ALifeCreatureActor : CSE_ALifeDynamicObject {};
struct CSE_ALifeCreatureAbstract : CSE_ALifeDynamicObject { struct {float yaw=0,pitch=0;} o_torso; };
struct Vec { float x=0,y=0,z=0; };
struct Matrix { Vec i{1,0,0},j{0,1,0},k{0,0,1},c{}; };
struct CEatableItem;
struct FixtureCreature {
    float health=.75f;uint32_t level_death=0;uint64_t game_death=0;
    float GetfHealth() const { return health; }
    bool AlreadyDie() const { return level_death!=0; }
    uint32_t GetLevelDeathTime() const { return level_death; }
    uint64_t GetGameDeathTime() const { return game_death; }
};
struct FixtureInventory {
    CEatableItem* edible=nullptr;float condition=.8f;
    CEatableItem* cast_eatable_item() { return edible; }
    float GetCondition() const { return condition; }
};
struct TestLocation {u32 game_vertex_id()const{return 1;}u32 level_vertex_id()const{return 2;}};
class CGameObject { public:
    virtual ~CGameObject()=default;
    TestLocation location;TestLocation& ai_location(){return location;}
    u16 id=42; Name name;
    CGameObject* parent=nullptr;CGameObject* H_Parent(){return parent;}
    bool destroyed=false; Matrix matrix;
    bool getDestroy() const { return destroyed; }
    const Matrix& XFORM() const { return matrix; }
    FixtureCreature* creature=nullptr;FixtureInventory* inventory=nullptr;
    FixtureCreature* cast_entity_alive() { return creature; }
    FixtureInventory* cast_inventory_item() { return inventory; }
    u16 ID() const { return id; } const Name& cNameSect() const { return name; }
};
struct CAI_Stalker : CGameObject, FixtureCreature { const Vec& Position()const{return matrix.c;} };
class CALifeObjectRegistry { public:
    std::map<u16,CSE_ALifeDynamicObject*> objects;
    std::map<u16,uint32_t> lives;
    CSE_ALifeDynamicObject* object(u16 id,bool) const {
        auto i=objects.find(id); return i==objects.end()?nullptr:i->second;
    }
    bool coop_life_id(u16 id,uint32_t& life) const {
        auto i=lives.find(id); if(i==lives.end()) return false; life=i->second;return true;
    }
};
struct LevelObjects {
    CGameObject* current=nullptr; std::vector<CGameObject*> entries;
    CGameObject* net_Find(u16 id) { return current && current->ID()==id ? current : nullptr; }
    u32 o_count() const { return static_cast<u32>(entries.size()); }
    CGameObject* o_get_by_iterator(u32 i) { return entries.at(i); }
};
struct TestServer { CSE_ALifeDynamicObject* ID_to_entity(u16 id); } fixture_server;
struct TestLevel { LevelObjects Objects; TestServer* Server=&fixture_server; } level;
TestLevel& Level() { return level; }
TestLevel* g_pGameLevel=&level;
struct { uint32_t dwFrame=100; } Device;
CSE_ALifeCreatureActor test_actor;
struct ALifeGraph { CSE_ALifeCreatureActor* actor() { return &test_actor; } };
struct TestALife { ALifeGraph graph_value; ALifeGraph& graph() { return graph_value; } };
struct Vertex { unsigned id=1; unsigned level_id() const { return id; } };
struct Graph {
    Vertex vertices[3]={{0},{1},{2}};
    bool valid_vertex_id(unsigned id) const { return id<3; }
    const Vertex* vertex(unsigned id) const { return &vertices[id]; }
};
struct AI { TestALife life;Graph graph; TestALife& alife() { return life; } Graph& game_graph() { return graph; } } ai_value;
AI& ai() { return ai_value; }
const CALifeObjectRegistry* loaded_registry=nullptr;
coop_world::SnapshotBindings loaded_bindings;
std::map<uint32_t,u16> test_loaded_ids;
bool coop_world_resolve(const coop_world::Scope&,u32 life,u16& local) {
    const auto it=test_loaded_ids.find(life);if(it==test_loaded_ids.end())return false;
    local=it->second;return true;
}
const CALifeObjectRegistry* journal_registry=nullptr;
CSE_ALifeDynamicObject* TestServer::ID_to_entity(u16 id) {return journal_registry?journal_registry->object(id,true):nullptr;}
u32 coop_world_object_life(u16 id) {u32 life=0;if(journal_registry)journal_registry->coop_life_id(id,life);return life;}
const CALifeObjectRegistry* capture_registry=nullptr;
std::vector<coop_world::CapturedFields> capture_fields;
std::map<uint16_t,coop_world::ObjectDomain> capture_domains;
coop_world::CaptureBoundary capture_field_boundary;
bool capture_fields_active=false,capture_field_failed=false,capture_failed=false;
bool capture_fields_started=false;
uint64_t capture_field_checks=0,capture_field_reads=0;
unsigned capture_field_objects=0;
uint64_t capture_write_attempts=0;
void Msg(const char*,const char*,uint32_t) {}
void Msg(const char*,float) {}
void Msg(const char*,uint32_t,uint32_t) {}
void Msg(const char*,uint32_t,unsigned,unsigned) {}
void Msg(const char*,const char*,u16,u32,float,float,float,float,float,float,float,float,float) {}
void Msg(const char*,u16,u32,u32,u32,unsigned) {}
void FlushLog() {}
void Msg(const char*,unsigned long long) {}
coop_world::Journal authority_journal;
std::map<uint32_t,CoopRuntimeReady> selected_ready_pending;
std::map<u16,u32> switched_stalkers;
bool publish_stalker_presence(u16,u32,bool&){std::abort();}
void queue_inventory_birth(CSE_ALifeDynamicObject*){}
static std::map<u16,u32> moved_inventory;
CoopLifeRemoval tracked_inventory_edge(CSE_ALifeDynamicObject*){return {};}
bool publish_box_access(){return true;}
bool publish_inventory_contents(bool){return true;}
bool publish_ground_poses(bool){return true;}
bool publish_inventory_moves(){return true;}
bool publish_inventory_births(){return true;}
bool sample_stalker_corpses(){return true;}
std::set<uint32_t> journal_birth_pending;
coop_world::ParentCommitQueue parent_queue;
std::vector<coop_world::SnapshotID> capture_ids,parent_catalog;bool selected_baseline_valid=false;
void Msg(const char*,uint32_t,uint32_t,uint32_t,unsigned){}
uint64_t selected_ready_emitted=0,selected_ready_cancelled=0;
std::set<uint32_t> journal_dead_lives;
uint64_t journal_death_emitted=0;
std::map<uint32_t,coop_world::PoseSample> journal_poses;
uint64_t journal_pose_emitted=0,journal_pose_deferred=0;
uint32_t test_clock=0; uint32_t GetTickCount() { return test_clock; }
bool journal_failed=false,blocked=false;
void mark_journal_failure(const char*,unsigned){journal_failed=true;}
bool coop_world_block_local_state(CGameObject* object) { coop_world_capture_local_write(object);return blocked; }
struct CEatableItem {
    CGameObject runtime; u8 m_iMaxUses=3,m_iRemainingUses=3;
    CGameObject& object() { return runtime; }
    void SetRemainingUses(u8 value);
    u8 GetRemainingUses() const { return m_iRemainingUses; }
    u8 GetMaxUses() const { return m_iMaxUses; }
    bool consume_tail();
    bool IsUsingCondition() const { return false; }
    void SetCondition(int) {}
};
#define IC inline
class CInventoryItem {
public:
    CGameObject runtime;float m_fCondition=1;
    bool constructed=true;
    CGameObject* cast_game_object() { return constructed?&runtime:nullptr; }
    void SetCondition(float);
    void ChangeCondition(float);
};
template<class T> void clamp(T& value,T low,T high) { if(value<low)value=low;else if(value>high)value=high; }
#define MAX_HEALTH 1.0f
#include "b12-health-base-native.h"
class CEntityCondition : public CEntityConditionSimple {
public:
    CGameObject* m_object;
    explicit CEntityCondition(CGameObject* object) : m_object(object) {}
    void SetHealth(float value) override;
};

namespace coop_stalker_view {
u32 watched(u16){return 0;}
bool read_bones(CAI_Stalker&,coop_world::StalkerVitals& e){
    e.skeleton=7;e.bones={{e.position[0],e.position[1],e.position[2],0,0,0,1}};return e.valid();
}
}
static void coop_world_stalker_health(u16,u32,float){}
void coop_world_watch_new_squad(const CALifeObjectRegistry&,CSE_ALifeDynamicObject*){}
std::map<u16,u32> watched_squads;
std::set<u32> departed_squads;
bool squads_dirty=false;
bool publish_squads(bool){return true;}
#include "b12-medkit-native.h"
static unsigned checks=0;
#define CHECK(x) do { ++checks; if(!(x)) { std::printf("FAIL %d: %s\n",__LINE__,#x);std::exit(1); } } while(0)
int main()
{
    {
        CSE_ALifeMonsterAbstract dog;dog.m_group_id=23;
        watched_squads.emplace(u16(23),345u);
        CHECK(waiting_for_squad_location(&dog) && squads_dirty);
        parent_catalog.push_back({23,65535,345,coop_world::ObjectDomain::OtherMap,"simulation_dog",false});
        CHECK(waiting_for_squad_location(&dog));
        parent_catalog.front().domain=coop_world::ObjectDomain::CommonOther;
        CHECK(!waiting_for_squad_location(&dog));
        departed_squads.insert(345);CHECK(waiting_for_squad_location(&dog));
        dog.m_bOnline=false;CHECK(!waiting_for_squad_location(&dog));
        watched_squads.clear();departed_squads.clear();parent_catalog.clear();squads_dirty=false;
    }
    CALifeObjectRegistry registry; CSE_ALifeDynamicObject server;
    CEatableItem item; level.Objects.current=&item.runtime;
    registry.objects[42]=&server; registry.lives[42]=7;
    const coop_world::Scope scope{1,1,1}; CHECK(authority_journal.begin(scope)); journal_registry=&registry;
    uint64_t token=0,base=0; CHECK(authority_journal.pin(scope,token,base)==coop_world::JournalResult::Ok);
    item.SetRemainingUses(2); CHECK(item.m_iRemainingUses==2 && authority_journal.sequence()==1);
    coop_world::JournalRecord record;
    CHECK(authority_journal.read(scope,token,1,record)==coop_world::JournalResult::Ok);
    CHECK(record.life==7 && record.payload==std::vector<uint8_t>({1,1,2}));
    // Feed the extracted production uses writer's actual record to the planner.
    coop_world::SelectedBaseline replay_base;replay_base.checkpoint={scope,1,0};
    coop_world::SelectedState replay_item;replay_item.life=7;replay_item.section=2;replay_item.uses=3;replay_item.max_uses=3;replay_item.condition=1;
    replay_item.pose[0]=replay_item.pose[4]=replay_item.pose[8]=1;replay_base.rows={replay_item};
    coop_world_wire::JournalRange replay_range{replay_base.checkpoint,1,{record}};
    coop_world::SelectedReplayPlan replay_plan;coop_world::SelectedReplayFailure replay_failure;
    CHECK(coop_world::plan_selected_replay(replay_base,replay_range,replay_plan,replay_failure));
    CHECK(replay_plan.rows[0].uses==2 && replay_plan.head==1 && authority_journal.sequence()==1);

    item.SetRemainingUses(2);item.SetRemainingUses(4);CHECK(authority_journal.sequence()==1 && item.m_iRemainingUses==2);
    blocked=true;item.SetRemainingUses(1);CHECK(authority_journal.sequence()==1 && item.m_iRemainingUses==2);blocked=false;
    CHECK(item.consume_tail());CHECK(item.m_iRemainingUses==1 && authority_journal.sequence()==2);
    item.SetRemainingUses(2);item.SetRemainingUses(1);CHECK(authority_journal.sequence()==4); // A-B-A is not lost.
    item.runtime.name.value="medkit_army";item.SetRemainingUses(2);CHECK(authority_journal.sequence()==4);
    item.runtime.name.value="medkit";level.Objects.current=nullptr;item.SetRemainingUses(1);CHECK(authority_journal.sequence()==4);
    level.Objects.current=&item.runtime;
    test_actor.ID=1;registry.objects[1]=&test_actor;server.ID_Parent=1;
    item.SetRemainingUses(2);CHECK(authority_journal.sequence()==4 && !journal_failed);
    server.ID_Parent=65535;server.m_tGraphID=2;item.SetRemainingUses(1);CHECK(authority_journal.sequence()==4);
    server.m_tGraphID=1;registry.lives[42]=8;item.SetRemainingUses(2);
    CHECK(authority_journal.read(scope,token,5,record)==coop_world::JournalResult::Ok && record.life==8);
    server.ID_Parent=99;item.SetRemainingUses(1);CHECK(journal_failed && authority_journal.sequence()==5);
    journal_failed=false;server.ID_Parent=42;item.SetRemainingUses(2);CHECK(journal_failed);
    journal_failed=false;server.ID_Parent=65535;registry.lives.clear();item.SetRemainingUses(1);CHECK(journal_failed);
    journal_registry=nullptr;journal_failed=false;item.SetRemainingUses(2);CHECK(!journal_failed && authority_journal.sequence()==5);
    // Standalone behavior retained, including zero and out-of-range loaded uses.
    item.m_iRemainingUses=0;CHECK(item.consume_tail() && item.m_iRemainingUses==0);
    item.m_iRemainingUses=5;CHECK(item.consume_tail() && item.m_iRemainingUses==4);
    // Real lifecycle observers: copied removal key survives erase and ID reuse.
    journal_registry=&registry;registry.lives[42]=9;
    server.s_name.value="dog_weak";
    coop_world_registered_life(registry,&server);
    CHECK(authority_journal.read(scope,token,6,record)==coop_world::JournalResult::Ok &&
        record.kind==coop_world::JournalKind::RegistryAdd && record.life==9 && record.payload[1]==1);
    auto removal=coop_world_prepare_life_removal(registry,&server);
    registry.objects.erase(42);registry.lives.erase(42);
    coop_world_removed_life(registry,removal);
    CHECK(authority_journal.read(scope,token,7,record)==coop_world::JournalResult::Ok &&
        record.kind==coop_world::JournalKind::RegistryRemove && record.life==9);
    registry.objects[42]=&server;registry.lives[42]=10;server.s_name.value="medkit";
    coop_world_registered_life(registry,&server);
    CHECK(authority_journal.read(scope,token,8,record)==coop_world::JournalResult::Ok &&
        record.life==10 && record.payload[1]==2);
    server.s_name.value="device_pda";coop_world_registered_life(registry,&server);
    CHECK(authority_journal.sequence()==8);
    CALifeObjectRegistry unrelated;coop_world_registered_life(unrelated,&server);
    coop_world_removed_life(unrelated,removal);CHECK(authority_journal.sequence()==8);
    coop_world_removed_life(registry,{});CHECK(authority_journal.sequence()==8);
    server.s_name.value="dog_weak";CSE_ALifeDynamicObject stale;
    stale.s_name.value="dog_weak";coop_world_registered_life(registry,&stale);CHECK(journal_failed);
    journal_failed=false;registry.lives.clear();coop_world_registered_life(registry,&server);CHECK(journal_failed);
    journal_failed=false;registry.lives[1]=100;registry.lives[42]=20;
    CSE_ALifeInventoryItem inventory;registry.objects[42]=&inventory;
    auto seq=authority_journal.sequence();
    test_actor.attach(&inventory,false,false);CHECK(authority_journal.sequence()==seq);
    test_actor.attach(&inventory,true,true);
    CHECK(inventory.ID_Parent==1 && test_actor.children.size()==1 && authority_journal.sequence()==seq+1);
    CHECK(authority_journal.read(scope,token,seq+1,record)==coop_world::JournalResult::Ok &&
        record.kind==coop_world::JournalKind::RegistryParent && record.life==20 && record.parent_life==100);
    test_actor.detach(&inventory,nullptr,false,false);CHECK(authority_journal.sequence()==seq+1);
    auto iterator=test_actor.children.begin();test_actor.detach(&inventory,&iterator,true,true);
    CHECK(inventory.ID_Parent==65535 && test_actor.children.empty() && authority_journal.sequence()==seq+2);
    test_actor.attach(&inventory,true,false);test_actor.detach(&inventory,nullptr,true,false);
    CHECK(authority_journal.sequence()==seq+4);
    test_actor.attach(&inventory,true,true);test_actor.detach(&inventory,nullptr,true,true);
    CHECK(authority_journal.sequence()==seq+6 && test_actor.children.empty());
    auto change=coop_world_prepare_parent_change(&inventory);coop_world_committed_parent_change(change);
    CHECK(authority_journal.sequence()==seq+6); // unchanged parent is not an event
    inventory.ID_Parent=1;auto old_scope=change;++old_scope.epoch;
    coop_world_committed_parent_change(old_scope);CHECK(authority_journal.sequence()==seq+6 && !journal_failed);
    registry.lives[42]=21;coop_world_committed_parent_change(change);CHECK(journal_failed);
    journal_failed=false;inventory.ID_Parent=99;CHECK(!coop_world_prepare_parent_change(&inventory).life && journal_failed);
    journal_failed=false;inventory.ID_Parent=65535;change=coop_world_prepare_parent_change(&inventory);
    registry.objects.erase(42);coop_world_committed_parent_change(change);CHECK(journal_failed);
    journal_failed=false;registry.objects[42]=&server;registry.lives[42]=22;
    server.s_name.value="dog_weak";item.runtime.name.value="dog_weak";level.Objects.current=&item.runtime;
    seq=authority_journal.sequence();
    CEntityCondition condition(&item.runtime);CHECK(condition.GetHealth()==1.f && authority_journal.sequence()==seq);
    CEntityConditionSimple* base_condition=&condition; // actual CEntity dispatch through the base pointer
    base_condition->SetHealth(.5f);
    CHECK(condition.GetHealth()==.5f && authority_journal.sequence()==seq+1);
    CHECK(authority_journal.latest(record) && record.life==22 && record.payload.size()==6 && record.payload[1]==2);
    uint32_t bits=coop_world_wire::read32(record.payload.data()+2);float decoded=0;std::memcpy(&decoded,&bits,4);
    CHECK(decoded==.5f);
    condition.SetHealth(.5f);CHECK(authority_journal.sequence()==seq+1);
    condition.SetHealth(-1.f);CHECK(condition.GetHealth()==-1.f && authority_journal.sequence()==seq+1);
    condition.SetHealth(.5f);CHECK(authority_journal.sequence()==seq+2);
    item.runtime.name.value="dog_normal";condition.SetHealth(.7f);CHECK(authority_journal.sequence()==seq+2);
    item.runtime.name.value="dog_weak";level.Objects.current=nullptr;condition.SetHealth(.6f);CHECK(authority_journal.sequence()==seq+2);
    item.runtime.name.value=nullptr;condition.SetHealth(.55f);CHECK(authority_journal.sequence()==seq+2);
    level.Objects.current=&item.runtime;condition.SetHealth(.45f);CHECK(authority_journal.sequence()==seq+2);
    item.runtime.name.value="dog_weak";
    level.Objects.current=&item.runtime;registry.lives.clear();condition.SetHealth(.4f);CHECK(journal_failed);
    journal_failed=false;registry.lives[42]=22;condition.SetHealth(std::numeric_limits<float>::quiet_NaN());
    CHECK(journal_failed && std::isnan(condition.GetHealth()) && authority_journal.sequence()==seq+2);
    authority_journal.end();journal_registry=nullptr;journal_failed=false;
    condition.SetHealth(1.f);CHECK(condition.GetHealth()==1.f && !journal_failed && !authority_journal.latest(record));
    CHECK(authority_journal.begin(scope));journal_registry=&registry;journal_poses.clear();
    registry.lives[42]=23;server.ID_Parent=65535;server.s_name.value="dog_weak";
    level.Objects.entries={&item.runtime};coop_world_sample_poses(true);
    CHECK(authority_journal.sequence()==1 && journal_poses.size()==1 && !journal_failed);
    CHECK(authority_journal.latest(record) && record.life==23 && record.payload.size()==51 && record.payload[1]==3 && record.payload[2]==1);
    coop_world_sample_poses(true);CHECK(authority_journal.sequence()==1);
    item.runtime.matrix.c={1.25f,2.5f,-7.f};coop_world_sample_poses(true);
    CHECK(authority_journal.sequence()==2 && authority_journal.latest(record));
    bits=coop_world_wire::read32(record.payload.data()+3+9*4);std::memcpy(&decoded,&bits,4);CHECK(decoded==1.25f);
    item.runtime.matrix.i={0,1,0};item.runtime.matrix.j={-1,0,0};coop_world_sample_poses(true);CHECK(authority_journal.sequence()==3);
    registry.lives[42]=24;coop_world_sample_poses(true);
    CHECK(authority_journal.sequence()==4 && journal_poses.size()==1 && journal_poses.count(24)==1);
    server.ID_Parent=1;coop_world_sample_poses(true);CHECK(authority_journal.sequence()==4 && journal_poses.empty());
    server.ID_Parent=65535;coop_world_sample_poses(true);CHECK(authority_journal.sequence()==5);
    item.runtime.destroyed=true;coop_world_sample_poses(true);CHECK(authority_journal.sequence()==5 && journal_poses.empty());
    item.runtime.destroyed=false;item.runtime.name.value="medkit";server.s_name.value="medkit";
    coop_world_sample_poses(true);CHECK(authority_journal.sequence()==6 && authority_journal.latest(record) && record.payload[2]==2);
    item.runtime.name.value="medkit_army";coop_world_sample_poses(true);CHECK(journal_poses.empty() && authority_journal.sequence()==6);
    item.runtime.name.value="medkit";registry.lives.clear();coop_world_sample_poses(true);CHECK(journal_failed);
    journal_failed=false;registry.lives[42]=24;item.runtime.matrix.c.x=std::numeric_limits<float>::infinity();
    coop_world_sample_poses(true);CHECK(journal_failed && authority_journal.sequence()==6);
    journal_failed=false;journal_registry=nullptr;coop_world_sample_poses(true);CHECK(!journal_failed && authority_journal.sequence()==6);
    authority_journal.end();CHECK(authority_journal.begin(scope));journal_poses.clear();
    journal_registry=&registry;item.runtime.matrix=Matrix{};test_clock=0;
    coop_world_sample_poses(false);CHECK(authority_journal.sequence()==1);
    item.runtime.matrix.c.x=1;test_clock=1;coop_world_sample_poses(false);
    CHECK(authority_journal.sequence()==1 && journal_poses.at(24).pose[9]==0);
    test_clock=69;coop_world_sample_poses(false);CHECK(authority_journal.sequence()==1);
    test_clock=70;coop_world_sample_poses(false);CHECK(authority_journal.sequence()==2 && journal_poses.at(24).pose[9]==1);
    test_clock=71;item.runtime.matrix.c.x=2;coop_world_sample_poses(true);
    CHECK(authority_journal.sequence()==3 && journal_poses.at(24).pose[9]==2);
    item.runtime.matrix.c.x=3;coop_world_sample_poses(false);CHECK(authority_journal.sequence()==3);
    test_clock=141;coop_world_sample_poses(false);CHECK(authority_journal.sequence()==4);
    registry.lives[42]=25;test_clock=142;coop_world_sample_poses(false);CHECK(authority_journal.sequence()==5);
    registry.lives[1]=100;change=coop_world_prepare_parent_change(&server);server.ID_Parent=1;
    coop_world_committed_parent_change(change);CHECK(journal_poses.empty());
    change=coop_world_prepare_parent_change(&server);server.ID_Parent=65535;
    coop_world_committed_parent_change(change);seq=authority_journal.sequence();
    coop_world_sample_poses(false);CHECK(authority_journal.sequence()==seq+1);
    coop_world::PoseSample wrap{{},0xfffffff0u};auto moved=wrap.pose;moved[9]=1;
    CHECK(!wrap.due(moved,0x35u,false));CHECK(wrap.due(moved,0x36u,false));
    FixtureInventory inv;inv.edible=&item;item.runtime.inventory=&inv;item.m_iRemainingUses=2;
    coop_world::SnapshotID row{42,65535,25,coop_world::ObjectDomain::CommonItem,"medkit",true};
    coop_world::SelectedState initial;initial.life=25;initial.section=2;
    CHECK(coop_world_read_selected_state(row,initial) && initial.condition==.8f && initial.uses==2 && initial.max_uses==3);
    CHECK(initial.pose[9]==item.runtime.matrix.c.x);
    server.ID_Parent=1;row.parent=1;initial={};initial.life=25;initial.section=2;initial.parent_life=100;
    CHECK(coop_world_read_selected_state(row,initial) && initial.pose[9]==0);
    registry.lives[1]=101;CHECK(!coop_world_read_selected_state(row,initial));registry.lives[1]=100;
    server.ID_Parent=65535;row.parent=65535;initial={};initial.life=25;initial.section=2;
    server.m_bOnline=false;CHECK(!coop_world_read_selected_state(row,initial));server.m_bOnline=true;
    row.life=26;CHECK(!coop_world_read_selected_state(row,initial));row.life=25;
    item.runtime.destroyed=true;CHECK(!coop_world_read_selected_state(row,initial));item.runtime.destroyed=false;
    FixtureCreature creature;item.runtime.creature=&creature;item.runtime.name.value="dog_weak";server.s_name.value="dog_weak";
    row.section="dog_weak";initial={};initial.life=25;initial.section=1;
    CHECK(coop_world_read_selected_state(row,initial) && initial.health==.75f);
    item.runtime.creature=nullptr;CHECK(!coop_world_read_selected_state(row,initial));
    item.runtime.creature=&creature;
    auto ready=coop_world_prepare_runtime_ready(&item.runtime);
    CHECK(ready.life==25 && ready.body==&item.runtime);
    seq=authority_journal.sequence();
    creature.health=.33f;item.runtime.matrix.c.x=17; // callback changes after ticket
    journal_birth_pending.insert(25);
    coop_world_committed_dog_health(&item.runtime,.75f,.33f);
    CHECK(authority_journal.sequence()==seq);
    coop_world_queue_runtime_ready(ready);coop_world_queue_runtime_ready(ready);
    CHECK(selected_ready_pending.size()==1 && authority_journal.sequence()==seq);
    coop_world_capture_ready();
    CHECK(!journal_failed && selected_ready_pending.empty() && selected_ready_emitted==1);
    CHECK(journal_birth_pending.empty());
    CHECK(authority_journal.sequence()==seq+1 && authority_journal.latest(record));
    coop_world::ClassifiedReady completed_ready;
    CHECK(coop_world::decode_classified_ready(record,completed_ready)&&record.life==25);
    CHECK(completed_ready.state.health==.33f&&completed_ready.state.pose[9]==17);
    coop_world_capture_ready();CHECK(authority_journal.sequence()==seq+1);
    coop_world_queue_runtime_ready(ready);item.runtime.destroyed=true;coop_world_capture_ready();
    CHECK(selected_ready_cancelled==1 && authority_journal.sequence()==seq+1);item.runtime.destroyed=false;
    coop_world_queue_runtime_ready(ready);CGameObject replacement;level.Objects.current=&replacement;
    coop_world_capture_ready();CHECK(selected_ready_cancelled==2 && authority_journal.sequence()==seq+1);
    level.Objects.current=&item.runtime;
    coop_world_queue_runtime_ready(ready);registry.lives[42]=26;coop_world_capture_ready();
    CHECK(selected_ready_cancelled==3 && authority_journal.sequence()==seq+1);registry.lives[42]=25;
    auto stale_ready=ready;++stale_ready.epoch;coop_world_queue_runtime_ready(stale_ready);
    CHECK(selected_ready_pending.empty());
    coop_world_queue_runtime_ready(ready);registry.objects.erase(42);coop_world_capture_ready();
    CHECK(selected_ready_cancelled==4);registry.objects[42]=&server;
    coop_world_queue_runtime_ready(ready);server.m_bOnline=false;coop_world_capture_ready();
    CHECK(selected_ready_cancelled==5);server.m_bOnline=true;
    item.runtime.name.value="medkit";server.s_name.value="medkit";server.ID_Parent=1;
    ready=coop_world_prepare_runtime_ready(&item.runtime);coop_world_queue_runtime_ready(ready);
    item.m_iRemainingUses=1;inv.condition=.25f;coop_world_capture_ready();
    CHECK(selected_ready_emitted==2 && authority_journal.latest(record) && !journal_failed);
    CHECK(coop_world::decode_classified_ready(record,completed_ready)&&completed_ready.state.parent_life==100&&completed_ready.state.uses==1&&completed_ready.state.max_uses==3);
    CHECK(completed_ready.state.condition==.25f&&completed_ready.state.pose[9]==0);
    coop_world_queue_runtime_ready(ready);removal=coop_world_prepare_life_removal(registry,&server);
    registry.objects.erase(42);registry.lives.erase(42);coop_world_removed_life(registry,removal);
    CHECK(selected_ready_pending.empty() && selected_ready_cancelled==6);
    registry.objects[42]=&server;registry.lives[42]=25;
    coop_world_queue_runtime_ready(ready);registry.lives.erase(1);coop_world_capture_ready();
    CHECK(journal_failed);journal_failed=false;registry.lives[1]=100;
    journal_registry=nullptr;
    CHECK(!coop_world_prepare_runtime_ready(&item.runtime).life);
    coop_world_queue_runtime_ready(ready);coop_world_capture_ready();CHECK(selected_ready_pending.empty());
    CInventoryItem condition_item;level.Objects.current=&condition_item.runtime;
    journal_registry=&registry;server.ID_Parent=65535;server.m_tGraphID=1;
    seq=authority_journal.sequence();condition_item.SetCondition(.5f);
    CHECK(condition_item.m_fCondition==.5f && authority_journal.sequence()==seq+1 && authority_journal.latest(record));
    CHECK(record.life==25 && record.payload.size()==6 && record.payload[1]==4 && coop_world::selected_get_float(record.payload.data()+2)==.5f);
    condition_item.SetCondition(.5f);CHECK(authority_journal.sequence()==seq+1);
    condition_item.ChangeCondition(-.25f);CHECK(condition_item.m_fCondition==.25f && authority_journal.sequence()==seq+2);
    condition_item.SetCondition(.5f);CHECK(authority_journal.sequence()==seq+3); // A-B-A
    condition_item.ChangeCondition(2);CHECK(condition_item.m_fCondition==1 && authority_journal.sequence()==seq+4);
    condition_item.ChangeCondition(2);CHECK(authority_journal.sequence()==seq+4);
    condition_item.ChangeCondition(-2);CHECK(condition_item.m_fCondition==0 && authority_journal.sequence()==seq+5);
    condition_item.SetCondition(1.5f);CHECK(condition_item.m_fCondition==1.5f && authority_journal.sequence()==seq+6); // setter historically unclamped
    seq=authority_journal.sequence();server.ID_Parent=1;condition_item.SetCondition(.5f);CHECK(authority_journal.sequence()==seq && !journal_failed);
    server.ID_Parent=65535;server.m_tGraphID=2;condition_item.SetCondition(.4f);CHECK(authority_journal.sequence()==seq);
    server.m_tGraphID=1;condition_item.runtime.name.value="medkit_army";condition_item.SetCondition(.3f);CHECK(authority_journal.sequence()==seq);
    condition_item.runtime.name.value="medkit";condition_item.runtime.destroyed=true;condition_item.SetCondition(.2f);CHECK(authority_journal.sequence()==seq);
    condition_item.runtime.destroyed=false;level.Objects.current=&item.runtime;condition_item.SetCondition(.1f);CHECK(authority_journal.sequence()==seq);
    level.Objects.current=&condition_item.runtime;server.ID_Parent=99;condition_item.SetCondition(.2f);CHECK(journal_failed);
    journal_failed=false;server.ID_Parent=42;condition_item.SetCondition(.3f);CHECK(journal_failed);
    journal_failed=false;server.ID_Parent=65535;registry.lives.erase(42);condition_item.SetCondition(.4f);CHECK(journal_failed);
    journal_failed=false;registry.lives[42]=26;condition_item.SetCondition(.5f);
    CHECK(authority_journal.latest(record) && record.life==26 && !journal_failed);
    condition_item.SetCondition(std::numeric_limits<float>::quiet_NaN());CHECK(journal_failed && std::isnan(condition_item.m_fCondition));
    journal_failed=false;journal_registry=nullptr;seq=authority_journal.sequence();condition_item.SetCondition(.8f);
    CHECK(condition_item.m_fCondition==.8f && authority_journal.sequence()==seq && !journal_failed);
    journal_registry=&registry;condition_item.constructed=false;condition_item.SetCondition(.7f);
    CHECK(condition_item.m_fCondition==.7f && authority_journal.sequence()==seq);
    level.Objects.current=&item.runtime;item.runtime.name.value="dog_weak";server.s_name.value="dog_weak";
    item.runtime.creature=&creature;server.ID_Parent=65535;server.m_bOnline=true;
    auto death=coop_world_prepare_runtime_ready(&item.runtime);seq=authority_journal.sequence();
    CHECK(death.life==26);
    creature.health=-1;coop_world_committed_dog_death(death);CHECK(authority_journal.sequence()==seq); // health alone
    creature.level_death=1234;creature.game_death=0x123456789abcdef0ull;
    coop_world_committed_dog_death(death);
    CHECK(authority_journal.sequence()==seq+1 && journal_death_emitted==1 && authority_journal.latest(record));
    CHECK(record.life==26 && record.payload.size()==18 && record.payload[1]==5);
    CHECK(coop_world::selected_get_float(record.payload.data()+2)==-1 && coop_world_wire::read32(record.payload.data()+6)==1234);
    CHECK(coop_world_wire::get(record.payload.data()+10,8)==creature.game_death);
    coop_world_committed_dog_death(death);CHECK(authority_journal.sequence()==seq+1); // repeated Die
    registry.lives[42]=27;coop_world_committed_dog_death(death);CHECK(authority_journal.sequence()==seq+1);
    death=coop_world_prepare_runtime_ready(&item.runtime);auto old_death=death;++old_death.epoch;
    coop_world_committed_dog_death(old_death);CHECK(authority_journal.sequence()==seq+1);
    level.Objects.current=&replacement;coop_world_committed_dog_death(death);CHECK(authority_journal.sequence()==seq+1);
    level.Objects.current=&item.runtime;item.runtime.destroyed=true;coop_world_committed_dog_death(death);CHECK(authority_journal.sequence()==seq+1);
    item.runtime.destroyed=false;server.m_bOnline=false;coop_world_committed_dog_death(death);CHECK(authority_journal.sequence()==seq+1);
    server.m_bOnline=true;registry.objects.erase(42);coop_world_committed_dog_death(death);CHECK(authority_journal.sequence()==seq+1);
    registry.objects[42]=&server;creature.health=.5f;coop_world_committed_dog_death(death);CHECK(authority_journal.sequence()==seq+1);
    creature.health=-1;item.runtime.name.value="dog_normal";coop_world_committed_dog_death(death);CHECK(authority_journal.sequence()==seq+1);
    item.runtime.name.value="dog_weak";item.runtime.creature=nullptr;coop_world_committed_dog_death(death);CHECK(journal_failed);
    journal_failed=false;item.runtime.creature=&creature;creature.health=std::numeric_limits<float>::quiet_NaN();
    coop_world_committed_dog_death(death);CHECK(journal_failed);journal_failed=false;creature.health=-2;
    coop_world_committed_dog_death(death);CHECK(journal_death_emitted==2 && authority_journal.latest(record) && record.life==27);
    coop_world::SnapshotID dead_row{42,65535,27,coop_world::ObjectDomain::CommonCreature,"dog_weak",true};
    coop_world::SelectedState dead_state;dead_state.life=27;dead_state.section=1;
    CHECK(coop_world_read_selected_state(dead_row,dead_state) && dead_state.dead==1 && dead_state.level_death==1234 && dead_state.game_death==creature.game_death);
    std::vector<uint8_t> dead_bytes(coop_world::selected_row_bytes);
    CHECK(coop_world::write_selected_state(dead_state,dead_bytes.data()) && dead_bytes[76]==1 && coop_world_wire::get(dead_bytes.data()+81,8)==creature.game_death);
    removal=coop_world_prepare_life_removal(registry,&server);registry.objects.erase(42);registry.lives.erase(42);
    coop_world_removed_life(registry,removal);CHECK(journal_dead_lives.count(27)==0);
    CHECK(!coop_world_read_selected_state(dead_row,dead_state));
    CHECK(authority_journal.latest(record) && record.kind==coop_world::JournalKind::RegistryRemove && record.life==27);
    seq=authority_journal.sequence();coop_world_committed_dog_death(death);
    CHECK(authority_journal.sequence()==seq); // retired life cannot publish a late death
    journal_registry=nullptr;seq=authority_journal.sequence();coop_world_committed_dog_death(death);
    CHECK(authority_journal.sequence()==seq && !journal_failed);
    journal_registry=capture_registry=&registry;registry.objects[42]=&server;registry.lives[42]=28;
    level.Objects.entries={&item.runtime};level.Objects.current=&item.runtime;
    creature.health=.5f;creature.level_death=0;creature.game_death=0;
    capture_domains[42]=coop_world::ObjectDomain::CommonCreature;
    auto start_probe=[&]() {
        capture_failed=false;
        capture_field_boundary={authority_journal.scope(),authority_journal.sequence(),&registry,&level,Device.dwFrame};
        CHECK(coop_world_begin_capture_fields());
    };
    CAI_Stalker human;human.id=42;human.name.value="stalker";human.health=.67f;
    const char* saved_section=server.s_name.value;server.s_name.value=human.name.value;
    level.Objects.entries={&human};level.Objects.current=&human;
    start_probe();CHECK(capture_fields.size()==1 && !capture_fields[0].stalker_vitals.empty());
    coop_world::StalkerVitals captured_human;
    CHECK(coop_world::decode_stalker_vitals(28,capture_fields[0].stalker_vitals,captured_human) && captured_human.health==human.health);
    coop_world_check_capture_fields("human_stable");CHECK(!capture_failed);
    human.health-=.1f;coop_world_check_capture_fields("human_changed");CHECK(capture_failed);
    start_probe();coop_world_capture_local_write(&human);CHECK(capture_failed && capture_write_attempts==1);
    human.health=-1;human.level_death=100;human.game_death=200;
    start_probe();human.matrix.c.z+=1;coop_world_check_capture_fields("human_corpse");CHECK(capture_failed);
    server.s_name.value=saved_section;level.Objects.entries={&item.runtime};level.Objects.current=&item.runtime;
    start_probe();coop_world_check_capture_fields("unchanged");
    CHECK(capture_field_objects==1 && capture_field_checks==1 && capture_field_reads==1 && !capture_failed);
    item.runtime.matrix.c.x+=1;coop_world_check_capture_fields("unhooked_pose");
    CHECK(capture_failed && capture_field_failed);
    item.runtime.matrix.c.x-=1;coop_world_check_capture_fields("restored");CHECK(capture_failed); // sticky failure
    start_probe();creature.health=.25f;coop_world_check_capture_fields("unhooked_health");CHECK(capture_failed);
    start_probe();creature.health=-1;creature.level_death=500;creature.game_death=600;
    coop_world_check_capture_fields("unhooked_death");CHECK(capture_failed);
    start_probe();server.m_tNodeID+=1;coop_world_check_capture_fields("vertex");CHECK(capture_failed);
    start_probe();registry.lives[42]=29;coop_world_check_capture_fields("reuse");CHECK(capture_failed);
    start_probe();level.Objects.current=&replacement;coop_world_check_capture_fields("runtime");CHECK(capture_failed);level.Objects.current=&item.runtime;
    start_probe();g_pGameLevel=nullptr;coop_world_check_capture_fields("unloaded");CHECK(capture_failed);g_pGameLevel=&level;
    start_probe();++Device.dwFrame;coop_world_check_capture_fields("frame");CHECK(capture_failed);
    start_probe();selected_ready_pending[29]={};coop_world_check_capture_fields("pending");CHECK(capture_failed);selected_ready_pending.clear();
    start_probe();authority_journal.append(scope,coop_world::JournalKind::State,29,0,{1,2});coop_world_check_capture_fields("journal");CHECK(capture_failed);
    item.runtime.name.value="medkit";server.s_name.value="medkit";server.ID_Parent=1;registry.lives[1]=100;
    start_probe();inv.condition=.33f;coop_world_check_capture_fields("personal_condition");CHECK(capture_failed); // also private fields
    start_probe();++item.m_iRemainingUses;coop_world_check_capture_fields("uses");CHECK(capture_failed);
    start_probe();server.ID_Parent=65535;coop_world_check_capture_fields("parent");CHECK(capture_failed);
    start_probe();registry.lives.erase(42);coop_world_check_capture_fields("removed");CHECK(capture_failed);registry.lives[42]=29;
    start_probe();const auto original=inv.condition;inv.condition=.6f;inv.condition=original;
    coop_world_check_capture_fields("within_callback_ABA");CHECK(!capture_failed); // documented limit, not atomic proof
    capture_registry=nullptr;const auto reads=capture_field_reads;inv.condition=.8f;coop_world_check_capture_fields("outside");
    CHECK(!capture_failed && capture_field_reads==reads);
    capture_registry=&registry;item.runtime.name.value="device_pda";start_probe();
    CHECK(capture_field_objects==0);coop_world_check_capture_fields("empty");CHECK(!capture_failed);
    item.runtime.name.value="medkit";capture_failed=false;registry.lives.erase(42);
    CHECK(!coop_world_begin_capture_fields() && capture_failed && capture_field_failed);
    registry.lives[42]=29;capture_fields_started=false;capture_failed=false;
    capture_field_boundary={authority_journal.scope(),authority_journal.sequence(),&registry,&level,Device.dwFrame};
    server.m_tNodeID=123; // server value refreshed by ClientSend
    coop_world_capture_fields_after_export();CHECK(capture_fields_started && capture_fields_active && !capture_failed);
    coop_world_check_capture_fields("first_save");CHECK(!capture_failed);
    coop_world_capture_fields_after_export();CHECK(capture_failed && capture_field_failed); // nested save cannot refresh reference
    capture_registry=nullptr;capture_failed=false;const auto previous_reads=capture_field_reads;
    coop_world_capture_fields_after_export();CHECK(!capture_failed && capture_field_reads==previous_reads);
    capture_registry=&registry;server.ID_Parent=1;item.m_iRemainingUses=2;
    start_probe();seq=authority_journal.sequence();item.SetRemainingUses(1);item.SetRemainingUses(2);
    CHECK(item.m_iRemainingUses==2 && capture_failed && capture_field_failed && capture_write_attempts>=2);
    CHECK(authority_journal.sequence()==seq); // private inventory: no common uses journal, but cut rejects ABA
    coop_world_check_capture_fields("restored_private_uses");CHECK(capture_failed);
    start_probe();const auto old_condition=inv.condition;seq=authority_journal.sequence();
    inv.condition=.6f;coop_world_committed_medkit_condition(&item.runtime,old_condition,.6f);
    inv.condition=old_condition;coop_world_committed_medkit_condition(&item.runtime,.6f,old_condition);
    CHECK(capture_failed && capture_write_attempts==2 && authority_journal.sequence()==seq);
    start_probe();const auto node=server.m_tNodeID;coop_world_capture_state_write(&server);server.m_tNodeID=9;
    coop_world_capture_state_write(&server);server.m_tNodeID=node;
    CHECK(capture_failed && capture_write_attempts==2); // server setter ABA
    start_probe();coop_world_capture_local_write(&item.runtime);CHECK(capture_failed && capture_write_attempts==1); // conservative even same-value setter
    start_probe();CSE_ALifeDynamicObject stale_server;stale_server.ID=42;
    coop_world_capture_state_write(&stale_server);coop_world_capture_local_write(&replacement);
    CHECK(!capture_failed && capture_write_attempts==0);
    coop_world_capture_state_write(&test_actor);CHECK(!capture_failed); // not a selected target
    registry.lives[42]=30;coop_world_capture_state_write(&server);CHECK(capture_failed); // id reuse cannot preserve capture
    start_probe();capture_fields_active=false;coop_world_capture_state_write(&server);coop_world_capture_local_write(&item.runtime);
    CHECK(!capture_failed && capture_write_attempts==0);
    capture_fields_active=true;capture_registry=nullptr;coop_world_capture_state_write(&server);CHECK(!capture_failed);
    capture_registry=&registry;start_probe();capture_write_attempts=(std::numeric_limits<uint64_t>::max)();
    coop_world_capture_local_write(&item.runtime);CHECK(capture_failed && capture_write_attempts==(std::numeric_limits<uint64_t>::max)());
    CSE_ALifeInventoryItem server_item;server_item.ID_Parent=1;
    registry.objects[42]=&server_item;
    start_probe();seq=authority_journal.sequence();
    CHECK(get_condition_script(&server_item)==1.f && !capture_failed);
    set_condition_script(&server_item,.25f);set_condition_script(&server_item,1.f);
    CHECK(server_item.m_fCondition==1.f && capture_failed && capture_write_attempts==2);
    CHECK(authority_journal.sequence()==seq); // server property does not manufacture a common state event
    coop_world_check_capture_fields("server_condition_ABA");CHECK(capture_failed);
    start_probe();set_condition_script(&server_item,-.1f);set_condition_script(&server_item,1.1f);
    CHECK(server_item.m_fCondition==1.f && !capture_failed && capture_write_attempts==0);
    set_condition_script(&server_item,1.f);CHECK(capture_failed && capture_write_attempts==1);
    start_probe();capture_registry=nullptr;set_condition_script(&server_item,.4f);
    CHECK(server_item.m_fCondition==.4f && !capture_failed && capture_write_attempts==0);
    capture_registry=&registry;start_probe();capture_fields_active=false;set_condition_script(&server_item,.5f);
    CHECK(server_item.m_fCondition==.5f && !capture_failed && capture_write_attempts==0);
    start_probe();CSE_ALifeInventoryItem stale_item;set_condition_script(&stale_item,.2f);
    CHECK(stale_item.m_fCondition==.2f && !capture_failed && capture_write_attempts==0);
    CSE_ALifeInventoryItem other_item;other_item.ID=43;registry.objects[43]=&other_item;
    set_condition_script(&other_item,.3f);
    CHECK(other_item.m_fCondition==.3f && !capture_failed && capture_write_attempts==0);
    start_probe();seq=authority_journal.sequence();
    coop_world_capture_address_write(&server_item.o_Position);server_item.o_Position=17;
    coop_world_capture_address_write(&server_item.o_Position);server_item.o_Position=0;
    CHECK(capture_failed && capture_write_attempts==2 && authority_journal.sequence()==seq);
    start_probe();coop_world_capture_address_write(&server_item.o_Angle);CHECK(capture_failed);
    start_probe();coop_world_capture_address_write(&server_item);CHECK(capture_failed);
    for(const auto* address:{&item.runtime.matrix.i,&item.runtime.matrix.j,&item.runtime.matrix.k,&item.runtime.matrix.c}) {
        start_probe();coop_world_capture_address_write(address);CHECK(capture_failed && capture_write_attempts==1);
    }
    start_probe();Vec temporary;coop_world_capture_address_write(&temporary);
    coop_world_capture_address_write(&other_item.o_Position);coop_world_capture_address_write(nullptr);
    CHECK(!capture_failed && capture_write_attempts==0);
    start_probe();level.Objects.current=&replacement;coop_world_capture_address_write(&item.runtime.matrix.c);
    CHECK(!capture_failed);level.Objects.current=&item.runtime;
    start_probe();registry.objects.erase(42);coop_world_capture_address_write(&server_item.o_Position);
    CHECK(!capture_failed);registry.objects[42]=&server_item;
    start_probe();capture_fields_active=false;coop_world_capture_address_write(&server_item.o_Position);
    CHECK(!capture_failed);capture_fields_active=true;capture_registry=nullptr;
    coop_world_capture_address_write(&server_item.o_Position);CHECK(!capture_failed);
    CSE_ALifeCreatureAbstract server_creature;registry.objects[42]=&server_creature;
    capture_registry=&registry;start_probe();seq=authority_journal.sequence();
    coop_world_capture_address_write(&server_creature.o_torso);server_creature.o_torso.yaw=1;
    coop_world_capture_address_write(&server_creature.o_torso);server_creature.o_torso.yaw=0;
    CHECK(capture_failed && capture_write_attempts==2 && authority_journal.sequence()==seq);
    start_probe();CSE_ALifeCreatureAbstract stale_creature;
    coop_world_capture_address_write(&stale_creature.o_torso);CHECK(!capture_failed);
    registry.objects.erase(42);coop_world_capture_address_write(&server_creature.o_torso);CHECK(!capture_failed);
    registry.objects[42]=&server_creature;start_probe();capture_fields_active=false;
    coop_world_capture_address_write(&server_creature.o_torso);CHECK(!capture_failed);
    capture_fields_active=true;start_probe();seq=authority_journal.sequence();
    coop_world_capture_address_write(server_creature.visual());
    CHECK(capture_failed && capture_write_attempts==1 && authority_journal.sequence()==seq);
    start_probe();coop_world_capture_address_write(stale_creature.visual());CHECK(!capture_failed);
    registry.objects[42]=&server_item;start_probe();
    coop_world_capture_address_write(static_cast<CSE_ALifeInventoryItem*>(&server_item));
    CHECK(capture_failed && capture_write_attempts==1);
    start_probe();coop_world_capture_address_write(static_cast<CSE_ALifeInventoryItem*>(&other_item));CHECK(!capture_failed);
    registry.objects.erase(42);coop_world_capture_address_write(server_item.visual());CHECK(!capture_failed);
    registry.objects[42]=&server_item;start_probe();capture_registry=nullptr;
    coop_world_capture_address_write(server_item.visual());CHECK(!capture_failed);
    // Extracted production reader: host life 900 maps to local 42, not local life.
    loaded_registry=&registry;g_pGameLevel=&level;
    CSE_ALifeDynamicObject loaded_server;loaded_server.s_name.value="dog_weak";
    registry.objects[42]=&loaded_server;registry.lives[42]=123;
    CGameObject loaded_object;loaded_object.name.value="dog_weak";
    FixtureCreature loaded_creature;loaded_object.creature=&loaded_creature;
    level.Objects.current=&loaded_object;test_loaded_ids={{900u,u16(42)},{901u,u16(43)}};
    CHECK(loaded_bindings.begin(scope,{{42,65535,900,coop_world::ObjectDomain::CommonCreature,"dog_weak",true}}));
    CHECK(loaded_bindings.observe(42,65535,"dog_weak",123));
    coop_world::SelectedState wanted,observed;wanted.life=900;wanted.section=1;
    CHECK(coop_world_read_loaded_state(scope,wanted,observed));
    CHECK(observed.life==900 && observed.health==.75f && observed.pose[0]==1);
    loaded_server.ID_Parent=43;CHECK(!coop_world_read_loaded_state(scope,wanted,observed));
    wanted.parent_life=901;CHECK(coop_world_read_loaded_state(scope,wanted,observed));
    CHECK(observed.parent_life==901 && observed.pose[0]==0);
    test_loaded_ids.erase(901);CHECK(!coop_world_read_loaded_state(scope,wanted,observed));
    wanted.parent_life=0;loaded_server.ID_Parent=65535;
    loaded_server.m_bOnline=false;CHECK(!coop_world_read_loaded_state(scope,wanted,observed));loaded_server.m_bOnline=true;
    loaded_object.destroyed=true;CHECK(!coop_world_read_loaded_state(scope,wanted,observed));loaded_object.destroyed=false;
    loaded_server.s_name.value="medkit";CHECK(!coop_world_read_loaded_state(scope,wanted,observed));
    wanted.section=2;loaded_object.name.value="medkit";
    CHECK(!coop_world_read_loaded_state(scope,wanted,observed));
    loaded_bindings.clear();
    CHECK(loaded_bindings.begin(scope,{{42,65535,900,coop_world::ObjectDomain::CommonItem,"medkit",true}}));
    CHECK(loaded_bindings.observe(42,65535,"medkit",123));
    CEatableItem loaded_edible;loaded_edible.m_iRemainingUses=1;
    FixtureInventory loaded_inventory;loaded_inventory.edible=&loaded_edible;loaded_object.inventory=&loaded_inventory;
    CHECK(coop_world_read_loaded_state(scope,wanted,observed));
    CHECK(observed.uses==1 && observed.max_uses==3 && observed.condition==.8f && observed.health==0);
    loaded_registry=nullptr;CHECK(!coop_world_read_loaded_state(scope,wanted,observed));
    // Full completion follows runtime events, not the server's final owner.
    authority_journal.end();CHECK(authority_journal.begin(scope));journal_registry=&registry;journal_failed=false;
    CHECK(authority_journal.pin(scope,token,base)==coop_world::JournalResult::Ok);
    loaded_server.ID=42;loaded_server.ID_Parent=65535;registry.objects[42]=&loaded_server;registry.lives[42]=123;
    CSE_ALifeDynamicObject owner_a,owner_b;owner_a.ID=43;owner_b.ID=44;
    registry.objects[43]=&owner_a;registry.lives[43]=124;registry.objects[44]=&owner_b;registry.lives[44]=125;
    CGameObject runtime_a,runtime_b;runtime_a.id=43;runtime_b.id=44;loaded_object.parent=nullptr;
    capture_ids={{42,65535,123,coop_world::ObjectDomain::CommonItem,"medkit",true},{43,65535,124,coop_world::ObjectDomain::CommonCreature,"stalker",true},{44,65535,125,coop_world::ObjectDomain::CommonCreature,"stalker",true}};
    selected_baseline_valid=true;parent_catalog=capture_ids;capture_ids.clear();test_clock=100;
    coop_world::SelectedState seed;seed.life=123;seed.section=2;
    CHECK(coop_world_read_selected_state(parent_catalog[0],seed));CHECK(parent_queue.begin(scope,{seed}));
    CHECK(capture_ids.empty()&&parent_catalog.size()==3);
    auto ownership=coop_world_prepare_parent_change(&loaded_server);loaded_server.ID_Parent=43;
    coop_world_committed_parent_change(ownership);CHECK(parent_queue.pending()==1&&authority_journal.sequence()==0);
    coop_world_capture_parents();CHECK(!journal_failed&&authority_journal.sequence()==0);
    auto receipt=coop_world_begin_parent_runtime(42,43);CHECK(receipt.ticket!=0);
    loaded_object.parent=&runtime_a;coop_world_finish_parent_runtime(receipt);
    CHECK(!journal_failed&&parent_queue.pending()==0&&authority_journal.sequence()==1);
    CHECK(authority_journal.read(scope,token,1,record)==coop_world::JournalResult::Ok);
    coop_world::ParentEvent full;CHECK(coop_world::decode_parent_event(record,full)&&full.previous==0&&full.state.parent_life==124);
    // Both server operations precede runtime SELL. Server is already at B while
    // runtime temporarily becomes root; the event must preserve that root pose.
    ownership=coop_world_prepare_parent_change(&loaded_server);loaded_server.ID_Parent=65535;coop_world_committed_parent_change(ownership);
    ownership=coop_world_prepare_parent_change(&loaded_server);loaded_server.ID_Parent=44;coop_world_committed_parent_change(ownership);
    CHECK(!journal_failed&&parent_queue.pending()==2);
    receipt=coop_world_begin_parent_runtime(42,65535);CHECK(receipt.ticket!=0);
    loaded_object.parent=nullptr;loaded_object.matrix.c.x=33;coop_world_finish_parent_runtime(receipt);
    CHECK(!journal_failed&&authority_journal.sequence()==2&&parent_catalog[0].parent==65535);
    CHECK(authority_journal.read(scope,token,2,record)==coop_world::JournalResult::Ok);
    CHECK(coop_world::decode_parent_event(record,full)&&full.previous==124&&full.state.pose[9]==33&&full.state.parent_life==0);
    receipt=coop_world_begin_parent_runtime(42,44);CHECK(receipt.ticket!=0);
    loaded_object.parent=&runtime_b;coop_world_finish_parent_runtime(receipt);
    CHECK(!journal_failed&&authority_journal.sequence()==3&&parent_catalog[0].parent==44&&parent_queue.pending()==0);
    CHECK(authority_journal.read(scope,token,3,record)==coop_world::JournalResult::Ok);
    CHECK(coop_world::decode_parent_event(record,full)&&full.previous==0&&full.state.parent_life==125&&full.state.pose[9]==0);
    // No runtime completion: bounded rejection, not a fabricated pose.
    ownership=coop_world_prepare_parent_change(&loaded_server);loaded_server.ID_Parent=65535;coop_world_committed_parent_change(ownership);
    // Same-life scalar mutation must not slip ahead of its unresolved parent.
    coop_world_committed_medkit_condition(&loaded_object,.8f,.7f);CHECK(journal_failed&&authority_journal.sequence()==3);journal_failed=false;
    loaded_object.parent=nullptr;receipt=coop_world_begin_parent_runtime(42,65535);CHECK(!receipt.ticket&&journal_failed);journal_failed=false;
    loaded_object.parent=&runtime_b;receipt=coop_world_begin_parent_runtime(42,65535);CHECK(receipt.ticket!=0);
    loaded_object.parent=nullptr;registry.lives[42]=999;coop_world_finish_parent_runtime(receipt);CHECK(journal_failed&&authority_journal.sequence()==3);
    journal_failed=false;registry.lives[42]=123;
    test_clock+=5000;coop_world_capture_parents();CHECK(journal_failed&&authority_journal.sequence()==3);
    parent_queue.clear();journal_failed=false;selected_baseline_valid=false;
    seed.parent_life=125;seed.pose={};loaded_server.ID_Parent=44;
    CHECK(parent_queue.begin(scope,{seed}));ownership=coop_world_prepare_parent_change(&loaded_server);
    loaded_server.ID_Parent=65535;coop_world_committed_parent_change(ownership,true);
    CHECK(!journal_failed&&authority_journal.sequence()==3&&parent_queue.pending()==0);
    removal=coop_world_prepare_life_removal(registry,&loaded_server);registry.objects.erase(42);registry.lives.erase(42);
    coop_world_removed_life(registry,removal);
    CHECK(!journal_failed&&authority_journal.read(scope,token,4,record)==coop_world::JournalResult::Ok);
    CHECK(record.kind==coop_world::JournalKind::RegistryRemove&&record.life==123&&record.parent_life==125);
    std::printf("PASS B1.2 medkit native capture: %u checks\n",checks);
}

