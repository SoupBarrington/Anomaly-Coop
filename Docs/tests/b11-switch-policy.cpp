#include "coop_snapshot_ids.h"
#include "coop_life_ids.h"
#include "coop_offline_schedule_gate.h"
#include <cstdio>
#include <stdexcept>
using u16=uint16_t;
struct Name { const char* operator*() const { return "fixture"; } };
struct CSE_ALifeDynamicObject {
    u16 ID=0,ID_Parent=65535;unsigned m_tGraphID=1;bool m_bOnline=false;
    Name s_name;std::vector<u16> children;int spawns=0;
    virtual ~CSE_ALifeDynamicObject()=default;
    virtual void switch_online() { ++spawns;m_bOnline=true; }
};
struct CSE_ALifeCreatureActor:CSE_ALifeDynamicObject {};
struct CSE_ALifeOnlineOfflineGroup:CSE_ALifeDynamicObject {
    std::map<u16,CSE_ALifeDynamicObject*> members;
    const auto& squad_members() const { return members; }
};
template<class T> T smart_cast(CSE_ALifeDynamicObject* o) { return dynamic_cast<T>(o); }
struct CALifeObjectRegistry {
    coop_world::LifeIDs lives;
    std::map<u16,CSE_ALifeDynamicObject*> objects;
    CSE_ALifeDynamicObject* object(u16 id,bool) const { auto i=objects.find(id);return i==objects.end()?nullptr:i->second; }
    bool coop_life_id(u16 id,uint32_t& life) const { return lives.lookup(id,life); }
};
static CSE_ALifeCreatureActor fixture_actor;
struct Graph { CSE_ALifeCreatureActor* actor() const { return &fixture_actor; } };
struct ALife { Graph graph() const { return {}; } };
struct Vertex { unsigned id;unsigned level_id() const { return id; } };
struct GameGraph {
    Vertex here{1},elsewhere{2};
    bool valid_vertex_id(unsigned id) const { return id==1 || id==2; }
    const Vertex* vertex(unsigned id) const { return id==1?&here:&elsewhere; }
};
struct AI { ALife alife() const { return {}; } GameGraph g;const GameGraph& game_graph() const { return g; } };
static AI state;
static AI& ai() { return state; }
static void Msg(const char*,...) {}
static void FlushLog() {}
static coop_world::OfflineScheduleGate offline_gate;
static coop_world::SnapshotBindings loaded_bindings;
static const CALifeObjectRegistry* loaded_registry=nullptr;
static bool materialization_failed=false,materialization_sealed=false;
static std::map<u16,uint32_t> personal_roots;
#include "b11-switch-policy-native.h"
static void check(bool v,const char* s) { if(!v) throw std::runtime_error(s); }
int main()
{
    try {
        using D=coop_world::ObjectDomain;
        CALifeObjectRegistry registry;loaded_registry=&registry;
        CSE_ALifeOnlineOfflineGroup group;group.ID=42;
        CSE_ALifeDynamicObject npc,item,kit;npc.ID=44;item.ID=43;item.ID_Parent=44;kit.ID=99;kit.ID_Parent=0;
        npc.children={43};group.members[44]=&npc;
        registry.objects={{u16(0),&fixture_actor},{u16(42),&group},{u16(43),&item},{u16(44),&npc},{u16(99),&kit}};
        std::vector<coop_world::SnapshotID> rows{{0,65535,100,D::Actor,"actor",true},
            {42,65535,101,D::CommonOther,"group",true},{44,65535,102,D::CommonCreature,"npc",true},
            {43,44,103,D::CommonItem,"item",true}};
        for(const auto& pair:registry.objects) check(registry.lives.add(pair.first),"life fixture");
        auto bind=[&]() {
            loaded_bindings.clear();check(loaded_bindings.begin({1,1,1},rows),"table fixture");
            for(const auto& row:rows) { uint32_t life=0;registry.coop_life_id(row.local,life);
                check(loaded_bindings.observe(row.local,row.parent,row.section.c_str(),life),"bind fixture"); }
            materialization_failed=materialization_sealed=false;group.m_bOnline=false;group.spawns=0;
        };
        bind();check(!coop_world_handle_switch(registry,&group),"standalone intercepted");
        check(offline_gate.prepare() && offline_gate.attach(&registry),"gate fixture");
        check(!coop_world_handle_switch(registry,&fixture_actor) && !coop_world_handle_switch(registry,&kit),"actor/new kit blocked");
        check(coop_world_handle_switch(registry,&group) && group.spawns==1 && !materialization_failed,"valid group closure blocked");
        bind();materialization_sealed=true;
        check(coop_world_handle_switch(registry,&group) && group.spawns==0,"sealed plan respawned old object");
        bind();rows[2].online=false;bind();coop_world_handle_switch(registry,&group);
        check(materialization_failed && group.spawns==0,"offline group member spawned");rows[2].online=true;
        bind();npc.m_tGraphID=2;coop_world_handle_switch(registry,&group);
        check(materialization_failed && group.spawns==0,"foreign-map group member spawned");npc.m_tGraphID=1;
        bind();group.members[44]=nullptr;coop_world_handle_switch(registry,&group);
        check(materialization_failed && group.spawns==0,"unregistered group member dereferenced");group.members[44]=&npc;
        bind();registry.lives.remove(44);registry.lives.add(44);coop_world_handle_switch(registry,&group);
        check(materialization_failed && group.spawns==0,"reused member id spawned");
        bind();item.ID_Parent=42;coop_world_handle_switch(registry,&group);
        check(materialization_failed && group.spawns==0,"changed inventory parent spawned");item.ID_Parent=44;
        bind();materialization_sealed=true;
        CSE_ALifeDynamicObject box;box.ID=200;registry.objects[200]=&box;registry.lives.add(200);
        uint32_t box_life=0;registry.coop_life_id(200,box_life);
        check(coop_world_handle_switch(registry,&box),"unregistered personal root allowed");
        personal_roots[200]=box_life;
        check(!coop_world_handle_switch(registry,&box),"explicit personal root frozen");
        kit.ID_Parent=200;check(!coop_world_handle_switch(registry,&kit),"personal root child frozen");
        item.ID_Parent=200;check(coop_world_handle_switch(registry,&item),"common child borrowed personal permission");item.ID_Parent=44;
        CSE_ALifeDynamicObject alias;alias.ID=200;
        check(!coop_world_personal_root(registry,&alias,&alias),"provisional root pointer borrowed permission");
        registry.lives.remove(200);registry.lives.add(200);
        check(coop_world_handle_switch(registry,&box),"new root life borrowed old permission");
        kit.ID_Parent=0;personal_roots.clear();
        loaded_bindings.clear();materialization_failed=false;group.spawns=0;
        check(coop_world_handle_switch(registry,&group) && group.spawns==0,"transport cleanup reopened independent switch");
        offline_gate.unload(&registry);check(!coop_world_handle_switch(registry,&group),"unload retained switch policy");
        puts("PASS personal root switch: explicit life, personal child, common child refusal, pointer alias and ID reuse");
        puts("PASS native switch policy: group/inventory closure, wrong map, stale life, changed parent, null member");
        puts("PASS native switch policy: actor/new kit exceptions, sealed plan, cleanup and standalone fallback");
        return 0;
    } catch(const std::exception& e) { std::fprintf(stderr,"FAIL %s\n",e.what());return 1; }
}
