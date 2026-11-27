#include <vector>
#include <cstdio>
#include <cstdlib>
using u32=unsigned;namespace coop_world {struct Scope {};}
struct CSE_ALifeDynamicObject { unsigned ID=9; };
std::vector<int> calls;bool pre=true,commit=true;
struct Registry { void add(CSE_ALifeDynamicObject*){calls.push_back(2);}void remove(unsigned){calls.push_back(5);} };
struct Graph {void update(CSE_ALifeDynamicObject*){calls.push_back(4);}};
bool coop_world_bind_mirror_root(Registry&,CSE_ALifeDynamicObject*,const coop_world::Scope&,u32,u32 parent,bool done,bool){calls.push_back(done?3:1);return parent==7 && (done?commit:pre);}
struct CALifeSimulatorBase {
 Registry r;Graph g;Registry& objects(){return r;}Graph& graph(){return g;}
 void setup_simulator(CSE_ALifeDynamicObject*){calls.push_back(6);}
 bool register_mirror_root(CSE_ALifeDynamicObject*,const coop_world::Scope&,u32,u32,bool=false);
};
#include "b12-mirror-registration-native.h"
int main(){CALifeSimulatorBase sim;CSE_ALifeDynamicObject object;
 if(!sim.register_mirror_root(&object,{},1,7)||calls!=std::vector<int>({1,2,3,6,4}))return 1;
 calls.clear();pre=false;if(sim.register_mirror_root(&object,{},1,7)||calls!=std::vector<int>({1}))return 2;
 calls.clear();pre=true;commit=false;if(sim.register_mirror_root(&object,{},1,7)||calls!=std::vector<int>({1,2,3,5}))return 3;
 std::puts("PASS native mirror registration: ordering, rejection, rollback");
}
