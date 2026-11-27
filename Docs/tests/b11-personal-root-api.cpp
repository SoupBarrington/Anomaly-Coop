#include <map>
#include "coop_root_spawn.h"
#include <cstring>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
using u16=uint16_t;using u32=uint32_t;using LPCSTR=const char*;
namespace GameGraph {using _GRAPH_ID=u16;}
struct Fvector {bool valid=true;};bool _valid(const Fvector& p){return p.valid;}
int xr_strcmp(const char*a,const char*b){return std::strcmp(a,b);}
struct Name {const char* text="source_obj";const char* operator*()const{return text;}};
struct CSE_Abstract {u16 ID=0,ID_Parent=65535;Name s_name;u16 m_tGraphID=1;bool common=false;};
struct Registry {std::map<u16,CSE_Abstract*> entries;bool life_available=true;
 CSE_Abstract* object(u16 id,bool)const{auto i=entries.find(id);return i==entries.end()?nullptr:i->second;}
 bool coop_life_id(u16,uint32_t& life)const{life=123;return life_available;}} fixture_registry;
CSE_Abstract source_obj,actor_obj,created_obj;
unsigned spawns=0,releases=0;
struct Graph {CSE_Abstract* actor()const{return &::actor_obj;}};
struct CALifeSimulator {const Registry& objects()const{return fixture_registry;}Graph graph()const{return {};}
 CSE_Abstract* spawn_item(const char*,const Fvector&,u32,GameGraph::_GRAPH_ID,u16,bool,coop_world::RootSpawnPurpose purpose){if(purpose!=coop_world::RootSpawnPurpose::PersonalContainer)throw std::runtime_error("missing native provenance");++spawns;fixture_registry.entries[9]=&created_obj;return &created_obj;}
 void release(CSE_Abstract*){++releases;fixture_registry.entries.erase(9);}} simulator;
struct Vertex {unsigned value;unsigned level_id()const{return value;}};
struct GameMap {Vertex here{1},other{2};bool valid_vertex_id(u32 id)const{return id==1||id==2;}const Vertex* vertex(u32 id)const{return id==1?&here:&other;}};
struct AI {const CALifeSimulator* get_alife()const{return &simulator;}const CALifeSimulator& alife()const{return simulator;}GameMap map;const GameMap& game_graph()const{return map;}} fixture_ai;
AI& ai(){return fixture_ai;}
struct RuntimeActor {u16 ID()const{return 0;}} runtime_actor;
RuntimeActor* Actor(){return &runtime_actor;}
struct Settings {const char* kind="i_backpack";const char* binding="bind_container.bind";
 bool line_exist(const char*,const char*){return true;}const char* r_string(const char*,const char* key){return std::strcmp(key,"kind")==0?kind:binding;}} settings;
Settings* pSettings=&settings;
struct Gate {bool enabled=true;bool active(){return enabled;}} offline_gate;
struct Bindings {bool ready=true;bool complete(){return ready;}} loaded_bindings;
const Registry* loaded_registry=&fixture_registry;std::map<u16,uint32_t> personal_roots;
bool coop_world_protected_subtree(const CSE_Abstract* obj,const Registry*){return obj->common;}
void Msg(const char*,...){}
#include "b11-personal-root-api-native.h"
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main(){try {
 source_obj.ID=5;source_obj.ID_Parent=0;created_obj.ID=9;fixture_registry.entries[5]=&source_obj;fixture_registry.entries[0]=&actor_obj;
 auto request=[](const char* section="inv_backpack",u32 vertex=1){return coop_world_create_personal_container(5,section,Fvector{},7,vertex);};
 check(!request("npc"),"arbitrary section allowed");source_obj.ID_Parent=42;check(!request(),"foreign source_obj allowed");source_obj.ID_Parent=0;
 source_obj.common=true;check(!request(),"common source_obj borrowed permission");source_obj.common=false;
 settings.kind="weapon";check(!request(),"wrong source_obj kind");settings.kind="i_backpack";
 settings.binding="other";check(!request("hidden_box"),"wrong container binder");settings.binding="bind_container.bind";
 check(!request("inv_backpack",2)&&!request("inv_backpack",65536),"foreign/overflow graph accepted");
 loaded_bindings.ready=false;check(!request(),"partial bootstrap allowed");loaded_bindings.ready=true;
 loaded_registry=nullptr;check(!request(),"foreign fixture_registry allowed");loaded_registry=&fixture_registry;
 check(spawns==0&&personal_roots.empty(),"rejected request touched factory/permissions");
 check(request()==&created_obj&&personal_roots[9]==123,"backpack permission missing");personal_roots.clear();
 check(request("hidden_box")==&created_obj&&personal_roots[9]==123,"hidden box permission missing");personal_roots.clear();
 fixture_registry.life_available=false;check(!request()&&releases==1&&personal_roots.empty(),"failed registration leaked object/permission");
 fixture_registry.life_available=true;offline_gate.enabled=false;check(request()==&created_obj&&personal_roots.empty(),"standalone path changed");
 puts("PASS full personal-root API: ownership, source_obj type, target/map checks, bootstrap, creation/life binding, failure cleanup and standalone");
 }catch(const std::exception&e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}return 0;}
