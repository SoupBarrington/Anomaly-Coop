#include "coop_offline_schedule_gate.h"
#include "coop_mirror_audit.h"
#include <cstdio>
#include <functional>
#include <map>
#include <stdexcept>
using namespace coop_world;
using LPCSTR = const char*;
static OfflineScheduleGate gate;
static MirrorAudit audit;
static int teardown_checks = 0;
static void check(bool ok, const char* reason) { if (!ok) throw std::runtime_error(reason); }
struct TestObject {
    const void* registry;
    void on_unregister() { check(!gate.allowed(registry),"unregister callback escaped gate"); ++teardown_checks; }
    ~TestObject() { check(!gate.allowed(registry),"object destructor escaped gate"); ++teardown_checks; }
};
template<class T> void xr_delete(T*& object) { delete object; object=nullptr; }
class CALifeObjectRegistry {
public:
    using OBJECT_REGISTRY = std::map<int,TestObject*>;
    OBJECT_REGISTRY m_objects;
    explicit CALifeObjectRegistry(LPCSTR section);
    ~CALifeObjectRegistry();
};
static void coop_world_registry_created(const CALifeObjectRegistry& r)
{
    if (gate.attach(&r)) check(audit.attach(&r),"audit attach");
}
static void coop_world_registry_unloaded(const CALifeObjectRegistry& r)
{
    audit.detach(&r); gate.unload(&r);
}
static bool coop_world_scheduled_allowed(const CALifeObjectRegistry& r) { return gate.allowed(&r); }
static void coop_world_audit_work(const CALifeObjectRegistry& r,MirrorWork work) { audit.record(&r,work); }
class CALifeUpdateManager {
    CALifeObjectRegistry& registry_;
public:
    int evaluations=0, updates=0;
    explicit CALifeUpdateManager(CALifeObjectRegistry& r):registry_(r) {}
    CALifeObjectRegistry& objects() { return registry_; }
    CALifeUpdateManager& scheduled() { return *this; }
    void init_ef_storage() { ++evaluations; }
    void update() { ++updates; }
    void update_scheduled(bool init_ef=true);
};
#define START_PROFILE(x)
#define STOP_PROFILE
// Extracted verbatim from the current native sources by test-b11.ps1.
#include "b11-offline-native-bodies.h"
int main()
{
    try {
        CALifeObjectRegistry host("host"); CALifeUpdateManager authority(host);
        authority.update_scheduled();
        check(authority.updates==1 && authority.evaluations==1,"standalone path changed");
        check(gate.prepare() && audit.prepare(),"prepare");
        gate.cancel_pending(); audit.cancel_pending();
        { CALifeObjectRegistry cancelled("cancelled"); check(gate.allowed(&cancelled),"cancelled load became mirror"); }
        check(gate.prepare() && audit.prepare(),"reprepare");
        {
            CALifeObjectRegistry client("client"); CALifeUpdateManager mirror(client);
            check(!gate.allowed(&client) && !gate.prepare(),"constructor did not bind gate");
            // Direct Lua force_update and a callback already in seqParallel both
            // enter the real update_scheduled function, not a model of its body.
            std::function<void()> queued = [&] { mirror.update_scheduled(false); };
            mirror.update_scheduled(true); queued();
            gate.cancel_pending(); audit.cancel_pending();
            queued(); // peer loss does not re-enable the still-loaded world
            MirrorAudit::Counts c{};
            check(audit.snapshot(&client,c) && c[static_cast<unsigned>(MirrorWork::Scheduled)]==0 &&
                c[static_cast<unsigned>(MirrorWork::ScheduledBlocked)]==3,"wrong execution/block counters");
            check(mirror.updates==0 && mirror.evaluations==0,"mirror ran scheduled or EF work");
            authority.update_scheduled(false);
            check(authority.updates==2 && authority.evaluations==1,"client gate stopped host");
            check(!gate.unload(&host),"wrong registry released gate");
            client.m_objects[1]=new TestObject{&client};
        }
        check(teardown_checks==2,"native destructor callbacks not exercised");
        check(gate.prepare() && audit.prepare(),"unload did not release gate");
        { CALifeObjectRegistry rejoin("rejoin"); check(!gate.allowed(&rejoin),"rejoin unprotected"); }
        { CALifeObjectRegistry solo("solo"); CALifeUpdateManager manager(solo); manager.update_scheduled();
          check(manager.updates==1 && manager.evaluations==1,"solo after mirror blocked"); }
        puts("PASS native scheduled body: mirror blocked, direct/queued calls, EF untouched, host preserved");
        puts("PASS native registry lifecycle: cancellation, teardown callbacks, rejoin, standalone recovery");
        return 0;
    } catch (const std::exception& e) { std::fprintf(stderr,"FAIL %s\n",e.what()); return 1; }
}
