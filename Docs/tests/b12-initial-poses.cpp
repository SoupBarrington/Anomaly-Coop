#include "coop_initial_scalars.h"
#include "coop_selected_replay.h"
#include "coop_window_replay.h"
#include "coop_initial_pose.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
namespace GameGraph{using _GRAPH_ID=uint16_t;}
struct TestLocation {uint32_t graph=1,node=2;void game_vertex(uint16_t v){graph=v;}void level_vertex(uint32_t v){node=v;}uint32_t game_vertex_id()const{return graph;}uint32_t level_vertex_id()const{return node;}};
bool coop_world_navigation_valid(uint32_t graph,uint32_t node){return graph>0&&graph<1000&&node<1000;}
using u8=uint8_t;using u16=uint16_t;using u32=uint32_t;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL scalar %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
template<class T,class U>T smart_cast(U* p){return dynamic_cast<T>(p);}
template<class... Args>void Msg(const char*,Args...){} void FlushLog(){}
struct Name{const char* value="medkit";const char* operator*()const{return value;}};
struct Vec{float x=0,y=0,z=0;void set(float a,float b,float d){x=a;y=b;z=d;}bool similar(const Vec& v,float e)const{return std::fabs(x-v.x)<=e&&std::fabs(y-v.y)<=e&&std::fabs(z-v.z)<=e;}};
using Fvector=Vec;
struct Fmatrix{Vec i{1,0,0},j{0,1,0},k{0,0,1},c;void identity(){*this=Fmatrix{};}void set(const Fmatrix& m){*this=m;}void getXYZ(Vec& v)const{v.set(0,0,0);}
 Vec rotate(const Vec& v)const{return {i.x*v.x+j.x*v.y+k.x*v.z,i.y*v.x+j.y*v.y+k.y*v.z,i.z*v.x+j.z*v.y+k.z*v.z};}
 void mul(const Fmatrix& a,const Fmatrix& b){i=a.rotate(b.i);j=a.rotate(b.j);k=a.rotate(b.k);c=a.rotate(b.c);c.x+=a.c.x;c.y+=a.c.y;c.z+=a.c.z;}
 void invert(const Fmatrix& a){i={a.i.x,a.j.x,a.k.x};j={a.i.y,a.j.y,a.k.y};k={a.i.z,a.j.z,a.k.z};c=rotate({-a.c.x,-a.c.y,-a.c.z});}
};
constexpr int mh_clear=0;
using Matrix=Fmatrix;
struct Bounds{bool contains(const Vec& v)const{return std::fabs(v.x)<1000&&std::fabs(v.y)<1000&&std::fabs(v.z)<1000;}};
Bounds ph_boundaries(){return {};}
struct CPHMovementControl{bool exists=true,bad_read=false;unsigned writes=0;Vec pos,velocity{1,2,3};bool CharacterExist()const{return exists;}void SetPosition(const Vec& p){pos=p;++writes;}void SetVelocity(float x,float y,float z){velocity.set(x,y,z);}void GetPosition(Vec& p){p=pos;if(bad_read)p.x+=1;}};
struct CCharacterPhysicsSupport{CPHMovementControl* control=nullptr;CPHMovementControl* movement(){return control;}};
struct CPhysicsShell{bool active=true,bad_read=false;unsigned count=1,writes=0;Fmatrix pose;bool isActive()const{return active;}unsigned get_ElementsNumber()const{return count;}void GetGlobalTransformDynamic(Fmatrix* p){*p=pose;if(bad_read&&writes)p->c.x+=1;}void SetGlTransformDynamic(const Fmatrix& p){pose=p;++writes;}void TransformPosition(const Fmatrix& delta,int){auto previous=pose;pose.mul(delta,previous);++writes;}};
struct CPhysicsShellHolder{CPhysicsShell* shell=nullptr;CCharacterPhysicsSupport* support=nullptr;CPhysicsShell* PPhysicsShell(){return shell;}CCharacterPhysicsSupport* character_physics_support(){return support;}};
struct CSE_ALifeDynamicObject{virtual ~CSE_ALifeDynamicObject()=default;u16 ID_Parent=65535;bool m_bOnline=true;Name s_name;u32 m_tGraphID=1,m_tNodeID=2;Vec o_Position,o_Angle;};
struct CSE_ALifeCreatureAbstract:CSE_ALifeDynamicObject{uint64_t m_game_death_time=777;u16 killer=65535;float health=1;float get_health()const{return health;}void set_health(float v){CHECK(!(v>0 && killer!=65535));health=v;}u16 get_killer_id()const{return killer;}};
struct CSE_ALifeInventoryItem:CSE_ALifeDynamicObject{float m_fCondition=1;};
struct CEntityAlive{float health=-1;uint64_t m_game_death_time=777;u32 local_time=999;
 unsigned health_writes=0;bool reject_health=false;void SetfHealth(float v){++health_writes;if(!reject_health)health=v;}float GetfHealth()const{return health;}bool AlreadyDie()const{return local_time!=0;}u32 GetLevelDeathTime()const{return local_time;}uint64_t GetGameDeathTime()const{return m_game_death_time;}};
struct CEatableItem{u8 m_iRemainingUses=3,m_iMaxUses=3;float m_fCondition=1;bool corrupt_read=false;
 u8 GetRemainingUses()const{return corrupt_read?u8(200):m_iRemainingUses;}u8 GetMaxUses()const{return m_iMaxUses;}float GetCondition()const{return m_fCondition;}CEatableItem* cast_eatable_item(){return this;}};
struct CGameObject{virtual ~CGameObject()=default;TestLocation location;TestLocation& ai_location(){return location;}CPhysicsShellHolder* holder=nullptr;CPhysicsShellHolder* cast_physics_shell_holder(){return holder;}bool destroyed=false;Name name;Matrix matrix;CEntityAlive* creature=nullptr;CEatableItem* item=nullptr;
 bool getDestroy()const{return destroyed;}const Name& cNameSect()const{return name;}Matrix& XFORM(){return matrix;}
 CEntityAlive* cast_entity_alive(){return creature;}CEatableItem* cast_inventory_item(){return item;}};
struct CPoltergeist:CGameObject{Fvector m_current_position;bool is_hidden(){return true;}};
struct Registry{std::map<u16,CSE_ALifeDynamicObject*> values;CSE_ALifeDynamicObject* object(u16 id,bool)const{auto i=values.find(id);return i==values.end()?nullptr:i->second;}} registry;
const Registry* loaded_registry=&registry;
struct Objects{std::map<u16,CGameObject*> values;CGameObject* net_Find(u16 id){auto i=values.find(id);return i==values.end()?nullptr:i->second;}};
struct TestLevel{Objects Objects;} level;
TestLevel* g_pGameLevel=&level;TestLevel& Level(){return level;}
struct Gate{bool enabled=true;bool active()const{return enabled;}}offline_gate;
bool materialization_sealed=true;
std::map<u32,u16> bindings;
coop_world::SnapshotBindings loaded_bindings;
coop_world::Scope test_scope{1,1,1};
bool coop_world_resolve(const coop_world::Scope& scope,u32 life,u16& local){if(!(scope==test_scope))return false;auto i=bindings.find(life);if(i==bindings.end())return false;local=i->second;return true;}
bool mirror=true;bool coop_world_is_mirror_object(u16){return mirror;}

bool coop_world_apply_loaded_scalars(const coop_world::Scope&,const std::vector<uint8_t>&,bool=false,bool=true);
bool coop_world_apply_loaded_poses(const coop_world::Scope&,const std::vector<uint8_t>&,bool=false,bool=true);
unsigned death_calls=0;bool death_ready=true,death_fail=false;CPhysicsShell death_shell;
bool coop_mirror_dog_death(CGameObject* object,float health,uint64_t clock,bool preflight) {
 if(!death_ready || !object || !object->creature || object->creature->AlreadyDie() || !object->holder || !object->holder->support || !object->holder->support->control->exists)return false;
 if(preflight)return true;
 ++death_calls;object->creature->health=health;object->creature->local_time=999;object->creature->m_game_death_time=clock;
 object->holder->support->control->exists=false;object->holder->shell=&death_shell;return !death_fail;
}
bool coop_world_parent_preflight(const coop_world::Scope&,const std::vector<coop_world::SelectedParentTransition>& t){return t.empty();}
bool coop_world_parent_runtime(const coop_world::Scope&,const coop_world::SelectedParentTransition&,bool){return false;}
static bool coop_apply_killer(CGameObject*,const std::string&) {return true;}
#include "b12-initial-poses-native.h"
int main(){
 CHECK(loaded_bindings.begin(test_scope,{{42,65535,1,coop_world::ObjectDomain::CommonItem,"medkit",true},
    {43,65535,2,coop_world::ObjectDomain::CommonCreature,"dog_weak",true}}));
 CHECK(loaded_bindings.observe(42,65535,"medkit",91) && loaded_bindings.observe(43,65535,"dog_weak",92));
 CSE_ALifeInventoryItem server_item;CSE_ALifeCreatureAbstract server_dog;server_dog.s_name.value="dog_weak";
 CEatableItem item;CEntityAlive dog;dog.health=1;dog.local_time=0;dog.m_game_death_time=0;
 CGameObject object_item,object_dog;object_item.item=&item;object_dog.creature=&dog;object_dog.name.value="dog_weak";
 CPhysicsShell shell;CPHMovementControl movement;CCharacterPhysicsSupport support;support.control=&movement;
 CPhysicsShellHolder item_holder,dog_holder;item_holder.shell=&shell;dog_holder.support=&support;object_item.holder=&item_holder;object_dog.holder=&dog_holder;
 registry.values={{u16(42),&server_item},{u16(43),&server_dog}};level.Objects.values={{u16(42),&object_item},{u16(43),&object_dog}};bindings={{1u,u16(42)},{2u,u16(43)}};
 coop_world::SelectedState kit;kit.life=1;kit.section=2;kit.graph=1;kit.node=2;kit.max_uses=3;kit.uses=3;kit.condition=1;kit.pose[0]=kit.pose[4]=kit.pose[8]=1;kit.pose[9]=10;
 auto live=kit;live.life=2;live.section=1;live.uses=live.max_uses=0;live.condition=0;live.health=1;live.pose[9]=20;
 coop_world::SelectedBaseline baseline;baseline.checkpoint={test_scope,1,0};baseline.rows={kit,live};std::vector<uint8_t> bytes;
 auto encode=[&](){CHECK(coop_world::encode_selected_baseline(baseline,bytes));};encode();
 auto untouched=[&](){CHECK(shell.writes==0 && movement.writes==0 && object_item.matrix.c.x==0 && object_dog.matrix.c.x==0);};
 movement.exists=false;CHECK(!coop_world_apply_loaded_poses(test_scope,bytes));untouched();movement.exists=true;
 shell.active=false;CHECK(!coop_world_apply_loaded_poses(test_scope,bytes));untouched();shell.active=true;
 shell.count=0;CHECK(!coop_world_apply_loaded_poses(test_scope,bytes));untouched();shell.count=1;
 item_holder.shell=nullptr;CHECK(!coop_world_apply_loaded_poses(test_scope,bytes));untouched();item_holder.shell=&shell;
 baseline.rows[1].pose[0]=0;encode();CHECK(!coop_world_apply_loaded_poses(test_scope,bytes));untouched();baseline.rows[1]=live;
 baseline.rows[1].pose[9]=2000;encode();CHECK(!coop_world_apply_loaded_poses(test_scope,bytes));untouched();baseline.rows[1]=live;encode();
 bindings.erase(2);CHECK(!coop_world_apply_loaded_poses(test_scope,bytes));untouched();bindings[2]=43;
 mirror=false;CHECK(!coop_world_apply_loaded_poses(test_scope,bytes));untouched();mirror=true;
 CHECK(coop_world_apply_loaded_poses(test_scope,bytes));
 CHECK(shell.writes==1 && movement.writes==1 && object_item.matrix.c.x==10 && object_dog.matrix.c.x==20);
 CHECK(shell.pose.c.x==10 && movement.pos.x==20 && movement.velocity.x==0);
 CHECK(server_item.o_Position.x==10 && server_dog.o_Position.x==20);
 CHECK(coop_world_apply_loaded_poses(test_scope,bytes));
 shell.bad_read=true;CHECK(!coop_world_apply_loaded_poses(test_scope,bytes));shell.bad_read=false;
 movement.bad_read=true;CHECK(!coop_world_apply_loaded_poses(test_scope,bytes));movement.bad_read=false;
 // Dead creature uses a shell, never the live movement path.
 CPhysicsShell corpse;dog_holder.shell=&corpse;dog.health=-1;dog.local_time=999;dog.m_game_death_time=100;
 baseline.rows[1].health=-1;baseline.rows[1].dead=1;baseline.rows[1].level_death=20;baseline.rows[1].game_death=100;encode();
 corpse.pose.i={.333762348f,.168002635f,.930919945f};corpse.pose.j={-.12432234f,.987324536f,-.131023943f};corpse.pose.k={-.938629985f,-.069455594f,.34510833f};
 auto raw=coop_pose_array(corpse.pose);CHECK(!coop_world::initial_pose_rigid(raw));
 auto canonical=raw;CHECK(coop_world::canonical_ragdoll_pose(canonical)&&coop_world::initial_pose_rigid(canonical));
 std::array<float,12> snork{{-.610677f,-.184384f,.785682f,-.217759f,.979070f,.061024f,-.770542f,-.144110f,-.632338f,5,6,7}};
 CHECK(!coop_world::initial_pose_rigid(snork));CHECK(coop_world::canonical_ragdoll_pose(snork) && coop_world::initial_pose_rigid(snork));
 CHECK(snork[9]==5 && snork[10]==6 && snork[11]==7);
 auto malformed=raw;malformed[0]=10;const auto unchanged=malformed;CHECK(!coop_world::canonical_ragdoll_pose(malformed)&&malformed==unchanged);
 auto reflection=canonical;for(unsigned k=6;k<9;++k)reflection[k]=-reflection[k];CHECK(!coop_world::canonical_ragdoll_pose(reflection));
 const auto before=movement.writes;CHECK(coop_world_apply_loaded_poses(test_scope,bytes));
 CHECK(corpse.writes==1 && std::fabs(corpse.pose.c.x-20)<.002f && movement.writes==before && dog.local_time==999);
 // Attached item needs no independent shell/pose.
 baseline.rows[0].parent_life=2;baseline.rows[0].pose={};server_item.ID_Parent=43;item_holder.shell=nullptr;encode();
 CHECK(coop_world_apply_loaded_poses(test_scope,bytes));
 // Full runtime tail: preflight scalars AND physics before any write.
 baseline.rows={kit,live};server_item.ID_Parent=65535;item_holder.shell=&shell;dog_holder.shell=nullptr;
 dog.health=1;dog.local_time=0;dog.m_game_death_time=0;server_dog.health=1;server_dog.killer=65535;encode();
 coop_world_wire::JournalRange range;range.checkpoint=baseline.checkpoint;range.head=3;
 std::vector<uint8_t> health{1,2,0,0,0,0};float hp=.5f;std::memcpy(health.data()+2,&hp,4);
 std::vector<uint8_t> pose(51);pose[0]=1;pose[1]=3;pose[2]=1;auto moved=live.pose;moved[9]=30;
 for(unsigned n=0;n<12;++n)std::memcpy(pose.data()+3+n*4,&moved[n],4);
 range.records={{1,coop_world::JournalKind::State,1,0,{1,1,2}},{2,coop_world::JournalKind::State,2,0,health},{3,coop_world::JournalKind::State,2,0,pose}};
 const auto writes=dog.health_writes,body_writes=movement.writes;
 auto no_writes=[&](){CHECK(dog.health_writes==writes && movement.writes==body_writes && item.m_iRemainingUses==3);};
 movement.exists=false;CHECK(!coop_world_apply_tail(test_scope,bytes,range));no_writes();movement.exists=true;
 server_dog.killer=4;CHECK(!coop_world_apply_tail(test_scope,bytes,range));no_writes();server_dog.killer=65535;
 auto invalid=range;invalid.records.back().kind=coop_world::JournalKind::RegistryAdd;
 CHECK(!coop_world_apply_tail(test_scope,bytes,invalid));no_writes();
 invalid=range;invalid.records.back().life=99;CHECK(!coop_world_apply_tail(test_scope,bytes,invalid));no_writes();
 invalid=range;invalid.checkpoint.snapshot_id++;CHECK(!coop_world_apply_tail(test_scope,bytes,invalid));no_writes();
 CHECK(!coop_world_apply_tail({99,1,1},bytes,range));no_writes();
 offline_gate.enabled=false;CHECK(!coop_world_apply_tail(test_scope,bytes,range));no_writes();offline_gate.enabled=true;
 CHECK(coop_world_apply_tail(test_scope,bytes,range));
 CHECK(item.m_iRemainingUses==2 && dog.health==.5f && server_dog.health==.5f);
 CHECK(movement.pos.x==30 && object_dog.matrix.c.x==30 && server_dog.o_Position.x==30);
 CHECK(dog.local_time==0 && dog.m_game_death_time==0);
 // A readback failure is not success; caller must unload, never send applied ACK.
 movement.bad_read=true;CHECK(!coop_world_apply_tail(test_scope,bytes,range));movement.bad_read=false;
 dog.reject_health=true;dog.health=.8f;CHECK(!coop_world_apply_tail(test_scope,bytes,range));dog.reject_health=false;
 // Empty range is still verified against the loaded world.
 range.records.clear();range.head=range.checkpoint.base_sequence;CHECK(coop_world_apply_tail(test_scope,bytes,range));
 CHECK(dog.health==1 && item.m_iRemainingUses==3 && movement.pos.x==20);
 // A live State phase keeps the whole checkpoint, but only mutates its referenced lives.
 coop_world_wire::JournalWindow medicine{baseline.checkpoint,0,2,{
     {1,coop_world::JournalKind::State,1,0,{1,1,2}}, {2,coop_world::JournalKind::State,1,0,{1,1,1}}}};
 coop_world::RootSpawnReplayPlan states;
 coop_world::SelectedReplayFailure state_error;
 CHECK(coop_world::plan_root_spawn_records(baseline,medicine,0,states,state_error));
 CHECK(states.selected.rows.size()==2 && states.selected.state_write_indices==std::vector<size_t>{0});
 auto previous_writes=movement.writes;
 movement.bad_read=true;
 CHECK(coop_world_apply_selected_plan(test_scope,states.selected));
 CHECK(item.m_iRemainingUses==1 && movement.writes==previous_writes);
 shell.bad_read=true;
 CHECK(!coop_world_apply_selected_plan(test_scope,states.selected));
 shell.bad_read=false;movement.bad_read=false;
 // Accumulated windows drive the actual extracted writers, including physics readback.
 coop_world::SelectedWindowReplay stream;CHECK(stream.begin(baseline));
 coop_world::SelectedReplayFailure failure;
 auto writer=[&](const coop_world::SelectedReplayPlan& plan){
     return coop_world_apply_selected_plan(test_scope,plan);
 };
 coop_world_wire::JournalWindow window{baseline.checkpoint,0,2,{{1,coop_world::JournalKind::State,1,0,{1,1,2}},{2,coop_world::JournalKind::State,2,0,health}}};
 CHECK(stream.apply(window,writer,failure));CHECK(item.m_iRemainingUses==2 && dog.health==.5f && stream.applied()==2);
 window.after=2;window.head=3;window.records={{3,coop_world::JournalKind::State,2,0,pose}};
 CHECK(stream.apply(window,writer,failure));
 CHECK(item.m_iRemainingUses==2 && dog.health==.5f && movement.pos.x==30 && stream.applied()==3 && stream.state().checkpoint==baseline.checkpoint);
 window.after=3;window.head=4;window.records={{4,coop_world::JournalKind::State,1,0,{1,1,1}}};movement.bad_read=true;
 CHECK(!stream.apply(window,writer,failure));
 CHECK(stream.failed() && stream.applied()==3 && stream.state().rows[0].uses==2 && failure.error==coop_world::SelectedReplayError::WriterFailed);
 // Runtime may already contain partial writes: no further apply/ACK until unload/reset.
 CHECK(item.m_iRemainingUses==1);movement.bad_read=false;CHECK(!stream.apply(window,writer,failure));
 // Runtime bridge death preflight must finish before any scalar or physics write.
 stream.clear();CHECK(stream.begin(baseline));dog.health=1;dog.local_time=0;dog.m_game_death_time=0;dog_holder.shell=nullptr;movement.exists=true;
 item.m_iRemainingUses=3;server_dog.health=1;
 std::vector<uint8_t> death(18);death[0]=1;death[1]=5;coop_world::selected_put_float(death.data()+2,-1);coop_world_wire::write32(death.data()+6,50);coop_world_wire::put(death.data()+10,60,8);
 window.after=0;window.head=1;window.records={{1,coop_world::JournalKind::State,2,0,death}};
 death_ready=false;CHECK(!stream.apply(window,writer,failure));CHECK(death_calls==0 && dog.health==1 && movement.exists && !dog_holder.shell);
 death_ready=true;stream.clear();CHECK(stream.begin(baseline));CHECK(stream.apply(window,writer,failure));
 CHECK(death_calls==1 && dog.AlreadyDie() && dog.health==-1 && dog.m_game_death_time==60 && !movement.exists && dog_holder.shell==&death_shell);
 CHECK(server_dog.health==-1 && server_dog.m_game_death_time==60 && stream.applied()==1);
 window.after=1;window.head=2;window.records[0].sequence=2;CHECK(stream.apply(window,writer,failure));CHECK(death_calls==1 && stream.applied()==2);
 CHECK(!stream.apply(window,writer,failure));CHECK(death_calls==1);
 // Rejoin after transfer: native load inherited navigation from the owner.
 CSE_ALifeDynamicObject owner_server;owner_server.m_tGraphID=7;owner_server.m_tNodeID=8;
 registry.values[9]=&owner_server;bindings[99]=9;
 server_item.ID_Parent=9;server_item.m_tGraphID=7;server_item.m_tNodeID=8;
 item.corrupt_read=false;mirror=true;offline_gate.enabled=true;materialization_sealed=true;
 coop_world::SelectedBaseline attached;attached.checkpoint=baseline.checkpoint;auto expected=baseline.rows[0];
 expected.parent_life=99;expected.pose={};expected.graph=1;expected.node=2;attached.rows={expected};
 std::vector<uint8_t> attached_bytes;CHECK(coop_world::encode_selected_baseline(attached,attached_bytes));
 CHECK(coop_world_apply_loaded_scalars(test_scope,attached_bytes,true));CHECK(server_item.m_tNodeID==8);
 CHECK(coop_world_apply_loaded_scalars(test_scope,attached_bytes,false));
 CHECK(server_item.m_tGraphID==1&&server_item.m_tNodeID==2&&object_item.location.graph==1&&object_item.location.node==2);
 CHECK(coop_world_apply_loaded_poses(test_scope,attached_bytes,false));
 server_item.m_tNodeID=77;CHECK(!coop_world_apply_loaded_scalars(test_scope,attached_bytes,false)&&server_item.m_tNodeID==77);
 server_item.m_tNodeID=8;attached.rows[0].node=1001;CHECK(coop_world::encode_selected_baseline(attached,attached_bytes));
 CHECK(!coop_world_apply_loaded_scalars(test_scope,attached_bytes,false)&&server_item.m_tNodeID==8);
 std::printf("PASS native initial root pose and tail restore: %u checks\n",checks);
}
