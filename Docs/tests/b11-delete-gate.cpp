#include "coop_snapshot_ids.h"
#include "coop_root_spawn.h"
#include "coop_mirror_audit.h"
#include "coop_offline_schedule_gate.h"
#include <cstdio>
#include <stdexcept>
#include <cstring>
using u16=uint16_t;using u8=uint8_t;
using LPCSTR=const char*;
int xr_strcmp(const char*a,const char*b){return std::strcmp(a,b);}
struct CSE_Abstract;
struct xrClientData {CSE_Abstract* owner=nullptr;};
struct CSE_Abstract {u16 ID=0;std::vector<u16> children;u16 ID_Parent=65535;xrClientData* owner=nullptr;
    CSE_Abstract(u16 id=0,std::vector<u16> items={}):ID(id),children(items){} virtual ~CSE_Abstract()=default;};
struct CSE_ALifeItemBolt: CSE_Abstract {using CSE_Abstract::CSE_Abstract;};
template<class T> T smart_cast(const CSE_Abstract* o){return dynamic_cast<T>(o);}
struct CALifeObjectRegistry {
    std::map<u16,const CSE_Abstract*> entries;std::map<u16,uint32_t> lives;
    const CSE_Abstract* object(u16 id,bool)const{auto it=entries.find(id);return it==entries.end()?nullptr:it->second;}
    bool coop_life_id(u16 id,uint32_t& life)const{auto it=lives.find(id);if(it==lives.end())return false;life=it->second;return true;}
};
coop_world::SnapshotBindings loaded_bindings;
coop_world::OfflineScheduleGate offline_gate;
coop_world::MirrorAudit mirror_audit;
const CALifeObjectRegistry* loaded_registry=nullptr;
struct CGameObject {u16 id; explicit CGameObject(u16 value):id(value){} virtual ~CGameObject()=default; u16 ID()const{return id;} };
struct ObjectList {std::map<u16,CGameObject*> objects; CGameObject* net_Find(u16 id){auto i=objects.find(id);return i==objects.end()?nullptr:i->second;}};
struct LocalLevel {ObjectList Objects;} fixture_level;
LocalLevel* g_pGameLevel=&fixture_level;
LocalLevel& Level(){return fixture_level;}
void coop_world_capture_state_write(const CSE_Abstract*) {} // No active capture in mirror-policy fixture.
void coop_world_capture_local_write(CGameObject*) {}
bool coop_return_pending(u16){return false;}
#include "b11-delete-native.h"
struct Conditions {float hp=1,psy=1,boost=0; void SetHealth(float v){hp=v;} void ChangeHealth(float v){hp+=v;}
    void SetPsyHealth(float v){psy=v;} void ChangePsyHealth(float v){psy+=v;} void set_health_restore_boost(float v){boost=v;}};
struct CEntity: CGameObject {using CGameObject::CGameObject;float direct_hp=1;void SetfHealth(float v){direct_hp=v;}};
struct CEntityAlive: CEntity {using CEntity::CEntity;Conditions cond;Conditions& conditions(){return cond;}};
struct CInventoryItem: CGameObject {using CGameObject::CGameObject;float value=1;float GetCondition(){return value;}void ChangeCondition(float v){value+=v;}};
template<class T> T smart_cast(CGameObject* o){return dynamic_cast<T>(o);}
namespace ScriptStorage {enum {eLuaMessageTypeError};}
struct ScriptEngine {void script_log(int,const char*,...){}};
struct AI {ScriptEngine engine;ScriptEngine& script_engine(){return engine;}} fixture_ai;
AI& ai(){return fixture_ai;}
void clamp(float& v,float lo,float hi){if(v<lo)v=lo;if(v>hi)v=hi;}
using Fvector=int;
unsigned transform_mutations=0;
class CScriptGameObject {CGameObject& wrapped;public:explicit CScriptGameObject(CGameObject& value):wrapped(value){} CGameObject& object(){return wrapped;}
 void SetRemainingUses(u8);void SetNpcPosition(Fvector);void set_visual_name(LPCSTR,bool);void ForceSetPosition(Fvector,bool);void ForceSetRotation(Fvector,bool);void ForceSetAngle(Fvector,bool);
 void SetHealth(float);void ChangeHealth(float);void SetPsyHealth(float);void ChangePsyHealth(float);void SetCondition(float);void set_health_restore_boost(float);void SetHealthEx(float);};
#include "b11-state-setters-native.h"
#pragma warning(push)
#pragma warning(disable:4100)
#include "b11-transform-native.h"
#pragma warning(pop)
unsigned temporary_destroyed=0,spawn_precreate=0,spawn_ids=0,spawn_parents=0;
void F_entity_Destroy(CSE_Abstract*& object){++temporary_destroyed;object=nullptr;}
CSE_Abstract* server_spawn(CSE_Abstract* E,xrClientData* CL,bool bSpawnWithClientsMainEntityAsParent,bool existing=false){
    if(!existing){
#include "b11-server-spawn-native.h"
    }
    ++spawn_precreate;++spawn_ids;++spawn_parents;return E;
}
const CALifeObjectRegistry& objects(){return *loaded_registry;}
unsigned root_allocations=0;
void* root_factory(u16 parent_id,coop_world::RootSpawnPurpose purpose,const char* section){
#include "b11-root-factory-native.h"
    ++root_allocations;return &root_allocations;
}
enum {GE_DIE=300,GE_ASSIGN_KILLER,GE_CHANGE_POS,GE_CHANGE_VISUAL,GE_INSTALL_UPGRADE};
unsigned state_events=0;
void state_event(unsigned type,CSE_Abstract* receiver){
#include "b11-state-event-native.h"
    ++state_events;
}
enum { GE_TRADE_BUY=1,GE_TRADE_SELL,GE_OWNERSHIP_TAKE,GE_OWNERSHIP_TAKE_MP_FORCED,GE_OWNERSHIP_REJECT,GE_LAUNCH_ROCKET };
struct Packet {unsigned r_pos=0;struct {unsigned count=2;unsigned char data[4]{};}B;
    void r_u16(u16& value){if(r_pos>B.count || B.count-r_pos<2)throw std::runtime_error("overread");std::memcpy(&value,&B.data[r_pos],2);r_pos+=2;}
};
struct HitPacket {u16 ids[2]{1,0};unsigned cursor=0;u16 r_u16(){if(cursor>=2)throw std::runtime_error("overread");return ids[cursor++];}};
unsigned hit_callbacks=0,hit_broadcasts=0;
enum {GAME_EVENT_ON_HIT=100,BroadcastCID=0,TRUE=1};
struct game_PlayerState {u16 GameID=0;};
game_PlayerState* get_eid(u16){return nullptr;}
CSE_Abstract* get_entity_from_eid(u16 id){return const_cast<CSE_Abstract*>(loaded_registry->object(id,true));}
bool IsGameTypeSingle(){return true;}
unsigned net_flags(int,int){return 0;}
void OnHit(u16,u16,HitPacket&){++hit_callbacks;}
struct Server {void SendBroadcast(int,HitPacket&,unsigned){++hit_broadcasts;}} fixture_server;
Server* m_server=&fixture_server;
void delayed_hit(HitPacket& tNetPacket){switch(GAME_EVENT_ON_HIT){
#include "b11-delayed-hit-native.h"
}}
struct Game {CSE_Abstract* get_entity_from_eid(u16 id){return const_cast<CSE_Abstract*>(loaded_registry->object(id,true));}} fixture_game;
Game* game=&fixture_game;
unsigned reached_on_event=0;
void CopyMemory(void* to,const void* from,size_t size){std::memcpy(to,from,size);}
enum {GE_TRANSFER_AMMO=200};
unsigned ammo_callbacks=0,ammo_broadcasts=0,ammo_deletes=0;
xrClientData* ID_to_client(int){return nullptr;}
void SendBroadcast(int,Packet&,unsigned){++ammo_broadcasts;}
void entity_Destroy(CSE_Abstract*& object){++ammo_deletes;object=nullptr;}
#define R_ASSERT(v) if(!(v))throw std::runtime_error("assert")
void transfer_ammo(CSE_Abstract* receiver,Packet& P,bool preflight=true,u16 type=GE_TRANSFER_AMMO){
    const int sender=0;const unsigned MODE=0;
    if(preflight){
#include "b11-ammo-preflight-native.h"
    }
    ++ammo_callbacks;
    switch(type){
#include "b11-ammo-transfer-native.h"
    }
}
bool coop_request_drop(u16,u16){return false;}
bool coop_mirror_common_inventory(u16){return false;}
void dispatch(u16 type,Packet& P,u16 destination=0){
#include "b11-ownership-event-native.h"
    ++reached_on_event;
}
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main(){try {
    using namespace coop_world;
    CSE_Abstract actor{0,{}},common{1,{}},personal{2,{}},newobject{1,{}};
    CALifeObjectRegistry r;r.entries={{u16(0),&actor},{u16(1),&common},{u16(2),&personal}};
    r.lives={{u16(0),10u},{u16(1),11u},{u16(2),12u}};loaded_registry=&r;
    check(loaded_bindings.begin(Scope{1,2,3},{{0,65535,100,ObjectDomain::Actor,"actor"},
        {1,65535,101,ObjectDomain::CommonItem,"item"},{2,0,102,ObjectDomain::Personal,"kit"}}),"begin");
    check(loaded_bindings.observe(1,65535,"item",11),"observe common");
    check(!coop_world_block_delete(&common,nullptr),"standalone blocked");
    check(coop_world_population_allowed(),"standalone population blocked");
    check(offline_gate.prepare()&&offline_gate.attach(&r)&&mirror_audit.prepare()&&mirror_audit.attach(&r),"attach");
    check(coop_world_block_delete(&common,nullptr),"observed life unprotected during partial load");
    check(coop_world_block_hit(&common),"partial-load common target vulnerable");
    check(coop_world_block_state(&common),"partial-load common state unprotected");
    check(!coop_world_population_allowed(),"mirror population allowed");
    using Purpose=RootSpawnPurpose;
    check(!root_factory(65535,Purpose::World,"npc")&&!root_factory(65535,Purpose::World,"inv_backpack"),"unmarked root allowed");
    check(!root_factory(65535,Purpose::PersonalContainer,"npc")&&!root_factory(65535,static_cast<Purpose>(99),"hidden_box"),"invalid root purpose/section allowed");
    check(root_allocations==0,"root denial reached allocation");
    check(root_factory(65535,Purpose::PersonalContainer,"hidden_box")&&root_factory(65535,Purpose::PersonalContainer,"inv_backpack"),"explicit private root blocked");
    check(!root_factory(65535,Purpose::World,"npc")&&root_allocations==2,"permission leaked to nested/unrelated root");
    check(root_factory(0,Purpose::World,"kit"),"attached kit blocked by root guard");
    check(loaded_bindings.observe(0,65535,"actor",10)&&loaded_bindings.observe(2,0,"kit",12),"observe personal");
    check(!coop_world_block_delete(&personal,nullptr),"kit blocked");
    check(coop_world_block_ownership(&common),"common ownership allowed");
    check(!coop_world_block_ownership(&personal),"personal ownership blocked");
    check(!coop_world_block_hit(&actor)&&!coop_world_block_hit(&personal),"personal damage blocked");
    CGameObject local_common{1},local_actor{0},stale{1};
    fixture_level.Objects.objects={{u16(1),&local_common},{u16(0),&local_actor}};
    check(coop_world_block_state(&common),"direct common state allowed");
    check(coop_world_is_mirror_object(1)&&!coop_world_is_mirror_object(0)&&!coop_world_is_mirror_object(2),"binder classification");
    check(coop_world_block_local_state(&local_common),"runtime common state allowed");
    check(!coop_world_block_local_state(&local_actor),"actor direct state blocked");
    check(!coop_world_block_local_state(&stale),"stale runtime borrowed identity");
    for(unsigned type=GE_DIE;type<=GE_INSTALL_UPGRADE;++type)state_event(type,&common);
    check(state_events==0,"common death reached receiver callback");
    state_event(GE_DIE,&actor);state_event(GE_ASSIGN_KILLER,&personal);state_event(999,&common);
    check(state_events==3,"personal or unrelated event blocked");
    CEntityAlive common_mob(1),actor_mob(0); CInventoryItem common_item(1),kit_item(2);
    fixture_level.Objects.objects[1]=&common_mob;fixture_level.Objects.objects[0]=&actor_mob;
    CScriptGameObject common_script(common_mob),actor_script(actor_mob);
    auto transform=[](CScriptGameObject& script){script.SetNpcPosition(1);script.set_visual_name("model",true);script.ForceSetPosition(1,true);script.ForceSetRotation(1,true);script.ForceSetAngle(1,true);script.SetRemainingUses(1);};
    transform(common_script);check(transform_mutations==0,"common transform reached mutation boundary");
    transform(actor_script);check(transform_mutations==6,"actor transform blocked");
    for(auto* script:{&common_script,&actor_script}) {
        script->SetHealth(0.5f);script->ChangeHealth(-0.25f);script->SetPsyHealth(0.5f);script->ChangePsyHealth(-0.25f);
        script->SetHealthEx(-1);script->set_health_restore_boost(0.25f);
    }
    check(common_mob.cond.hp==1&&common_mob.cond.psy==1&&common_mob.direct_hp==1&&common_mob.cond.boost==0,"native setters changed common state");
    check(actor_mob.cond.hp==0.25f&&actor_mob.cond.psy==0.25f&&actor_mob.direct_hp==-0.01f&&actor_mob.cond.boost==0.25f,"native setters broke actor state");
    fixture_level.Objects.objects[1]=&common_item;fixture_level.Objects.objects[2]=&kit_item;
    CScriptGameObject ci(common_item),ki(kit_item);ci.SetCondition(0.5f);ki.SetCondition(0.5f);
    check(common_item.value==1&&kit_item.value==0.5f,"native item condition policy failed");
    fixture_level.Objects.objects[1]=&local_common;fixture_level.Objects.objects[0]=&local_actor;
    CSE_Abstract fresh;fresh.ID_Parent=1; CSE_ALifeItemBolt bolt;bolt.ID_Parent=1;
    check(server_spawn(&fresh,nullptr,false)==nullptr&&temporary_destroyed==1&&spawn_precreate==0&&spawn_ids==0&&spawn_parents==0,"fresh common spawn reached side effects");
    check(server_spawn(&bolt,nullptr,false)==&bolt,"runtime bolt blocked");
    check(server_spawn(&fresh,nullptr,false,true)==&fresh,"existing materialization blocked");
    fresh.ID_Parent=2;check(server_spawn(&fresh,nullptr,false)==&fresh,"personal fresh spawn blocked");
    personal.ID_Parent=1;check(server_spawn(&fresh,nullptr,false)==nullptr,"indirect common owner escaped server gate");personal.ID_Parent=65535;
    xrClientData forced_common;forced_common.owner=&common;fresh.ID_Parent=0;
    check(server_spawn(&fresh,&forced_common,true)==nullptr,"forced parent bypassed common guard");
    xrClientData forced_actor;forced_actor.owner=&actor;fresh.ID_Parent=1;
    check(server_spawn(&fresh,&forced_actor,true)==&fresh,"encoded parent overrode effective actor parent");
    fresh.ID_Parent=65535;check(server_spawn(&fresh,nullptr,false)==nullptr,"fresh root escaped server gate");
    bolt.ID_Parent=65535;check(server_spawn(&bolt,nullptr,false)==nullptr,"root bolt borrowed attached exception");bolt.ID_Parent=1;
    check(server_spawn(&fresh,nullptr,false,true)==&fresh,"existing root materialization blocked");
    Packet ammo;ammo.B.data[0]=1;transfer_ammo(&actor,ammo);
    check(ammo_callbacks==0&&ammo_broadcasts==0&&ammo_deletes==0&&ammo.r_pos==0,"common source transferred");
    ammo.B.data[0]=2;transfer_ammo(&common,ammo);
    check(ammo_callbacks==0&&ammo_deletes==0,"common receiver modified");
    transfer_ammo(&actor,ammo);check(ammo_callbacks==1&&ammo_broadcasts==1&&ammo_deletes==1,"personal transfer changed");
    ammo.r_pos=0;ammo.B.data[0]=1;transfer_ammo(&actor,ammo,false);
    check(ammo_callbacks==2&&ammo_broadcasts==1&&ammo_deletes==1,"dispatch recheck failed");
    ammo.r_pos=0;ammo.B.count=1;transfer_ammo(&actor,ammo);check(ammo_callbacks==2,"short ammo event reached callback");
    HitPacket queued;delayed_hit(queued);
    check(hit_callbacks==0&&hit_broadcasts==0&&queued.cursor==1,"queued common hit escaped to callback/broadcast");
    queued.ids[0]=0;queued.cursor=0;delayed_hit(queued);
    check(hit_callbacks==1&&hit_broadcasts==1&&queued.cursor==2,"personal delayed hit changed");
    personal.ID_Parent=0;
    check(coop_world_block_attached_spawn(r,1),"common owner spawn allowed");
    check(!coop_world_block_attached_spawn(r,0)&&!coop_world_block_attached_spawn(r,2),"personal owner spawn blocked");
    check(!coop_world_block_attached_spawn(r,65535),"root spawn scope changed");
    personal.ID_Parent=1;check(coop_world_block_attached_spawn(r,2),"indirect common owner escaped");personal.ID_Parent=0;
    for(u16 type=1;type<=6;++type){
        Packet p;p.r_pos=1;p.B.count=3;p.B.data[1]=1;
        auto before=reached_on_event;dispatch(type,p);
        check(reached_on_event==before&&p.r_pos==1,"common event or cursor leaked");
        p.B.data[1]=2;dispatch(type,p);
        check(reached_on_event==before+1&&p.r_pos==1,"personal event changed");
        p.B.count=2;dispatch(type,p);check(reached_on_event==before+1,"truncated event reached callback");
        p.r_pos=99;dispatch(type,p);check(reached_on_event==before+1,"invalid cursor reached callback");
    }
    Packet other;dispatch(99,other);check(reached_on_event==7,"unrelated event blocked");
    ObjectDomain d=ObjectDomain::Invalid;
    check(loaded_bindings.life_domain(1,11,d)&&d==ObjectDomain::CommonItem,"immutable domain");
    bool online=false;check(!loaded_bindings.switch_target(1,0,11,d,online),"changed parent fixture");
    common.ID_Parent=0;check(coop_world_block_hit(&common),"ownership change allowed common damage");common.ID_Parent=65535;
    actor.children={2,1};check(coop_world_block_delete(&actor,nullptr),"common descendant not preflighted");
    check(coop_world_block_ownership(&actor),"protected descendant moved through container");
    check(!coop_world_block_hit(&actor),"common inventory grants actor invulnerability");
    check(!coop_world_block_state(&actor),"common inventory blocks actor state");
    actor.children={2};check(!coop_world_block_delete(&actor,nullptr),"personal subtree blocked");
    actor.children={0};check(coop_world_block_delete(&actor,nullptr),"cyclic subtree accepted");actor.children={2};
    check(!coop_world_block_delete(&newobject,nullptr),"provisional ID alias blocked");
    check(!coop_world_block_hit(&newobject),"provisional target borrowed protected life");
    r.entries[1]=&newobject;r.lives[1]=13;
    check(!coop_world_block_delete(&newobject,nullptr),"new life inherits old prohibition");
    check(!coop_world_block_ownership(&newobject),"new life inherits ownership prohibition");
    check(!coop_world_block_hit(&newobject),"new target life inherits hit prohibition");
    check(!coop_world_block_state(&newobject)&&!coop_world_block_local_state(&local_common),"new life inherited direct state protection");
    check(!coop_world_is_mirror_object(1),"binder borrowed old life");
    check(!coop_world_block_server_spawn(&fresh,1),"new parent life inherited spawn protection");
    check(!coop_world_block_ammo_transfer(&actor,&newobject),"new ammo life inherited protection");
    check(!coop_world_block_attached_spawn(r,1),"new owner life inherits spawn prohibition");
    r.entries[1]=&common;r.lives[1]=11;
    offline_gate.cancel_pending();check(coop_world_block_delete(&common,nullptr),"transport cancel reopened active bindings");
    loaded_bindings.clear();check(!coop_world_block_delete(&common,nullptr),"world cleanup blocked");
    check(!coop_world_population_allowed(),"population reopened before registry unload");
    check(coop_world_block_server_spawn(&fresh,65535),"server root reopened before unload");
    check(!root_factory(65535,Purpose::World,"npc"),"root factory reopened before registry unload");
    check(!coop_world_block_ownership(&common),"cleanup ownership blocked");
    check(!coop_world_block_hit(&common),"cleanup hit blocked");
    check(!coop_world_block_state(&common)&&!coop_world_block_local_state(&local_common),"cleanup state blocked");
    fixture_level.Objects.objects[1]=&common_mob;transform(common_script);check(transform_mutations==12,"cleanup transform blocked");
    check(!coop_world_block_server_spawn(&fresh,1),"cleanup server spawn blocked");
    check(!coop_world_block_ammo_transfer(&common,&personal),"cleanup ammo transfer blocked");
    check(!coop_world_block_attached_spawn(r,1),"cleanup spawn blocked");
    check(offline_gate.unload(&r),"unload");check(!coop_world_block_delete(&common,nullptr),"solo not restored");
    check(coop_world_population_allowed(),"population not restored after unload");
    check(!coop_world_block_server_spawn(&fresh,65535),"standalone server root blocked");
    check(root_factory(65535,Purpose::World,"npc"),"solo root factory not restored");
    puts("PASS native transform entry prefixes: common refusal before mutation boundary, actor allowance and cleanup; server preflight covers position/visual/upgrade");
    puts("PASS root factory preflight: denial before allocation, explicit native purpose, no ambient permission, personal kit, cleanup and solo");
    puts("PASS fresh server spawn: temporary cleanup before callbacks/ID/parent, runtime bolt, existing materialization, effective parent, personal kit, life reuse and cleanup");
    puts("PASS full native Lua health/psy/boost/condition setters: no common mutation, actor/kit values and health clamp preserved");
    puts("PASS native direct state: runtime identity, life reuse, actor allowance, death preflight and cleanup");
    puts("PASS native deletion guard: partial load, immutable life, ownership subtree preflight, personal kit, ID reuse, cleanup and solo");
    puts("PASS native ownership event preflight: six event types, unchanged cursor, malformed payload, personal allowance and protected container");
    puts("PASS native hit target policy: partial load, personal health despite common inventory, stable identity, new life and cleanup");
    puts("PASS full native delayed hit case: common callback/broadcast stopped, actor path retained");
    puts("PASS native ammo transfer: source/recipient preflight, unchanged cursor, personal transfer, dispatch recheck, malformed payload, new life and cleanup");
}catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}return 0;}

