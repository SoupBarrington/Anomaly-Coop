#pragma once
#include "coop_selected_baseline.h"
#include "coop_journal_transfer.h"
#include "coop_initial_pose.h"

namespace coop_world {
enum class ParentPlanError { None, InvalidInput, UnknownLife, UnsupportedDomain, BadPayload, NoChange, OwnerUnavailable, MissingRootPose, InvalidTree };
struct ParentTransitionPlan {
    uint64_t sequence=0;
    uint32_t life=0,before_parent=0,after_parent=0;
    SelectedState state;
    std::vector<SnapshotID> catalog;
};
// Standalone intent planner, NOT a runtime ownership operation or an applied ACK.
// Caller supplies the current catalog, not an immutable copy of the original COI2.
// Detach pose must come from the authority; RegistryParent itself does not carry it.
template<class CanOwn>
bool plan_common_medkit_parent(const std::vector<SnapshotID>& catalog,const SelectedState& current,
    const JournalRecord& event,const std::array<float,12>* root_pose,CanOwn can_own,
    ParentTransitionPlan& out,ParentPlanError& error)
{
    const auto reject=[&](ParentPlanError e){error=e;return false;};
    if(!validate_snapshot_ids(catalog) || !current.valid() || current.section!=2 || current.uses>current.max_uses ||
        current.condition<0 || current.condition>1 || (!current.parent_life && !initial_pose_rigid(current.pose)) ||
        !event.sequence || !coop_world_wire::journal_record_shape(event) || event.kind!=JournalKind::RegistryParent || event.life!=current.life)
        return reject(ParentPlanError::InvalidInput);
    if(event.payload!=std::vector<uint8_t>({1,2}))return reject(ParentPlanError::BadPayload);
    std::map<uint32_t,size_t> by_life;std::map<uint16_t,uint32_t> by_local;
    for(size_t i=0;i<catalog.size();++i){by_life.emplace(catalog[i].life,i);by_local.emplace(catalog[i].local,catalog[i].life);}
    const auto item=by_life.find(current.life);
    if(item==by_life.end())return reject(ParentPlanError::UnknownLife);
    const auto& source=catalog[item->second];
    if(!shared_consumable(source.section.c_str()) || source.domain!=ObjectDomain::CommonItem || !source.online)return reject(ParentPlanError::UnsupportedDomain);
    const auto previous=source.parent==65535?0:by_local.at(source.parent);
    if(previous!=current.parent_life)return reject(ParentPlanError::InvalidInput);
    if(previous) {
        const auto& owner=catalog[by_life.at(previous)];
        if(!owner.online || !common_domain(owner.domain))return reject(ParentPlanError::UnsupportedDomain);
    }
    const auto parent=static_cast<uint32_t>(event.parent_life);
    if(parent==previous)return reject(ParentPlanError::NoChange);
    uint16_t local_parent=65535;
    if(parent) {
        const auto owner=by_life.find(parent);if(owner==by_life.end())return reject(ParentPlanError::UnknownLife);
        const auto& target=catalog[owner->second];
        if(!target.online || !common_domain(target.domain))return reject(ParentPlanError::UnsupportedDomain);
        if(!can_own(parent))return reject(ParentPlanError::OwnerUnavailable);
        local_parent=target.local;
    } else if(!root_pose || !initial_pose_rigid(*root_pose))return reject(ParentPlanError::MissingRootPose);
    ParentTransitionPlan plan;plan.sequence=event.sequence;plan.life=current.life;plan.before_parent=previous;plan.after_parent=parent;
    plan.state=current;plan.state.parent_life=parent;plan.state.pose=parent?std::array<float,12>{}:*root_pose;
    plan.catalog=catalog;plan.catalog[item->second].parent=local_parent;
    if(!validate_snapshot_ids(plan.catalog) || !plan.state.valid())return reject(ParentPlanError::InvalidTree);
    out=std::move(plan);error=ParentPlanError::None;return true;
}
}
