#pragma once
#include "coop_selected_baseline.h"
namespace coop_world {
// Exact diagnostic differences, not acceptance tolerances or an import policy.
// In particular local death clocks are expected to change across loads.
enum LoadedDifference : unsigned {
    LoadedIdentity=1, LoadedNavigation=2, LoadedPose=4, LoadedHealth=8,
    LoadedDeath=16, LoadedLocalClock=32, LoadedGameClock=64,
    LoadedUses=128, LoadedCondition=256, LoadedInvalid=512
};
inline unsigned compare_loaded_state(const SelectedState& expected,const SelectedState& actual)
{
    unsigned result=0;
    if (!expected.valid() || !actual.valid()) result|=LoadedInvalid;
    if (expected.life!=actual.life || expected.parent_life!=actual.parent_life || expected.section!=actual.section) result|=LoadedIdentity;
    if (expected.graph!=actual.graph || expected.node!=actual.node) result|=LoadedNavigation;
    if (expected.pose!=actual.pose) result|=LoadedPose;
    if (expected.health!=actual.health) result|=LoadedHealth;
    if (expected.dead!=actual.dead) result|=LoadedDeath;
    if (expected.level_death!=actual.level_death) result|=LoadedLocalClock;
    if (expected.game_death!=actual.game_death) result|=LoadedGameClock;
    if (expected.uses!=actual.uses || expected.max_uses!=actual.max_uses) result|=LoadedUses;
    if (expected.condition!=actual.condition) result|=LoadedCondition;
    return result;
}
}
