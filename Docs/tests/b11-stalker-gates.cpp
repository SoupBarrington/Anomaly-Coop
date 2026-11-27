#include "coop_mirror_audit.h"
#include "coop_offline_schedule_gate.h"
#include <cstdio>
#include <functional>
#include <stdexcept>
using u32=unsigned;
static void check(bool v,const char* s) { if(!v) throw std::runtime_error(s); }
struct CObject {
    int spatial_frames=0,spatial_schedules=0;
    virtual ~CObject()=default;
    void UpdateCL() { ++spatial_frames; }
    void shedule_Update(u32) { ++spatial_schedules; }
};
struct CGameObject:CObject { int simulation_calls=0; };
struct CCustomMonster:CGameObject { void Exec_Visibility(); };
struct CAI_Stalker:CCustomMonster {
    struct Physics {unsigned frames=0;void in_UpdateCL(){++frames;}} physics;
    Physics* m_pPhysics_support=&physics;
    bool dead=false;bool AlreadyDie()const{return dead;}bool PPhysicsShell()const{return dead;}
    unsigned moves=0;void spatial_move(){++moves;}
    void UpdateCL();void shedule_Update(u32 DT);void update_object_handler(); };
namespace coop_stalker_view {int updates=0;void update(CAI_Stalker*){++updates;}}
struct CActor:CGameObject {};
template<class T> T smart_cast(CGameObject* o) { return dynamic_cast<T>(o); }
static coop_world::OfflineScheduleGate offline_gate;
static coop_world::MirrorAudit mirror_audit;
// Full role/type guard plus verbatim entry blocks of all four production paths.
// The omitted engine body is represented by an observable simulation boundary.
#include "b11-stalker-native-gates.h"
int main()
{
    try {
        using W=coop_world::MirrorWork;
        CAI_Stalker npc;CCustomMonster mutant;CActor actor;int registry=0;
        npc.UpdateCL();npc.shedule_Update(1);npc.update_object_handler();npc.Exec_Visibility();
        check(npc.simulation_calls==4,"standalone NPC path changed");
        std::function<void()> queued=[&] { npc.update_object_handler();npc.Exec_Visibility(); };
        check(offline_gate.prepare() && mirror_audit.prepare(),"prepare");
        check(offline_gate.attach(&registry) && mirror_audit.attach(&registry),"attach");
        npc.UpdateCL();npc.shedule_Update(1);queued();
        check(npc.simulation_calls==4 && npc.spatial_frames==1 && npc.spatial_schedules==1,"mirror ran AI or lost spatial maintenance");
        check(!coop_world_block_stalker_ai(&actor,W::StalkerFrameBlocked),"local actor/replica intercepted");
        mutant.Exec_Visibility();check(mutant.simulation_calls==1,"unsupported mutant silently classified as isolated");
        offline_gate.cancel_pending();mirror_audit.cancel_pending();
        npc.UpdateCL();npc.shedule_Update(1);queued();
        check(npc.simulation_calls==4 && npc.spatial_frames==2,"disconnect reopened AI before world unload");
        coop_world::MirrorAudit::Counts c{};check(mirror_audit.snapshot(&registry,c),"audit snapshot");
        for(unsigned i=9;i<=12;++i) check(c[i]==2,"blocked entry count");
        for(unsigned i=13;i<=15;++i) check(c[i]==0,"stalker simulation ran on mirror");
        check(offline_gate.unload(&registry) && mirror_audit.detach(&registry),"unload");
        npc.UpdateCL();npc.shedule_Update(1);queued();
        check(npc.simulation_calls==8 && coop_stalker_view::updates==2,"solo path not restored or presentation outside mirror");
        CAI_Stalker corpse;corpse.dead=true;
        check(offline_gate.prepare() && mirror_audit.prepare() && offline_gate.attach(&registry) && mirror_audit.attach(&registry),"reattach");
        corpse.UpdateCL();
        check(corpse.physics.frames==1 && corpse.moves==1 && corpse.simulation_calls==0,"corpse physics or spatial bounds skipped");
        puts("PASS native stalker entry guards: frame/schedule spatial maintenance, queued handler and vision stopped");
        puts("PASS actor/mutant isolation, deferred disconnect, zero simulation counters and standalone recovery");
        return 0;
    } catch(const std::exception& e) { std::fprintf(stderr,"FAIL %s\n",e.what());return 1; }
}
