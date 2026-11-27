#pragma once
#include "coop_loaded_compare.h"
namespace coop_world {
struct InitialScalarPlan { std::vector<SelectedState> expected; };
// No writes in preflight. Pose and process-local death clock are deliberately deferred.
// Unsupported changes reject the entire batch, including failures in the last row.
template<class Reader>
bool prepare_initial_scalars(const SelectedBaseline& baseline,const Scope& scope,Reader read,InitialScalarPlan& out,bool allow_attached_navigation=false)
{
    if (!baseline.checkpoint.valid() || !(baseline.checkpoint.scope==scope)) return false;
    InitialScalarPlan plan;
    uint32_t previous=0;
    for (const auto& expected:baseline.rows) {
        if (!expected.valid() || expected.life<=previous) return false;
        previous=expected.life;
        SelectedState actual;
        if (!read(expected,actual) || !actual.valid()) return false;
        const unsigned diff=compare_loaded_state(expected,actual);
        if (diff&(LoadedIdentity|LoadedDeath|LoadedInvalid)) return false;
        // Runtime caller must independently validate and restore navigation;
        // standalone/legacy callers keep strict equality by default.
        if ((diff&LoadedNavigation) && !(allow_attached_navigation && expected.section==2 && expected.parent_life)) return false;
        // net_Spawn chooses character versus corpse physics from health sign.
        // Never repair a lifecycle mismatch after physics has already been built.
        if (expected.section==1 && !expected.dead && (expected.health<=0 || actual.health<=0)) return false;
        if (expected.section==2 && (expected.max_uses!=actual.max_uses || expected.uses>expected.max_uses ||
            expected.condition<0 || expected.condition>1)) return false;
        plan.expected.push_back(expected);
    }
    out=std::move(plan);return true;
}
inline bool initial_scalars_match(const SelectedState& expected,const SelectedState& actual)
{
    const unsigned ignored=LoadedPose|LoadedLocalClock;
    return (compare_loaded_state(expected,actual)&~ignored)==0;
}
}
