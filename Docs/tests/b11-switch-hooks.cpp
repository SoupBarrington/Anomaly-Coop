#include <cstdio>
#include <stdexcept>
#include <functional>
#include <vector>
using u32=unsigned;
static void check(bool v,const char* msg) { if(!v) throw std::runtime_error(msg); }
static bool mirror=false;
struct Registry {};
static bool coop_world_scheduled_allowed(const Registry&) { return !mirror; }
struct ISheduled { void shedule_Update(u32) {} };
namespace fastdelegate {
template<class T=void> struct FastDelegate0 {
    std::function<void()> fn;
    template<class O> FastDelegate0(O* o,void(O::*f)()) :fn([=]{(o->*f)();}) {}
};
}
struct { std::vector<fastdelegate::FastDelegate0<>> seqParallel; } Device;
struct { bool enabled=true;bool test(int) const { return enabled; } } g_mt_config;
constexpr int mtALife=1;
#define START_PROFILE(x)
#define STOP_PROFILE
struct CALifeUpdateManager:ISheduled {
    bool ready=true,m_first_time=true;int updates=0;Registry registry;
    bool initialized() const { return ready; }
    Registry& objects() { return registry; }
    void update() { ++updates; }
    void shedule_Update(u32 dt);
};
struct CSE_ALifeDynamicObject {
    bool m_bOnline=false,expired=false;int redundant_calls=0;
    bool redundant() { ++redundant_calls;return expired; }
};
static bool coop_world_handle_switch(const Registry&,CSE_ALifeDynamicObject*) { return mirror; }
struct CALifeSwitchManager {
    Registry registry;int syncs=0,releases=0,online=0,offline=0;
    Registry& objects() { return registry; }
    void release(CSE_ALifeDynamicObject*) { ++releases; }
    bool synchronize_location(CSE_ALifeDynamicObject*) { ++syncs;return true; }
    void try_switch_online(CSE_ALifeDynamicObject*) { ++online; }
    void try_switch_offline(CSE_ALifeDynamicObject*) { ++offline; }
    void switch_object(CSE_ALifeDynamicObject*);
};
#include "b11-switch-native-bodies.h"
int main()
{
    try {
        CALifeUpdateManager m;
        mirror=true;m.shedule_Update(1);m.shedule_Update(1);
        check(m.updates==2 && Device.seqParallel.empty(),"client materialization queued in parallel");
        m.ready=false;m.shedule_Update(1);check(m.updates==2,"uninitialized world updated");m.ready=true;
        mirror=false;m.shedule_Update(1);m.shedule_Update(1);
        check(m.updates==3 && Device.seqParallel.size()==1,"host scheduling changed");
        Device.seqParallel[0].fn();check(m.updates==4,"host queued update lost");
        CALifeSwitchManager s;CSE_ALifeDynamicObject o;
        mirror=true;o.expired=true;s.switch_object(&o);
        check(!o.redundant_calls && !s.releases && !s.syncs && !s.online && !s.offline,"mirror fell through to autonomous switch");
        mirror=false;s.switch_object(&o);check(s.releases==1,"standalone redundant release changed");
        o.expired=false;s.switch_object(&o);o.m_bOnline=true;s.switch_object(&o);
        check(s.online==1 && s.offline==1 && s.syncs==2,"standalone switching changed");
        puts("PASS native scheduler: mirror main-thread only, host parallel path preserved");
        puts("PASS native switch dispatch: host-plan hook precedes redundant release/location/distance decisions");
        return 0;
    } catch(const std::exception& e) { std::fprintf(stderr,"FAIL %s\n",e.what());return 1; }
}
