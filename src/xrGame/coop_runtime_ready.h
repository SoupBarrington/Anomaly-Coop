#pragma once
#include <cstdint>
class CGameObject;
struct CoopRuntimeReady
{
    uint64_t session=0;
    uint32_t map=0,epoch=0,life=0;
    uint16_t local=65535;
    CGameObject* body=nullptr; // Comparison only; resolve through Level before reading.
};
CoopRuntimeReady coop_world_prepare_runtime_ready(CGameObject* object);
void coop_world_queue_runtime_ready(CoopRuntimeReady ready);
void coop_world_committed_dog_death(CoopRuntimeReady before);
