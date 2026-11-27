#include "coop_mutation_audit.h"
#include "coop_offline_schedule_gate.h"
#include "coop_world_domains.h"
#include "coop_snapshot_ids.h"
#include <set>
#include <map>
#include <cstdarg>
#include <cstdio>
#include <stdexcept>
using u16=uint16_t;
struct Name { const char* operator*()const{return "test";} };
struct CSE_Abstract { virtual ~CSE_Abstract()=default;u16 ID=65535,ID_Parent=65535;Name s_name; };
struct CSE_ALifeCreatureActor:CSE_Abstract {};
struct CALifeObjectRegistry {
    std::map<u16,CSE_Abstract*> objects;
    CSE_Abstract* object(u16 id,bool)const {auto i=objects.find(id);return i==objects.end()?nullptr:i->second;}
    bool coop_life_id(u16 id,uint32_t& life)const {life=object(id,true)?17:0;return life!=0;}
};
struct Bindings {
    bool enabled=true;
    bool active()const{return enabled;}
    bool switch_target(u16 id,u16,uint32_t life,coop_world::ObjectDomain& d,bool& online)const {
        if(!enabled || id!=42 || life!=17)return false;
        d=coop_world::ObjectDomain::CommonItem;online=true;return true;
    }
} loaded_bindings;
template<class T>T smart_cast(const CSE_Abstract* p){return dynamic_cast<T>(p);}
coop_world::OfflineScheduleGate offline_gate;
coop_world::MutationAudit mutation_audit;
const CALifeObjectRegistry* loaded_registry=nullptr;
bool materialization_sealed=false;
const char* mutation_names[]={"spawn","release","server_spawn","destroy","take","reject","hit"};
char last[2048]{};unsigned messages=0;
void Msg(const char* fmt,...) {va_list ap;va_start(ap,fmt);vsnprintf(last,sizeof(last),fmt,ap);va_end(ap);++messages;}
#include "b11-mutation-native.h"
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
#include <cstring>
int main(){try {
    using M=coop_world::Mutation;
    CSE_ALifeCreatureActor actor;actor.ID=1;
    CSE_Abstract common,item,provisional;common.ID=42;item.ID=2;item.ID_Parent=1;provisional.ID=42;
    CALifeObjectRegistry registry;registry.objects={{u16(1),&actor},{u16(2),&item},{u16(42),&common}};loaded_registry=&registry;
    auto call=[&](const CSE_Abstract* o,u16 parent=65535){coop_world_audit_mutation(M::AlifeRelease,o,parent,nullptr,nullptr);};
    call(&common);check(messages==0,"standalone audited");
    check(offline_gate.prepare()&&offline_gate.attach(&registry),"attach");
    call(&common);check(strstr(last,"bucket=3")&&strstr(last,"life=17 bound=1"),"common binding");
    call(&provisional);check(strstr(last,"bucket=0")&&strstr(last,"life=0 bound=0"),"provisional ID borrowed life");
    call(&actor);check(strstr(last,"bucket=1"),"actor bucket");
    call(&item);check(strstr(last,"bucket=2"),"personal owner chain");
    call(nullptr,1);check(strstr(last,"bucket=2"),"new actor-owned spawn");
    common.ID_Parent=42;call(&common); // malformed cycle must terminate
    common.ID_Parent=65535;materialization_sealed=true;
    call(&common);check(strstr(last,"phase=1"),"applied phase");
    loaded_bindings.enabled=false;loaded_registry=nullptr;offline_gate.cancel_pending();
    call(&common);check(strstr(last,"phase=2")&&strstr(last,"bucket=0"),"cleanup unknown");
    check(offline_gate.unload(&registry),"unload");auto before=messages;call(&common);check(messages==before,"post unload audited");
    mutation_audit.reset();
    for(unsigned k=0;k<7;++k) for(unsigned p=0;p<3;++p) for(unsigned d=0;d<4;++d)
        for(unsigned i=0;i<100;++i) check(mutation_audit.record(static_cast<M>(k),p,d)==(i<4),"sample bound");
    for(auto count:mutation_audit.snapshot())check(count==100,"total lost after sample cap");
    check(!mutation_audit.record(M::Count,0,0)&&!mutation_audit.record(M::Hit,3,0),"invalid bucket");
    mutation_audit.reset();for(auto count:mutation_audit.snapshot())check(count==0,"rejoin reset");
    puts("PASS native mutation observation: scope lifetime, provisional ID, ownership chain, cycle, phases, bounded samples with complete totals");
}catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}return 0;}
