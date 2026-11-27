#include "coop_offline_schedule_gate.h"
#include "coop_mirror_audit.h"
#include <stdexcept>
#include <cstdio>
coop_world::OfflineScheduleGate offline_gate;
coop_world::MirrorAudit mirror_audit;
namespace ALife {using _SPAWN_ID=unsigned;}
struct CSE_ALifeDynamicObject {};
unsigned lookups=0,creates=0;CSE_ALifeDynamicObject prototype,created;
struct Data {CSE_ALifeDynamicObject& object()const{return prototype;}} data;
struct Vertex {const Data* data()const{return &::data;}} fixture_vertex;
struct CALifeSpawnRegistry {struct SPAWN_GRAPH {using CVertex=Vertex;};};
struct Graph {const Vertex* vertex(unsigned id){++lookups;return id==7?&::fixture_vertex:nullptr;}} graph;
struct Spawns {Graph& spawns(){return graph;}} spawns;
struct CALifeSimulator {Spawns& spawns(){return ::spawns;}void create(CSE_ALifeDynamicObject*& out,CSE_ALifeDynamicObject*,unsigned){++creates;out=&created;}} simulator;
struct AI {CALifeSimulator& alife(){return simulator;}} ai_instance;
AI& ai(){return ai_instance;}
template<class T,class U>T smart_cast(U* value){return static_cast<T>(value);}
#define THROW2(v,msg) if(!(v))throw std::runtime_error(msg)
#define THROW(v) THROW2(v,"null prototype")
#include "b11-spawn-id-native.h"
void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
int main(){try {
 check(CALifeSimulator__create(&simulator,7)==&created&&creates==1&&lookups==1,"standalone spawn changed");
 int registry=0;check(offline_gate.prepare()&&offline_gate.attach(&registry)&&mirror_audit.prepare()&&mirror_audit.attach(&registry),"attach");
 check(!CALifeSimulator__create(&simulator,7)&&!CALifeSimulator__create(&simulator,999),"mirror spawn returned object");
 check(creates==1&&lookups==1,"mirror touched graph or created entity");
 offline_gate.cancel_pending();check(!CALifeSimulator__create(&simulator,7),"transport cleanup reopened spawn");
 coop_world::MirrorAudit::Counts counters{};check(mirror_audit.snapshot(&registry,counters)&&counters[static_cast<unsigned>(coop_world::MirrorWork::SpawnIdBlocked)]==3,"counter");
 check(offline_gate.unload(&registry),"unload");
 check(CALifeSimulator__create(&simulator,7)==&created&&creates==2,"solo not restored");
 bool threw=false;try{CALifeSimulator__create(&simulator,999);}catch(const std::runtime_error&){threw=true;}check(threw,"standalone invalid id no longer rejected");
 puts("PASS full native spawn-id wrapper: mirror rejection before graph/creation, invalid ID, cleanup lifetime, counters and solo restore");
 }catch(const std::exception& e){fprintf(stderr,"FAIL %s\n",e.what());return 1;}return 0;}
