#pragma once
#include "coop_spawn_bundle.h"
namespace coop_world {
struct NativeSpawnIdentity { uint16_t id=65535,parent=65535,phantom=65535,flags=0,script_version=0,respawn_time=0; size_t id_offset=0,state_offset=0,state_end=0; };
// Bounds-check before calling engine Spawn_Read, whose string reader assumes
// trusted input. Version and message constants come from the engine caller.
inline bool inspect_native_spawn(const SelectedSpawnBundle& b,uint16_t message,uint16_t version,
    uint16_t expected_parent,NativeSpawnIdentity& out)
{
    if(!selected_spawn_valid(b.descriptor) || b.native.size()>spawn_native_limit)return false;
    const auto& p=b.native;size_t n=0;
    const auto word=[&](uint16_t& value){if(n>p.size() || p.size()-n<2)return false;value=static_cast<uint16_t>(coop_world_wire::get(p.data()+n,2));n+=2;return true;};
    const auto string=[&](std::string& value){const auto begin=n;while(n<p.size() && p[n])++n;if(n==p.size())return false;value.assign(reinterpret_cast<const char*>(p.data()+begin),n-begin);++n;return true;};
    uint16_t v=0;std::string section,name;
    if(!word(v) || v!=message || !string(section) || section!=b.descriptor.section_name() || !string(name) || name.size()>255)return false;
    if(p.size()-n<28)return false;
    // game id, respawn point, position/angle, respawn time
    for(size_t i=n+2;i<n+26;i+=4)if(!std::isfinite(selected_get_float(p.data()+i)))return false;
    NativeSpawnIdentity result;result.respawn_time=static_cast<uint16_t>(coop_world_wire::get(p.data()+n+26,2));
    n+=28;result.id_offset=n;
    if(!word(result.id) || !word(result.parent) || !word(result.phantom) || !word(result.flags) ||
        !word(v) || v!=version || !word(v) || !word(result.script_version))return false;
    uint16_t custom=0;if(!word(custom) || custom>p.size()-n)return false;n+=custom;
    if(!word(v))return false; // spawn id
    result.state_offset=n;uint16_t state_size=0;
    if(!word(state_size) || state_size<=2 || state_size>p.size()-result.state_offset)return false;
    result.state_end=result.state_offset+state_size;
    if(result.id!=b.descriptor.host_id || result.parent!=expected_parent ||
        (b.descriptor.state.parent_life==0)!=(expected_parent==65535))return false;
    // UPDATE_Write suffix, flags, phantom and section-specific state require
    // a separate engine validator. Passing this check alone never authorizes import.
    out=result;return true;
}
// Narrow generic-header remap. Does not allocate an ID, invoke Spawn_Read,
// validate class-specific STATE/UPDATE bytes or authorize engine creation.
template<class ResolveOwner,class IsFree>
bool remap_native_spawn(const SelectedSpawnBundle& bundle,uint16_t message,uint16_t version,
    uint16_t host_parent,uint16_t local_id,ResolveOwner resolve_owner,IsFree is_free,std::vector<uint8_t>& out)
{
    NativeSpawnIdentity identity;
    if(!inspect_native_spawn(bundle,message,version,host_parent,identity) || local_id==65535)return false;
    // Supported v128 flags only: version plus optional UPDATE. Do not import
    // host authority, player, phantom, time or denied semantics on the mirror.
    constexpr uint16_t version_flag=1u<<5,update_flag=1u<<6;
    if(!(identity.flags&version_flag) || (identity.flags&~(version_flag|update_flag)) || identity.phantom!=65535 || identity.respawn_time)return false;
    if((identity.flags&update_flag)?identity.state_end>=bundle.native.size():identity.state_end!=bundle.native.size())return false;
    uint16_t local_parent=65535;
    if(bundle.descriptor.state.parent_life &&
        (!resolve_owner(bundle.descriptor.state.parent_life,local_parent) || local_parent==65535))return false;
    if(local_id==local_parent || !is_free(local_id))return false;
    auto bytes=bundle.native;
    bytes[identity.id_offset-27]=0xfe; // supplied coordinates, never respawn selection
    coop_world_wire::put(bytes.data()+identity.id_offset,local_id,2);
    coop_world_wire::put(bytes.data()+identity.id_offset+2,local_parent,2);
    out.swap(bytes);return true;
}
}
