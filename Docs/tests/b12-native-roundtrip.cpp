// Engine functions are extracted without rewriting their bodies by test-b12.ps1.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <cmath>
using u8=uint8_t;using u32=uint32_t;
unsigned checks=0;
#define CHECK(x) do {++checks;if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
#define R_ASSERT(x) CHECK(x)
struct Vec {float x=0,y=0,z=0;float distance_to(const Vec& o) const{return std::sqrt((x-o.x)*(x-o.x)+(y-o.y)*(y-o.y)+(z-o.z)*(z-o.z));}};
namespace GameGraph {using _GRAPH_ID=uint16_t;}
struct Vertex {Vec p;const Vec& level_point() const{return p;}};
struct Graph {bool valid=true;Vertex v;bool valid_vertex_id(uint16_t)const{return valid;}const Vertex* vertex(uint16_t)const{return &v;}};
struct Clock {uint64_t value=100;uint64_t game_time()const{return value;}};
struct ALife {Clock clock;Clock& time_manager(){return clock;}} life;
struct AI {bool has_alife=true;Graph graph;ALife* get_alife(){return has_alife?&life:nullptr;}ALife& alife(){return life;}Graph& game_graph(){return graph;}} ai_value;
AI& ai(){return ai_value;}
ALife& alife(){return life;}
struct TestLevel {uint64_t clock=700;uint64_t GetGameTime() const{return clock;}} level;
TestLevel& Level(){return level;}
struct {uint32_t dwTimeGlobal=50;} Device;
struct CSE_Abstract {};
struct CSE_ALifeCreatureAbstract {uint64_t m_game_death_time=0;float fHealth=1;void on_death(CSE_Abstract* killer);};
struct CEntity {uint32_t m_level_death_time=0;uint64_t m_game_death_time=0;float health=1;bool g_Alive()const{return health>0;}void set_death_time();void restore(CSE_ALifeCreatureAbstract* E);};
struct NET_Packet {
 std::vector<float> floats;std::vector<Vec> vectors;std::vector<uint32_t> integers;
 void w_float(float v){floats.push_back(v);}void w_u32(uint32_t v){integers.push_back(v);}void w_u8(uint8_t v){integers.push_back(v);}void w_vec3(const Vec& v){vectors.push_back(v);}
 void w(const void*,size_t){}
};
struct net_update {uint32_t dwTimeStamp=0;Vec p_pos;float o_model=0;struct {float yaw=0,pitch=0,roll=0;} o_torso;};
struct Location {uint16_t game_vertex_id()const{return 1;}};
struct CBaseMonster {
 std::vector<net_update> NET;Vec current_position;float health=1;bool Local()const{return true;}float GetfHealth()const{return health;}
 unsigned g_Team()const{return 1;}unsigned g_Squad()const{return 2;}unsigned g_Group()const{return 3;}
 Location ai_location()const{return {};}const Vec& Position()const{return current_position;}
 void net_Export(NET_Packet&);
};
#pragma warning(push)
#pragma warning(disable:4100) // Existing engine on_death does not use killer.
#include "b12-native-roundtrip-extracted.h"
#pragma warning(pop)
int main(){
 CEntity runtime;CSE_ALifeCreatureAbstract server;
 runtime.set_death_time();CHECK(runtime.m_level_death_time==50 && runtime.m_game_death_time==100);
 life.clock.value=130;server.on_death(nullptr);CHECK(server.m_game_death_time==130 && server.fHealth==-1);
 CHECK(runtime.m_game_death_time!=server.m_game_death_time);
 CEntity loaded;loaded.health=-1;Device.dwTimeGlobal=900;loaded.restore(&server);
 CHECK(loaded.m_level_death_time==900);CHECK(loaded.m_game_death_time==130);
 CHECK(loaded.m_game_death_time!=runtime.m_game_death_time);
 // Same-tick callbacks can agree: mismatch is possible, not mandatory.
 life.clock.value=200;runtime.set_death_time();server.on_death(nullptr);loaded.restore(&server);
 CHECK(runtime.m_game_death_time==loaded.m_game_death_time);
 CEntity alive;alive.restore(&server);CHECK(alive.m_level_death_time==0 && alive.m_game_death_time==0);
 ai_value.has_alife=false;level.clock=800;runtime.set_death_time();server.on_death(nullptr);
 CHECK(runtime.m_game_death_time==800 && server.m_game_death_time==800);
 CBaseMonster monster;net_update old;old.p_pos={1,2,3};old.o_model=.1f;old.o_torso={.2f,.3f,.4f};old.dwTimeStamp=20;
 monster.NET.push_back(old);monster.current_position={10,20,30};monster.health=.75f;
 NET_Packet packet;monster.net_Export(packet);
 CHECK(packet.vectors.size()==1);CHECK(packet.vectors[0].x==1 && packet.vectors[0].y==2 && packet.vectors[0].z==3);
 CHECK(packet.vectors[0].x!=monster.Position().x);
 CHECK(packet.floats[0]==.75f);CHECK(packet.floats[1]==.1f && packet.floats[2]==.2f && packet.floats[3]==.3f && packet.floats[4]==.4f);
 CHECK(packet.integers[0]==20);
 net_update fresh=old;fresh.p_pos=monster.current_position;fresh.dwTimeStamp=21;monster.NET.push_back(fresh);
 NET_Packet updated;monster.net_Export(updated);CHECK(updated.vectors[0].x==10 && updated.integers[0]==21);
 ai_value.graph.valid=false;NET_Packet no_graph;monster.net_Export(no_graph);CHECK(no_graph.vectors[0].x==10);
 std::printf("PASS native roundtrip sources: %u checks\n",checks);
}
