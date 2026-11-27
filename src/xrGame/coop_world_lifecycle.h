#pragma once
#include <cstdint>
class CALifeObjectRegistry;
class CSE_ALifeDynamicObject;
class CSE_Abstract;
// Internal registry observations, not finalized Spawn/Destroy wire commands.
struct CoopLifeRemoval { uint32_t life = 0; uint8_t section = 0; };
struct CoopBoundRemoval {
    uint32_t life=0,owner=0;
    uint16_t id=65535;
    bool online=false,personal=false,squad=false,offmap=false;
};
CoopBoundRemoval coop_world_prepare_bound_removal(const CALifeObjectRegistry&,CSE_ALifeDynamicObject*);
void coop_world_removed_bound(const CALifeObjectRegistry&,const CoopBoundRemoval&);
void coop_world_registered_life(const CALifeObjectRegistry& registry,CSE_ALifeDynamicObject* object);
CoopLifeRemoval coop_world_prepare_life_removal(const CALifeObjectRegistry& registry,CSE_ALifeDynamicObject* object);
void coop_world_creature_offline(const CALifeObjectRegistry&,uint16_t id,CoopLifeRemoval);
void coop_world_removed_life(const CALifeObjectRegistry& registry,CoopLifeRemoval removal);
struct CoopParentChange {
    uint64_t session=0;
    uint32_t map=0, epoch=0;
    uint32_t life=0, parent_life=0;
    uint16_t id=65535, parent=65535;
    uint8_t section=0;
};
CoopParentChange coop_world_prepare_parent_change(CSE_Abstract* object);
void coop_world_committed_parent_change(CoopParentChange change,bool destroying=false);

struct CoopParentRuntime {
    uint64_t ticket=0,session=0;
    uint32_t map=0,epoch=0,life=0,parent_life=0;
    uint16_t id=65535,parent=65535;
};
CoopParentRuntime coop_world_begin_parent_runtime(uint16_t item,uint16_t parent);
void coop_world_finish_parent_runtime(CoopParentRuntime receipt);
