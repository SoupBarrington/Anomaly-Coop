#pragma once
#include "coop_selected_baseline.h"
#include "coop_initial_pose.h"

namespace coop_world {
// Completed, classified host observation. This descriptor is NOT native spawn
// data, an allocation command, or authorization to bypass mirror guards.
struct SelectedSpawnDescriptor {
    uint16_t host_id=65535;
    ObjectDomain domain=ObjectDomain::Invalid;
    SelectedState state;
    std::string concrete_section;
    const char* section_name() const {
        if (!concrete_section.empty()) return concrete_section.c_str();
        return state.section==1 ? "dog_weak" : "medkit";
    }
};
constexpr size_t selected_name_offset=4+selected_row_bytes;
constexpr size_t selected_spawn_bytes=selected_name_offset+64;
inline bool selected_spawn_valid(const SelectedSpawnDescriptor& d)
{
    const auto& s=d.state;
    if(d.host_id==65535 || !s.valid() || selected_kind(d.section_name())!=s.section ||
        (!d.concrete_section.empty() && d.concrete_section.size()!=std::strlen(d.section_name())) || (!s.parent_life && !initial_pose_rigid(s.pose)))return false;
    if(s.section==1)return d.domain==ObjectDomain::CommonCreature && !s.parent_life && (s.dead || s.health>0);
    return d.domain==ObjectDomain::CommonItem && s.max_uses && s.uses && s.uses<=s.max_uses && s.condition>=0 && s.condition<=1;
}
inline bool encode_selected_spawn(const SelectedSpawnDescriptor& d,std::vector<uint8_t>& out)
{
    if(!selected_spawn_valid(d))return false;
    std::vector<uint8_t> bytes(selected_spawn_bytes);bytes[0]=2;
    coop_world_wire::put(bytes.data()+1,d.host_id,2);bytes[3]=static_cast<uint8_t>(d.domain);
    if(!write_selected_state(d.state,bytes.data()+4))return false;
    const auto length=std::strlen(d.section_name());
    if (length>=64) return false;
    std::memcpy(bytes.data()+selected_name_offset,d.section_name(),length);
    out.swap(bytes);return true;
}
inline bool decode_selected_spawn(const uint8_t* data,size_t size,SelectedSpawnDescriptor& out)
{
    if(!data || size!=selected_spawn_bytes || data[0]!=2)return false;
    SelectedSpawnDescriptor d;d.host_id=static_cast<uint16_t>(coop_world_wire::get(data+1,2));
    d.domain=static_cast<ObjectDomain>(data[3]);
    const auto first=data+selected_name_offset;
    const auto last=std::find(first,data+size,uint8_t(0));
    if (last==first || last==data+size || std::any_of(last,data+size,[](uint8_t byte){return byte!=0;})) return false;
    d.concrete_section.assign(reinterpret_cast<const char*>(first),size_t(last-first));
    if(!read_selected_state(data+4,selected_row_bytes,d.state) || !selected_spawn_valid(d))return false;
    out=d;return true;
}
enum class SpawnAdmissionError { None, InvalidInput, DuplicateLife, RetiredLife, OccupiedHostID, OwnerUnavailable, InvalidTree };
struct SelectedSpawnPlan {
    SelectedSpawnDescriptor descriptor;
    std::vector<SnapshotID> catalog;
};
// Pure preflight. Caller supplies the CURRENT catalog and tombstones for this
// Scope; resetting either on every window would incorrectly permit life reuse.
// Transport Scope/sequence and native spawn/readback must be checked separately.
template<class CanOwn>
bool plan_selected_spawn(const std::vector<SnapshotID>& catalog,const std::set<uint32_t>& retired,
    const SelectedSpawnDescriptor& d,CanOwn can_own,SelectedSpawnPlan& out,SpawnAdmissionError& error)
{
    const auto reject=[&](SpawnAdmissionError e){error=e;return false;};
    if(!validate_snapshot_ids(catalog) || !selected_spawn_valid(d))return reject(SpawnAdmissionError::InvalidInput);
    if(retired.count(d.state.life))return reject(SpawnAdmissionError::RetiredLife);
    uint16_t parent=65535;
    for(const auto& row:catalog) {
        if(row.life==d.state.life)return reject(SpawnAdmissionError::DuplicateLife);
        if(row.local==d.host_id)return reject(SpawnAdmissionError::OccupiedHostID);
        if(row.life==d.state.parent_life) {
            if(!row.online || !common_domain(row.domain))return reject(SpawnAdmissionError::OwnerUnavailable);
            parent=row.local;
        }
    }
    if(d.state.parent_life && (parent==65535 || !can_own(d.state.parent_life)))return reject(SpawnAdmissionError::OwnerUnavailable);
    SelectedSpawnPlan plan;plan.descriptor=d;plan.catalog=catalog;
    plan.catalog.push_back({d.host_id,parent,d.state.life,d.domain,d.section_name(),true});
    if(!validate_snapshot_ids(plan.catalog))return reject(SpawnAdmissionError::InvalidTree);
    out=std::move(plan);error=SpawnAdmissionError::None;return true;
}
}
