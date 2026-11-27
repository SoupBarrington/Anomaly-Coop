#include "coop_spawn_replay.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
using u16=uint16_t;using u32=uint32_t;
constexpr bool TRUE=true,FALSE=false;
struct CSE_Abstract {virtual ~CSE_Abstract()=default;};
struct Name {const char* value="medkit";const char* operator*()const{return value;}};
struct CSE_ALifeDynamicObject:CSE_Abstract {
 bool m_bOnline=true,m_bALifeControl=true;u16 ID_Parent=65535;std::vector<u16> children;Name s_name;
 u32 m_story_id=u32(-1),m_spawn_story_id=u32(-1);bool used_ai_locations()const{return true;}
} fixture_server,fixture_owner_server;
enum {eItemPlaceRuck=1};
struct CInventory;
struct CInventoryItem {
 CInventory* m_pInventory=nullptr;struct {int type=eItemPlaceRuck;} m_ItemCurrPlace;
 CInventoryItem* cast_eatable_item(){return this;}
} fixture_item,sibling;
struct CInventorySlot {CInventoryItem* m_pIItem=nullptr;};
struct CInventory {
 std::vector<CInventoryItem*> m_all,m_ruck,m_belt;std::vector<CInventorySlot> m_slots;
 u16 FirstSlot()const{return 1;}u16 LastSlot()const{return static_cast<u16>(m_slots.size());}
 CInventoryItem* ItemFromSlot(u16 slot)const{return m_slots.at(slot-1).m_pIItem;}
 unsigned updates=0;
 void CalcTotalWeight(){++updates;}void InvalidateState(){}
 CInventoryItem* get_object_by_id(u16 id){return id==50 && std::find(m_all.begin(),m_all.end(),&fixture_item)!=m_all.end()?&fixture_item:nullptr;}
};
struct CGameObject {
 virtual ~CGameObject()=default; bool destroyed=false,visible=true,enabled=true;CGameObject* parent=nullptr;
 bool getDestroy()const{return destroyed;}CGameObject* H_Parent()const{return parent;}void setDestroy(bool value){destroyed=value;}
 void processing_activate(){}void H_SetParent(CGameObject* p,bool no_shell){if(!no_shell)std::abort();parent=p;}
 CInventoryItem* cast_inventory_item(){return &fixture_item;}Name cNameSect()const{return {};}
 CGameObject* cast_physics_shell_holder(){return this;}void* PPhysicsShell(){return nullptr;}
 void setVisible(bool value){visible=value;}void setEnabled(bool value){enabled=value;}
} fixture_runtime;
struct CInventoryBox:CGameObject{std::vector<u16> m_items;};
struct CInventoryOwner:CGameObject{CInventory inv;CInventory& inventory(){return inv;}} fixture_owner;
struct CActor:CInventoryOwner{};
struct CALifeObjectRegistry {
 CSE_ALifeDynamicObject* value=&fixture_server;u32 life=900;
 CSE_ALifeDynamicObject* object(u16 id,bool)const{return id==60?&fixture_owner_server:value;}
 u32 owner_life=901;bool coop_life_id(u16 id,u32& out)const{out=id==60?owner_life:life;return id==60||value!=nullptr;}
 void remove(u16){value=nullptr;}
} registry;
struct Server {CSE_Abstract* value=&fixture_server;unsigned destroyed=0;CSE_Abstract* ID_to_entity(u16 id){return id==60?&fixture_owner_server:value;}
 void entity_Destroy(CSE_Abstract*&){value=nullptr;++destroyed;}} netserver;
struct Objects {CGameObject* value=&fixture_runtime;CGameObject* net_Find(u16 id){return id==60?&fixture_owner:value;}};
struct LevelType {struct Objects Objects;struct Server* Server=&netserver;} level_instance;
LevelType& Level(){return level_instance;}void* g_pGameLevel=&level_instance;
struct LevelRegistry {CSE_ALifeDynamicObject* indexed=&fixture_server;unsigned removed=0;CSE_ALifeDynamicObject* object(u16,bool){return indexed;}void remove(CSE_ALifeDynamicObject*,bool){indexed=nullptr;++removed;}} graph_level;
struct Graph {LevelRegistry& level(){return graph_level;}} graph;
struct CALifeSimulator {Graph& graph(){return ::graph;} const CALifeObjectRegistry& objects()const{return registry;}} simulator;
struct AI {CALifeSimulator* get_alife(){return &simulator;}const CALifeSimulator& alife(){return simulator;}} ai_instance;
AI& ai(){return ai_instance;}
template<class T,class U>T smart_cast(U* value){return dynamic_cast<T>(value);}
int xr_strcmp(const char* a,const char* b){return std::strcmp(a,b);}
void Msg(const char*,...){}void FlushLog(){}
const CALifeObjectRegistry* loaded_registry=&registry;
coop_world::SnapshotBindings loaded_bindings;
struct Gate {bool allowed(const CALifeObjectRegistry*)const{return false;}} offline_gate;
bool bound=true;bool coop_world_is_bound_mirror_entity(const CSE_Abstract*){return bound;}
bool coop_world_resolve(const coop_world::Scope& s,u32 life,u16& local){
 return loaded_bindings.resolve(s,life,[](u16 id,u32& current){return registry.coop_life_id(id,current);},local);
}
struct CoopRootRemoval {u16 local;u32 host_life,local_life;CSE_ALifeDynamicObject* server;u32 owner_life;bool actor_pickup;bool offline=false;bool ground_item=false;};
std::vector<CoopRootRemoval> mirror_root_removals;coop_world::Scope mirror_removal_scope;
static void coop_refresh_loot(u16) {}
bool coop_world_release_squad_member(CSE_ALifeDynamicObject*,bool){return true;}
bool coop_world_finish_offline(CSE_ALifeDynamicObject* object){
 if(object!=registry.value || object!=netserver.value)return false;
 object->m_bOnline=false;netserver.value=nullptr;return true;
}
struct {struct {u32 life=0;} event;} mirror_stalker_exit;
int finish_stalker_exit(const coop_world::Scope&){std::abort();}
struct {void* object=nullptr;} mirror_retirement;
int finish_bound_retirement(const coop_world::Scope&){std::abort();}
#include "b12-root-removal-native.h"
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL root removal %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
int main(){
 const coop_world::Scope scope{1,2,3};coop_world::SelectedState state;state.life=100;state.section=2;
 auto reset=[&](){mirror_root_removals.clear();fixture_server=CSE_ALifeDynamicObject{};registry.value=&fixture_server;registry.life=900;fixture_runtime.destroyed=false;level_instance.Objects.value=&fixture_runtime;netserver.value=&fixture_server;netserver.destroyed=0;graph_level={};bound=true;fixture_runtime={};fixture_owner={};fixture_item={};fixture_owner_server={};registry.owner_life=901;
 loaded_bindings.clear();CHECK(loaded_bindings.begin(scope,{{50,65535,100,coop_world::ObjectDomain::CommonItem,"medkit",true}}));CHECK(loaded_bindings.observe(50,65535,"medkit",900));};
 reset();CHECK(coop_world_queue_root_removals(scope,{state},true)&&!fixture_runtime.destroyed&&mirror_root_removals.empty());
 CHECK(coop_world_queue_root_removals(scope,{state},false)&&fixture_runtime.destroyed);
 CHECK(coop_world_finish_root_removals(scope)==0&&netserver.destroyed==0);
 level_instance.Objects.value=nullptr;CHECK(coop_world_finish_root_removals(scope)==1&&netserver.destroyed==1&&graph_level.removed==1&&!registry.value&&mirror_root_removals.empty());
 CHECK(coop_world_finish_root_removals(scope)==1&&netserver.destroyed==1);
 reset();CHECK(coop_world_queue_root_removals(scope,{state},false,{},true) && coop_world_finish_root_removals(scope)==0);
 level_instance.Objects.value=nullptr;CHECK(coop_world_finish_root_removals(scope)==1 && registry.value==&fixture_server &&
     !fixture_server.m_bOnline && netserver.destroyed==0);
 reset();bound=false;CHECK(!coop_world_queue_root_removals(scope,{state},false)&&!fixture_runtime.destroyed);bound=true;
 CHECK(coop_world_queue_root_removals(scope,{state},false));registry.life=901;CHECK(coop_world_finish_root_removals(scope)==-1&&netserver.destroyed==0);
 reset();fixture_server.children={7};CHECK(!coop_world_queue_root_removals(scope,{state},false)&&!fixture_runtime.destroyed);
 reset();state.section=1;fixture_server.s_name.value="dog_weak";loaded_bindings.clear();
 CHECK(loaded_bindings.begin(scope,{{50,65535,100,coop_world::ObjectDomain::CommonCreature,"dog_weak",true}}));
 CHECK(loaded_bindings.observe(50,65535,"dog_weak",900));
 CHECK(coop_world_queue_root_removals(scope,{state},false)&&coop_world_finish_root_removals(scope)==0);
 level_instance.Objects.value=nullptr;CHECK(coop_world_finish_root_removals(scope)==1&&netserver.destroyed==1&&!registry.value);
 reset();state.section=1;fixture_server.s_name.value="dog_normal_white";loaded_bindings.clear();
 CHECK(loaded_bindings.begin(scope,{{50,65535,100,coop_world::ObjectDomain::CommonCreature,"dog_normal_white",true}}));
 CHECK(loaded_bindings.observe(50,65535,"dog_normal_white",900));
 CHECK(coop_world_queue_root_removals(scope,{state},true,{},true)&&!fixture_runtime.destroyed);
 CHECK(coop_world_queue_root_removals(scope,{state},false,{},true)&&coop_world_finish_root_removals(scope)==0);
 level_instance.Objects.value=nullptr;CHECK(coop_world_finish_root_removals(scope)==1&&netserver.destroyed==0);
 CHECK(registry.value==&fixture_server&&!fixture_server.m_bOnline&&!netserver.value&&registry.life==900);
 CHECK(!loaded_bindings.set_creature_online(scope,50,100,901,true));
 CHECK(loaded_bindings.set_creature_online(scope,50,100,900,true));
 CHECK(!loaded_bindings.set_creature_online(scope,50,100,900,true));
 auto attached=[&](){
     reset();state.section=2;state.parent_life=200;graph_level.indexed=nullptr;
     loaded_bindings.clear();CHECK(loaded_bindings.begin(scope,{{50,60,100,coop_world::ObjectDomain::CommonItem,"medkit",true},{60,65535,200,coop_world::ObjectDomain::CommonCreature,"stalker",true}}));
     CHECK(loaded_bindings.observe(50,60,"medkit",900)&&loaded_bindings.observe(60,65535,"stalker",901));
     fixture_server.ID_Parent=60;fixture_owner_server.children={50,77};
     fixture_runtime.parent=&fixture_owner;fixture_item.m_pInventory=&fixture_owner.inv;
     fixture_owner.inv.m_all=fixture_owner.inv.m_ruck={&fixture_item,&sibling};
 };
 attached();CHECK(coop_world_queue_root_removals(scope,{state},true)&&fixture_owner.inv.m_all.size()==2&&!fixture_runtime.destroyed);
 fixture_owner.inv.m_ruck.push_back(&fixture_item);
 CHECK(!coop_world_queue_root_removals(scope,{state},false)&&!fixture_runtime.destroyed);
 fixture_owner.inv.m_ruck.pop_back();fixture_owner.inv.m_slots.push_back({&fixture_item});
 CHECK(!coop_world_queue_root_removals(scope,{state},false)&&fixture_owner_server.children.size()==2);fixture_owner.inv.m_slots.clear();
 registry.owner_life=902;CHECK(!coop_world_queue_root_removals(scope,{state},false));registry.owner_life=901;
 CHECK(coop_world_queue_root_removals(scope,{state},false)&&fixture_runtime.destroyed&&!fixture_runtime.visible);
 CHECK(!fixture_item.m_pInventory&&!fixture_runtime.parent&&fixture_server.ID_Parent==65535);
 CHECK(fixture_owner.inv.m_all==std::vector<CInventoryItem*>{&sibling}&&fixture_owner.inv.m_ruck==fixture_owner.inv.m_all&&fixture_owner.inv.updates==1);
 CHECK(fixture_owner_server.children==std::vector<u16>{77}&&coop_world_finish_root_removals(scope)==0);
 level_instance.Objects.value=nullptr;CHECK(coop_world_finish_root_removals(scope)==1&&!registry.value&&graph_level.removed==0&&netserver.destroyed==1);
 u16 id=0;u32 generation=0;CHECK(!loaded_bindings.candidate(scope,100,id,generation)&&loaded_bindings.candidate(scope,200,id,generation));
 attached();CHECK(coop_world_queue_root_removals(scope,{state},false));registry.owner_life=902;
 CHECK(coop_world_finish_root_removals(scope)==-1&&!netserver.destroyed);
 std::printf("PASS native deferred root removal: %u checks\n",checks);
}
