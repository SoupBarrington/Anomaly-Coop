#include "coop_initial_scalars.h"
#include "coop_initial_pose.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
using u8=uint8_t;using u16=uint16_t;using u32=uint32_t;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL scalar %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
template<class T,class U>T smart_cast(U* p){return dynamic_cast<T>(p);}
template<class... Args>void Msg(const char*,Args...){} void FlushLog(){}
struct Name{const char* value="medkit";const char* operator*()const{return value;}};
struct Vec{float x=0,y=0,z=0;};struct Matrix{Vec i{1,0,0},j{0,1,0},k{0,0,1},c;};
struct CSE_ALifeDynamicObject{virtual ~CSE_ALifeDynamicObject()=default;u16 ID_Parent=65535;bool m_bOnline=true;Name s_name;u32 m_tGraphID=1,m_tNodeID=2;};
struct CSE_ALifeCreatureAbstract:CSE_ALifeDynamicObject{uint64_t m_game_death_time=777;u16 killer=65535;private:float health=-1;public:float get_health()const{return health;}void set_health(float v){CHECK(!(v>0 && killer!=65535));health=v;}u16 get_killer_id()const{return killer;}};
struct CSE_ALifeInventoryItem:CSE_ALifeDynamicObject{float m_fCondition=1;};
struct CEntityAlive{float health=-1;uint64_t m_game_death_time=777;u32 local_time=999;
 unsigned health_writes=0;bool reject_health=false;void SetfHealth(float value){++health_writes;if(!reject_health)health=value;}float GetfHealth()const{return health;}bool AlreadyDie()const{return local_time!=0;}u32 GetLevelDeathTime()const{return local_time;}uint64_t GetGameDeathTime()const{return m_game_death_time;}};
struct CEatableItem{u8 m_iRemainingUses=3,m_iMaxUses=3;float m_fCondition=1;bool corrupt_read=false;
 u8 GetRemainingUses()const{return corrupt_read?u8(200):m_iRemainingUses;}u8 GetMaxUses()const{return m_iMaxUses;}float GetCondition()const{return m_fCondition;}CEatableItem* cast_eatable_item(){return this;}};
struct CGameObject{bool destroyed=false;Name name;Matrix matrix;CEntityAlive* creature=nullptr;CEatableItem* item=nullptr;
 bool getDestroy()const{return destroyed;}const Name& cNameSect()const{return name;}const Matrix& XFORM()const{return matrix;}
 CEntityAlive* cast_entity_alive(){return creature;}CEatableItem* cast_inventory_item(){return item;}};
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
bool coop_world_restore_attached_navigation(const coop_world::Scope&,const coop_world::SelectedState&,bool){return true;}
#include "b12-initial-scalars-native.h"
int main(){
 CHECK(loaded_bindings.begin(test_scope,{{42,65535,1,coop_world::ObjectDomain::CommonItem,"medkit",true},
    {43,65535,2,coop_world::ObjectDomain::CommonCreature,"dog_weak",true}}));
 CHECK(loaded_bindings.observe(42,65535,"medkit",91) && loaded_bindings.observe(43,65535,"dog_weak",92));
 CSE_ALifeInventoryItem server_item;CSE_ALifeCreatureAbstract server_dog;server_dog.s_name.value="dog_weak";
 CEatableItem item;CEntityAlive dog;
 CGameObject object_item,object_dog;object_item.item=&item;object_dog.creature=&dog;object_dog.name.value="dog_weak";
 registry.values={{u16(42),&server_item},{u16(43),&server_dog}};level.Objects.values={{u16(42),&object_item},{u16(43),&object_dog}};bindings={{1u,u16(42)},{2u,u16(43)}};
 coop_world::SelectedState kit;kit.life=1;kit.section=2;kit.graph=1;kit.node=2;kit.max_uses=3;kit.uses=1;kit.condition=.25f;kit.pose[0]=kit.pose[4]=kit.pose[8]=1;
 auto dead=kit;dead.life=2;dead.section=1;dead.uses=dead.max_uses=0;dead.condition=0;dead.health=-1;dead.dead=1;dead.game_death=100;dead.level_death=20;
 coop_world::SelectedBaseline baseline;baseline.checkpoint={test_scope,1,0};baseline.rows={kit,dead};std::vector<uint8_t> bytes;
 CHECK(coop_world::encode_selected_baseline(baseline,bytes));
 auto untouched=[&](){CHECK(item.m_iRemainingUses==3 && item.m_fCondition==1 && server_item.m_fCondition==1 && dog.m_game_death_time==777 && server_dog.m_game_death_time==777);};
 offline_gate.enabled=false;CHECK(!coop_world_apply_loaded_scalars(test_scope,bytes));untouched();offline_gate.enabled=true;
 materialization_sealed=false;CHECK(!coop_world_apply_loaded_scalars(test_scope,bytes));untouched();materialization_sealed=true;
 CHECK(!coop_world_apply_loaded_scalars({2,1,1},bytes));untouched();
 bindings.erase(2);CHECK(!coop_world_apply_loaded_scalars(test_scope,bytes));untouched();bindings[2]=43;
 dog.health=.5f;CHECK(!coop_world_apply_loaded_scalars(test_scope,bytes));untouched();dog.health=-1;
 dog.local_time=0;dog.health=1;dog.m_game_death_time=0;CHECK(!coop_world_apply_loaded_scalars(test_scope,bytes));CHECK(item.m_iRemainingUses==3);dog.local_time=999;dog.health=-1;dog.m_game_death_time=777;
 // Late write-target failure must not modify the first valid item.
 CSE_ALifeDynamicObject wrong_server;wrong_server.s_name.value="dog_weak";registry.values[43]=&wrong_server;
 CHECK(!coop_world_apply_loaded_scalars(test_scope,bytes));untouched();registry.values[43]=&server_dog;
 mirror=false;CHECK(!coop_world_apply_loaded_scalars(test_scope,bytes));untouched();mirror=true;
 const auto saved_pose=object_dog.matrix.c.x;object_dog.matrix.c.x=12;
 CHECK(coop_world_apply_loaded_scalars(test_scope,bytes));
 CHECK(item.m_iRemainingUses==1 && item.m_fCondition==.25f && server_item.m_fCondition==.25f);
 CHECK(dog.m_game_death_time==100 && server_dog.m_game_death_time==100);
 CHECK(dog.local_time==999 && dog.health==-1 && object_dog.matrix.c.x==12 && saved_pose==0);
 CHECK(coop_world_apply_loaded_scalars(test_scope,bytes)); // idempotent, no callbacks
 auto bad=bytes;bad[0]=0;CHECK(!coop_world_apply_loaded_scalars(test_scope,bad));
 item.corrupt_read=true;item.m_fCondition=.9f;
 CHECK(!coop_world_apply_loaded_scalars(test_scope,bytes));
 CHECK(item.m_fCondition==.25f); // write occurred, failed readback must still reject
 item.corrupt_read=false;
 baseline.rows[1].health=1;baseline.rows[1].dead=0;baseline.rows[1].level_death=0;baseline.rows[1].game_death=0;
 dog.health=1;dog.local_time=0;dog.m_game_death_time=0;server_dog.m_game_death_time=0;
 CHECK(coop_world::encode_selected_baseline(baseline,bytes));CHECK(coop_world_apply_loaded_scalars(test_scope,bytes));
 CHECK(dog.health==1 && dog.local_time==0 && dog.m_game_death_time==0);
 // Different positive health restores both runtime/server without death.
 baseline.rows[1].health=.25f;CHECK(coop_world::encode_selected_baseline(baseline,bytes));
 dog.health=.9f;server_dog.set_health(.8f);const auto health_calls=dog.health_writes;
 CHECK(coop_world_apply_loaded_scalars(test_scope,bytes));
 CHECK(dog.health==.25f && server_dog.get_health()==.25f && dog.health_writes==health_calls+1 && dog.local_time==0);
 // Server killer invariant is checked before writing an earlier item.
 server_dog.killer=42;item.m_fCondition=.7f;CHECK(!coop_world_apply_loaded_scalars(test_scope,bytes));CHECK(item.m_fCondition==.7f);server_dog.killer=65535;
 // Broken setter cannot pass verification; session must discard this loaded world.
 dog.health=.9f;dog.reject_health=true;CHECK(!coop_world_apply_loaded_scalars(test_scope,bytes));dog.reject_health=false;
 // A transient nonpositive-but-not-dead object is unsupported, no earlier item write.
 dog.health=0;item.m_fCondition=.7f;CHECK(!coop_world_apply_loaded_scalars(test_scope,bytes));CHECK(item.m_fCondition==.7f);
 // Dead-to-dead health restoration keeps the existing local clock and corpse lifecycle.
 baseline.rows[1].health=-.2f;baseline.rows[1].dead=1;baseline.rows[1].level_death=20;baseline.rows[1].game_death=100;
 dog.health=-1;dog.local_time=999;dog.m_game_death_time=777;CHECK(coop_world::encode_selected_baseline(baseline,bytes));
 CHECK(coop_world_apply_loaded_scalars(test_scope,bytes));CHECK(dog.health==-.2f && server_dog.get_health()==-.2f && dog.local_time==999 && dog.m_game_death_time==100);
 std::printf("PASS native initial scalar restore: %u checks\n",checks);
}
