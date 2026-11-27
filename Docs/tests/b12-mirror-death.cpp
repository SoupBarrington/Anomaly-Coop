#include <cmath>
#include "coop_selected_types.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
using u8=uint8_t;
unsigned checks=0,unregistered=0,squad_removed=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL mirror death %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
template<class T,class U>T smart_cast(U* p){return dynamic_cast<T>(p);}
#define xr_strcmp std::strcmp
bool mirror=true;bool coop_world_is_mirror_object(unsigned){return mirror;}
constexpr unsigned STYPE_REACTTOSOUND=4;
struct CGameObject{virtual ~CGameObject()=default;};
struct IKinematics{virtual ~IKinematics()=default;unsigned count=5;unsigned LL_BoneCount(){return count;}};
struct CPhysicsShell{bool active=true;unsigned elements=4;bool isActive(){return active;}unsigned get_ElementsNumber(){return elements;}};
struct Movement{bool exists=true;bool CharacterExist(){return exists;}};
struct CBaseMonster;
struct CCharacterPhysicsSupport{
 enum EType{etActor,etStalker,etBitting};enum EState{esDead,esAlive,esRemoved};
 EType m_eType=etBitting;EState m_eState=esAlive;Movement control;bool missing=false,fail=false;unsigned calls=0;CBaseMonster* owner=nullptr;CPhysicsShell shell;
 Movement* movement(){return missing?nullptr:&control;}void ActivateShell(void*);
};
struct CEntity:CGameObject{
 bool m_registered_member=true;float hp=1;uint32_t local=0;uint64_t m_game_death_time=0;unsigned ready=0;
 void set_death_time(){local=77;m_game_death_time=88;}void set_ready_to_save(){++ready;}void SetfHealth(float v){hp=v;}
};
struct Name{const char* value="dog_weak";const char* operator*()const{return value;}};
struct CStringTable{ Name translate(const char* key){return Name{key};} };
struct Grouping{unsigned calls=0;void set_squad(void*){++calls;}};
struct CBaseMonster:CEntity{
 CCharacterPhysicsSupport* support=nullptr;IKinematics* visual=nullptr;CPhysicsShell* shell=nullptr;Grouping* m_grouping_behaviour=nullptr;
 const char* tip=nullptr;void set_tip_text(const char* text){tip=text;}
 Name name;bool destroyed=false,simplified=false,animation=false;struct{unsigned type=7;}spatial;
 unsigned ID(){return 42;}const Name& cNameSect(){return name;}bool getDestroy(){return destroyed;}
 bool AlreadyDie(){return local!=0;}float GetfHealth(){return hp;}int g_Team(){return 1;}int g_Squad(){return 2;}int g_Group(){return 3;}
 CCharacterPhysicsSupport* character_physics_support(){return support;}IKinematics* Visual(){return visual;}CPhysicsShell* PPhysicsShell(){return shell;}
 bool use_simplified_visual(){return simplified;}bool animation_movement_controlled(){return animation;}
};
struct CAI_Bloodsucker:CBaseMonster{void apply_mirror_predator(bool){}};
struct CPoltergeist:CBaseMonster{bool hidden=true;bool is_hidden(){return hidden;}void apply_mirror_hidden(bool state){hidden=state;support->control.exists=!state;}};
void CCharacterPhysicsSupport::ActivateShell(void*){++calls;control.exists=false;m_eState=esDead;if(!fail)owner->shell=&shell;}
struct Hierarchy{Hierarchy& seniority_holder(){return *this;}Hierarchy& team(int){return *this;}Hierarchy& squad(int){return *this;}Hierarchy& group(int){return *this;}void unregister_member(CEntity*){++unregistered;}} hierarchy;
Hierarchy& Level(){return hierarchy;}
struct Squad{void remove_member(u8,u8,u8,CEntity*){++squad_removed;}} squad;
Squad& monster_squad(){return squad;}
#include "b12-mirror-death-native.h"
int main(){
 CBaseMonster dog;CCharacterPhysicsSupport physics;IKinematics visual;Grouping grouping;
 dog.support=&physics;dog.visual=&visual;dog.m_grouping_behaviour=&grouping;physics.owner=&dog;
 auto preflight=[&](){return coop_mirror_dog_death(&dog,-1,60,true);};
 auto untouched=[&](){CHECK(dog.hp==1&&dog.local==0&&dog.m_registered_member&&unregistered==0&&squad_removed==0&&physics.calls==0&&dog.spatial.type==7);};
 CHECK(!coop_mirror_dog_death(nullptr,-1,60,true));CGameObject foreign;CHECK(!coop_mirror_dog_death(&foreign,-1,60,true));
 CHECK(preflight());untouched();mirror=false;CHECK(!preflight());mirror=true;untouched();
 dog.name.value="unknown_mutant";CHECK(!preflight());dog.name.value="dog_strong";CHECK(preflight());dog.name.value="dog_weak";
 dog.destroyed=true;CHECK(!preflight());dog.destroyed=false;
 dog.local=1;CHECK(!preflight());dog.local=0;dog.hp=0;CHECK(!preflight());dog.hp=1;
 dog.m_registered_member=false;CHECK(!preflight());dog.m_registered_member=true;
 CHECK(!coop_mirror_dog_death(&dog,1,60,true));CHECK(!coop_mirror_dog_death(&dog,NAN,60,true));
 dog.support=nullptr;CHECK(!preflight());dog.support=&physics;
 physics.m_eType=CCharacterPhysicsSupport::etActor;CHECK(!preflight());physics.m_eType=CCharacterPhysicsSupport::etBitting;
 physics.m_eState=CCharacterPhysicsSupport::esDead;CHECK(!preflight());physics.m_eState=CCharacterPhysicsSupport::esAlive;
 physics.missing=true;CHECK(!preflight());physics.missing=false;physics.control.exists=false;CHECK(!preflight());physics.control.exists=true;
 dog.shell=&physics.shell;CHECK(!preflight());dog.shell=nullptr;dog.visual=nullptr;CHECK(!preflight());dog.visual=&visual;
 visual.count=0;CHECK(!preflight());visual.count=5;dog.simplified=true;CHECK(!preflight());dog.simplified=false;dog.animation=true;CHECK(!preflight());dog.animation=false;
 untouched();CHECK(coop_mirror_dog_death(&dog,-.5f,60,false));
 CHECK(dog.hp==-.5f&&dog.local==77&&dog.m_game_death_time==60&&!dog.m_registered_member&&dog.ready==1);
 CHECK(unregistered==1&&squad_removed==1&&grouping.calls==1&&dog.spatial.type==3);
 CHECK(!physics.control.exists&&physics.calls==1&&dog.shell==&physics.shell&&physics.m_eState==CCharacterPhysicsSupport::esDead);
 CHECK(!coop_mirror_dog_death(&dog,-.5f,60,false));CHECK(physics.calls==1&&unregistered==1);
 // Shell failure cannot be advertised as applied; caller must unload partial state.
 dog.hp=1;dog.local=0;dog.m_registered_member=true;dog.shell=nullptr;physics.control.exists=true;physics.m_eState=CCharacterPhysicsSupport::esAlive;physics.fail=true;
 CHECK(!coop_mirror_dog_death(&dog,-1,60,false));CHECK(dog.local==77&&physics.calls==2&&!dog.shell);
 std::printf("PASS native mirror death helper: %u checks\n",checks);
}
