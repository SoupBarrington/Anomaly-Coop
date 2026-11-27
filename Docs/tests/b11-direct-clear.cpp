#include <map>
#include <vector>
#include <set>
#include <string>
#include <algorithm>
#include <stdexcept>
#include <cstdio>
using u16=unsigned short;using u32=unsigned;
struct CSE_Abstract{u16 ID=0,ID_Parent=65535;std::vector<u16> children;std::string s_name="fixture";bool protected_life=false,m_bOnline=true;};
using xrS_entities=std::map<u16,CSE_Abstract*>;
xrS_entities fixture_entities;
unsigned mutations=0,broadcasts=0,steps=0,clear_rejects=0;
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Registry;
bool coop_world_block_delete(const CSE_Abstract* object,const Registry* =nullptr){
    if(!object)return false;
    if(object->protected_life)return true;
    for(auto id:object->children)if(coop_world_block_delete(fixture_entities.at(id)))return true;
    return false;
}
bool coop_world_block_ownership(const CSE_Abstract* o){return coop_world_block_delete(o);}
struct NET_Packet{void w_begin(int){}void w_u32(u32){}void w_u16(u16){}void w_u8(int){}};
struct {u32 dwTimeGlobal=1000;}Device;
enum{NET_Latency=1,M_EVENT=1,GE_DESTROY=2,GE_OWNERSHIP_REJECT=3,TRUE=1,BroadcastCID=0};
u32 net_flags(int,int){return 0;}
void Msg(const char*,...){}
#define R_ASSERT(v) check((v),"native assert")
#define R_ASSERT2(v,m) check((v),"native assert")
struct Game{CSE_Abstract* get_entity_from_eid(u16 id){auto i=fixture_entities.find(id);return i==fixture_entities.end()?nullptr:i->second;}} fixture_game;
struct xrServer{
    xrS_entities& entities=fixture_entities;Game* game=&fixture_game;
    void Perform_destroy(CSE_Abstract*,u32,bool=false);
    void Perform_reject(CSE_Abstract*,CSE_Abstract*,int,bool=false);
    void SLS_Clear();
    bool Process_event_reject(NET_Packet&,int,u32,u16 id_parent,u16 id_entity,bool,bool clear_world,bool destroying){
        check(destroying,"runtime retirement masqueraded as a ground ownership transfer");
        auto* e_entity=game->get_entity_from_eid(id_entity);
#include "b11-clear-reject-native.h"
        auto* parent=game->get_entity_from_eid(id_parent);check(parent&&e_entity,"missing reject object");
        if(clear_world)++clear_rejects;
        auto& c=parent->children;c.erase(std::remove(c.begin(),c.end(),id_entity),c.end());
        e_entity->ID_Parent=65535;++mutations;return true;
    }
    void entity_Destroy(CSE_Abstract*& object){check(++steps<30,"clear loop did not terminate");entities.erase(object->ID);++mutations;}
    void SendBroadcast(int,NET_Packet&,u32){++broadcasts;}
};
#include "b11-direct-clear-native.h"
struct Registry{CSE_Abstract* object(u16 id,bool){auto i=fixture_entities.find(id);return i==fixture_entities.end()?nullptr:i->second;}} registry;
struct ALife{Registry& objects(){return registry;}} alife;
struct AI{ALife& alife(){return ::alife;}} ai_state;
AI& ai(){return ai_state;}
struct CSE_ALifeDynamicObject:CSE_Abstract{void switch_offline();};
struct CSE_ALifeGroupAbstract:CSE_Abstract{std::vector<u16> m_tpMembers;CSE_Abstract* base(){return this;}void switch_offline();};
struct CSE_ALifeOnlineOfflineGroup:CSE_ALifeDynamicObject{std::map<u16,CSE_ALifeDynamicObject*> m_members;void switch_offline();};
struct CALifeSwitchManager{Registry& objects(){return registry;}void remove_online(CSE_ALifeDynamicObject*,bool);};
#include "b11-offline-preflight-native.h"
int main(){try{
    CSE_Abstract root,child,personal;root.ID=1;child.ID=2;child.ID_Parent=1;child.protected_life=true;root.children={2};personal.ID=3;
    fixture_entities={{u16(1),&root},{u16(2),&child},{u16(3),&personal}};xrServer server;
    server.Perform_destroy(&root,0);check(mutations==0&&broadcasts==0&&root.children.size()==1,"partial direct deletion");
    server.Perform_destroy(&child,0);check(mutations==0&&child.ID_Parent==1,"protected child detached before rejection");
    server.Perform_destroy(&personal,0);check(fixture_entities.size()==2&&broadcasts==1,"personal deletion changed");
    server.SLS_Clear();check(fixture_entities.empty()&&root.children.empty()&&child.ID_Parent==65535&&clear_rejects==1,"mandatory clear blocked");
    fixture_entities={{u16(1),&root},{u16(2),&child}};root.children={2};child.ID_Parent=1;
    auto before=mutations;server.Perform_destroy(&root,0);check(mutations==before,"clear permission leaked to later deletion");
    CSE_ALifeDynamicObject npc;npc.ID=4;npc.protected_life=true;fixture_entities[4]=&npc;
    npc.switch_offline();check(npc.m_bOnline,"dynamic changed flag before refusal");
    CALifeSwitchManager manager;manager.remove_online(&npc,true);check(npc.m_bOnline,"manager changed flag before refusal");
    CSE_ALifeGroupAbstract group;group.ID=5;group.m_tpMembers={4};group.switch_offline();check(group.m_bOnline,"group partially went offline");
    CSE_ALifeOnlineOfflineGroup squad;squad.ID=6;squad.m_members[4]=&npc;squad.switch_offline();check(squad.m_bOnline,"squad partially went offline");
    npc.protected_life=false;npc.switch_offline();group.switch_offline();squad.switch_offline();
    check(!npc.m_bOnline&&!group.m_bOnline&&!squad.m_bOnline,"ordinary offline path blocked");
    puts("PASS full native Perform_destroy/SLS_Clear/Perform_reject: atomic refusal, personal delete, mandatory recursive clear, no bypass leak");
    puts("PASS native offline preflights: dynamic, manager and both group types stop before flag/registry mutation");
}catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}return 0;}
