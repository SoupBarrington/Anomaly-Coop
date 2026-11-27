#pragma once
#include "coop_world_registry.h"
void coop_world_capture_callback_failed(const char* phase);
void coop_world_check_capture_fields(const char* phase);
void coop_world_capture_fields_after_export();
class CSE_Abstract;
class CGameObject;
void coop_world_capture_state_write(const CSE_Abstract* object);
void coop_world_capture_local_write(CGameObject* object);
bool coop_world_capture_writes_active();
void coop_world_capture_address_write(const void* address);

namespace coop_world
{
// Necessary capture invariants, NOT a proof that every mutation is journaled
// or that the Lua/native save is atomic. No locking or authority bypass.
struct CaptureBoundary
{
    Scope scope;
    uint64_t sequence=0;
    const void* registry=nullptr;
    const void* level=nullptr;
    uint32_t frame=0;
    bool valid() const { return scope.valid() && registry && level; }
    bool unchanged(const Scope& current_scope,uint64_t current_sequence,
        const void* current_registry,const void* current_level,uint32_t current_frame,
        bool failed,size_t pending) const
    {
        return valid() && current_scope==scope && current_sequence==sequence &&
            current_registry==registry && current_level==level && current_frame==frame &&
            !failed && !pending;
    }
};
}
