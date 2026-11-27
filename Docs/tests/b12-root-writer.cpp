#include "coop_spawn_replay.h"
#include <cstdio>
#include <cstdlib>
using namespace coop_world;
unsigned creates=0,writes=0,fail_create=0,checks=0;bool writer_ok=true;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL root writer %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
bool coop_world_materialize_mirror_root(const coop_world_wire::SnapshotCheckpoint&,const SelectedSpawnBundle&,uint16_t,bool=false) {
    ++creates;return creates!=fail_create;
}
bool coop_world_apply_selected_plan(const Scope&,const SelectedReplayPlan&) {++writes;return writer_ok;}
bool coop_world_queue_root_removals(const Scope&,const std::vector<SelectedState>&,bool,const RootSpawnReplayPlan::ActorItems&,bool=false) {return true;}
bool coop_world_verify_dog_navigation(const Scope&,const SelectedSpawnBundle&) {return true;}
bool coop_world_retire_offline(const Scope&,uint32_t,bool){return true;}
namespace coop_stalker_view {bool apply_vitals(const Scope&,const StalkerVitals&,bool){return true;}}
void Msg(const char*,...) {}
unsigned ground_checks=0,ground_writes=0;bool ground_ok=true;
bool apply_ground_pose(const Scope&,const InventoryGroundPose&,bool check) {
    if(check){++ground_checks;return ground_ok;}
    ++ground_writes;return true;
}
bool retire_offmap_object(const Scope&,uint32_t,uint32_t){std::abort();}
bool apply_squad_change(const Scope&,const SquadChange&){std::abort();}
bool apply_storage_box(const Scope&,const StorageBox&){std::abort();}
bool apply_inventory_contents(const Scope&,uint32_t,const InventoryState&,bool){std::abort();}
bool apply_inventory_move(const Scope&,const InventoryMove&){std::abort();}
bool apply_ground_presence(const Scope&,const GroundPresence&){std::abort();}
bool create_inventory_birth(const Scope&,const InventoryBirth&){std::abort();}
bool create_stalker_birth(const Scope&,const StalkerBirth&){std::abort();}
bool apply_stalker_presence(const coop_world_wire::SnapshotCheckpoint&,const StalkerPresence&){std::abort();}
bool begin_bound_retirement(const coop_world_wire::SnapshotCheckpoint&,const BoundRetirement&){std::abort();}
SnapshotBindings loaded_bindings;
#include "b12-root-writer-native.h"
int main() {
    RootSpawnReplayPlan plan;plan.selected.checkpoint={{1,2,3},4,10};plan.selected.head=12;
    SelectedSpawnBundle spawn;spawn.descriptor.host_id=50;spawn.descriptor.domain=ObjectDomain::CommonItem;
    auto& s=spawn.descriptor.state;s.life=100;s.section=2;s.uses=s.max_uses=3;s.condition=1;s.pose[0]=s.pose[4]=s.pose[8]=1;spawn.native={1,0};
    plan.spawns={spawn};plan.selected.rows={s};const auto scope=plan.selected.checkpoint.scope;
    CHECK(!coop_world_apply_root_spawn_plan({2,2,3},plan)&&creates==0&&writes==0);
    auto bad=plan;bad.selected.rows.clear();CHECK(!coop_world_apply_root_spawn_plan(scope,bad)&&creates==0);
    bad=plan;bad.spawns.push_back(spawn);CHECK(!coop_world_apply_root_spawn_plan(scope,bad)&&creates==0);
    bad=plan;bad.spawns[0].native.clear();CHECK(!coop_world_apply_root_spawn_plan(scope,bad)&&creates==0);
    bad=plan;bad.selected.rows[0].parent_life=200;CHECK(!coop_world_apply_root_spawn_plan(scope,bad)&&creates==0);
    fail_create=1;CHECK(!coop_world_apply_root_spawn_plan(scope,plan)&&creates==1&&writes==0);
    fail_create=0;writer_ok=false;CHECK(!coop_world_apply_root_spawn_plan(scope,plan)&&creates==2&&writes==1);
    writer_ok=true;CHECK(coop_world_apply_root_spawn_plan(scope,plan)&&creates==3&&writes==2);
    auto second=spawn;second.descriptor.host_id=51;second.descriptor.state.life=101;
    plan.spawns.push_back(second);plan.selected.rows.push_back(second.descriptor.state);
    fail_create=5;CHECK(!coop_world_apply_root_spawn_plan(scope,plan)&&creates==5&&writes==2);
    RootSpawnReplayPlan physics;physics.selected.checkpoint=plan.selected.checkpoint;physics.selected.head=12;
    physics.ground_poses.resize(2);physics.selected.processed=2;
    ground_ok=false;CHECK(!coop_world_apply_root_spawn_plan(scope,physics) && ground_checks==1 && !ground_writes);
    ground_ok=true;CHECK(coop_world_apply_root_spawn_plan(scope,physics) && ground_checks==3 && ground_writes==2);
    std::printf("PASS native root writer ordering/rejection: %u checks\n",checks);
}
