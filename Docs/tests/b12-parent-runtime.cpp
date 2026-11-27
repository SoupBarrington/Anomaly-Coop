#include "coop_parent_plan.h"
#include "coop_parent_event.h"
#include "coop_inventory_state.h"
#include <cstdio>
#include <cstdlib>
#include <set>
using u16=uint16_t;using u32=uint32_t;
namespace GameGraph{using _GRAPH_ID=uint16_t;}
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL parent runtime %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
#define FALSE false
template<class T,class U>T smart_cast(U* p){return dynamic_cast<T>(p);}
int xr_strcmp(const char* a,const char* b){return std::strcmp(a,b);}
struct Name{const char* value="medkit";const char* operator*()const{return value;}};
struct Vec{float x=0,y=0,z=0;void set(float a,float b,float d){x=a;y=b;z=d;}};
struct Fmatrix{Vec i{1,0,0},j{0,1,0},k{0,0,1},c;void identity(){*this={};}void set(const Fmatrix& m){*this=m;}void getXYZ(Vec& v)const{v={};}};
struct CPhysicsShell{bool active=true,bad=false;unsigned count=1;Fmatrix pose;bool isActive()const{return active;}unsigned get_ElementsNumber()const{return count;}void SetGlTransformDynamic(const Fmatrix& p){pose=p;}void GetGlobalTransformDynamic(Fmatrix* p){*p=pose;if(bad)p->c.x+=1;}};
struct Holder{CPhysicsShell storage;CPhysicsShell* shell=&storage;CPhysicsShell* PPhysicsShell(){return shell;}};
struct Location{u32 g=1,n=2;void game_vertex(u16 v){g=v;}void level_vertex(u32 v){n=v;}};
struct CInventory;
enum{eItemPlaceUndefined,eItemPlaceRuck};
struct Place{int type=eItemPlaceUndefined;};
struct Item{CInventory* m_pInventory=nullptr;Place m_ItemCurrPlace;bool useful=true;unsigned uses=2;unsigned GetMaxUses()const{return 3;}Item* cast_eatable_item(){return this;}bool Useful()const{return useful;}void SetDropManual(bool){}};
struct CGameObject{virtual ~CGameObject()=default;bool destroyed=false;Name name;Holder holder;Location location;Item* item=nullptr;CGameObject* parent=nullptr;Fmatrix pose;int processing=1;unsigned hierarchy_writes=0;
 bool getDestroy()const{return destroyed;}Item* cast_inventory_item(){return item;}const Name& cNameSect()const{return name;}CGameObject* H_Parent(){return parent;}Holder* cast_physics_shell_holder(){return &holder;}Location& ai_location(){return location;}Fmatrix& XFORM(){return pose;}
 bool visible=true,enabled=true;void setVisible(bool v){visible=v;}void setEnabled(bool v){enabled=v;}
 void processing_activate(){++processing;}void processing_deactivate(){--processing;}
 void H_SetParent(CGameObject* p,bool no_shell=false){++hierarchy_writes;CHECK(!p||!parent);parent=p;holder.shell=p||no_shell?nullptr:&holder.storage;if(!p)item->m_ItemCurrPlace.type=eItemPlaceUndefined;}
};
using CInventoryItem=Item;
struct CInventorySlot{Item* m_pIItem=nullptr;};
struct CInventory{std::vector<CInventorySlot> m_slots;
 u16 FirstSlot()const{return 1;}u16 LastSlot()const{return static_cast<u16>(m_slots.size());}
 Item* ItemFromSlot(u16 slot)const{return m_slots.at(slot-1).m_pIItem;}
 std::vector<Item*> m_all,m_ruck,m_belt;unsigned weight=0,invalidated=0,total=0;void CalcTotalWeight(){++weight;total=0;for(auto* item:m_all)total+=item->uses;}void InvalidateState(){++invalidated;}};
struct CInventoryBox:CGameObject{std::vector<u16> m_items;};
struct CInventoryOwner:CGameObject{CInventory inv;CInventory& inventory(){return inv;}};
struct CActor:CInventoryOwner{};
struct Server{u16 ID=5;u16 ID_Parent=65535;u32 m_tGraphID=1,m_tNodeID=2;std::vector<u16> children;Vec o_Position,o_Angle;};
struct Registry{std::map<u16,Server*> values;Server* object(u16 id,bool)const{const auto it=values.find(id);return it==values.end()?nullptr:it->second;}}registry;
const Registry* loaded_registry=&registry;
struct Objects{std::map<u16,CGameObject*> values;CGameObject* net_Find(u16 id){const auto it=values.find(id);return it==values.end()?nullptr:it->second;}};
struct TestLevel{Objects Objects;}test_level;TestLevel& Level(){return test_level;}
coop_world::SnapshotBindings loaded_bindings;coop_world::Scope test_scope{1,2,3};bool mirror=true;
bool coop_world_resolve(const coop_world::Scope& s,u32 life,u16& local){uint32_t expected;return loaded_bindings.candidate(s,life,local,expected);}
bool coop_world_is_mirror_object(u16){return mirror;}
using CSE_ALifeDynamicObject=Server;
struct ItemLevel {
 Server* indexed=nullptr;
 Server* object(u16 id,bool)const{return indexed && indexed->ID==id?indexed:nullptr;}
 void add(Server* item){CHECK(!indexed);indexed=item;}
 void remove(Server* item,bool){CHECK(indexed==item);indexed=nullptr;}
} item_level;
struct CALifeSimulator {
 CALifeSimulator& graph(){return *this;}
 ItemLevel& level(){return item_level;}
};
struct TestAI {CALifeSimulator simulator;const CALifeSimulator& alife(){return simulator;}} test_ai;
TestAI& ai(){return test_ai;}
struct CoopInitialScalarAccess {static void restore(Item& item,const coop_world::SelectedState& state){item.uses=state.uses;}};
bool coop_apply_inventory(CGameObject&,const coop_world::InventoryState&,bool){std::abort();}
bool equipment_stored(CGameObject*,CSE_ALifeDynamicObject*,CInventoryItem*,u16){std::abort();}
bool detach_equipment(CGameObject*,CGameObject*,CInventoryItem*,CSE_ALifeDynamicObject*,u16,bool){std::abort();}
#include "b12-parent-runtime-native.h"
int main(){
 Server kit_server,a_server,b_server;Item item;CGameObject kit;kit.item=&item;CInventoryOwner a,b;
 registry.values={{u16(5),&kit_server},{u16(6),&a_server},{u16(7),&b_server}};test_level.Objects.values={{u16(5),&kit},{u16(6),&a},{u16(7),&b}};
 std::vector<coop_world::SnapshotID> ids={{5,65535,100,coop_world::ObjectDomain::CommonItem,"medkit",true},{6,65535,200,coop_world::ObjectDomain::CommonCreature,"stalker",true},{7,65535,300,coop_world::ObjectDomain::CommonCreature,"stalker",true}};
 CHECK(loaded_bindings.begin(test_scope,ids));for(const auto& id:ids)CHECK(loaded_bindings.observe(id.local,id.parent,id.section.c_str(),id.life+1000));
 coop_world::SelectedParentTransition take;take.sequence=1;take.before.life=100;take.before.section=2;take.before.uses=2;take.before.max_uses=3;take.before.pose[0]=take.before.pose[4]=take.before.pose[8]=1;take.after=take.before;take.after.parent_life=200;take.after.pose={};take.after.graph=4;take.after.node=5;take.after.uses=1;
 CHECK(coop_world_parent_runtime(test_scope,take,false)&&!kit.hierarchy_writes&&a.inv.m_all.empty());
 item.useful=false;CHECK(!coop_world_parent_runtime(test_scope,take,true)&&!kit.hierarchy_writes);item.useful=true;
 a_server.children={5};CHECK(!coop_world_parent_runtime(test_scope,take,true)&&!kit.hierarchy_writes);a_server.children.clear();
 mirror=false;CHECK(!coop_world_parent_runtime(test_scope,take,true)&&!kit.hierarchy_writes);mirror=true;
 CHECK(coop_world_parent_runtime(test_scope,take,true));CHECK(kit.parent==&a&&item.m_pInventory==&a.inv&&a.inv.m_all.size()==1&&a.inv.m_ruck.size()==1&&a_server.children==std::vector<u16>{5});
 CHECK(a.inv.total==1&&item.uses==1);
 CHECK(kit_server.ID_Parent==6&&!kit.holder.shell&&kit.processing==0&&a.inv.weight==1&&a.inv.invalidated==1);
 CHECK(!coop_world_parent_runtime(test_scope,take,true)&&kit.hierarchy_writes==1);
 // Direct common-owner -> common-owner; no transient shell is required.
 auto move=take;move.sequence=2;move.before=take.after;move.after.parent_life=300;
 CHECK(coop_world_parent_runtime(test_scope,move,true));CHECK(a.inv.m_all.empty()&&a.inv.m_ruck.empty()&&a_server.children.empty()&&b.inv.m_all.size()==1&&kit.parent==&b&&kit.processing==0);
 auto drop=move;drop.sequence=3;drop.before=move.after;drop.after.parent_life=0;drop.after.pose=take.before.pose;drop.after.pose[9]=30;drop.after.graph=8;drop.after.node=9;
 b.inv.m_all.push_back(&item);CHECK(!coop_world_parent_runtime(test_scope,drop,true));b.inv.m_all.pop_back();
 item.m_ItemCurrPlace.type=eItemPlaceUndefined;CHECK(!coop_world_parent_runtime(test_scope,drop,true));item.m_ItemCurrPlace.type=eItemPlaceRuck;
 CHECK(coop_world_parent_runtime(test_scope,drop,true));CHECK(!kit.parent&&!item.m_pInventory&&kit.holder.shell&&kit.processing==1&&b_server.children.empty()&&b.inv.m_all.empty());
 CHECK(kit.pose.c.x==30&&kit.holder.shell->pose.c.x==30&&kit_server.m_tGraphID==8&&kit.location.n==9&&kit_server.ID_Parent==65535);
 coop_world::ObjectDomain domain;bool online=false;CHECK(loaded_bindings.switch_target(5,65535,1100,domain,online));
 // Post-write shell mismatch is a failure, never proof for ACK.
 take.before=drop.after;CHECK(coop_world_parent_runtime(test_scope,take,true));drop.before=take.after;kit.holder.storage.bad=true;
 CHECK(!coop_world_parent_runtime(test_scope,drop,true));
 // The server object and binding already have the correct parent on attached birth.
 kit.holder.storage.bad=false;take.after.parent_life=200;
 CHECK(!coop_world_parent_runtime(test_scope,take,true,true) && a.inv.m_all.empty());
 kit_server.ID_Parent=6;
 CHECK(loaded_bindings.reparent(100,0,200));
 CHECK(coop_world_parent_runtime(test_scope,take,true,true));
 CHECK(kit.parent==&a && item.m_pInventory==&a.inv && a_server.children==std::vector<u16>{5} && !item_level.indexed);
 CHECK(!coop_world_parent_runtime(test_scope,take,true,true));
 drop.before=take.after;
 CHECK(coop_world_parent_runtime(test_scope,drop,true) && item_level.indexed==&kit_server && a.inv.m_all.empty());
 // Box membership is an ID in m_items, not a rucksack entry.
 CInventoryBox box;test_level.Objects.values[7]=&box;
 take.before=drop.after;take.after.parent_life=300;
 box.m_items.push_back(5);CHECK(!coop_world_parent_runtime(test_scope,take,true));box.m_items.clear();
 CHECK(coop_world_parent_runtime(test_scope,take,true));
 CHECK(kit.parent==&box && !item.m_pInventory && !kit.visible && !kit.enabled && box.m_items==std::vector<u16>{5});
 drop.before=take.after;box.m_items.push_back(5);
 CHECK(!coop_world_parent_runtime(test_scope,drop,true));box.m_items.pop_back();
 CHECK(coop_world_parent_runtime(test_scope,drop,true) && box.m_items.empty() && b_server.children.empty());
 CHECK(!kit.parent && kit.holder.shell && kit_server.ID_Parent==65535);
 std::printf("PASS native parent runtime: %u checks\n",checks);
}
