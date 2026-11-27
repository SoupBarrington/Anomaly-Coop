#pragma once
#include "coop_journal_transfer.h"
#include "coop_selected_baseline.h"
#include "coop_initial_pose.h"
#include "coop_loaded_compare.h"
#include "coop_parent_event.h"
#include "coop_identity.h"

namespace coop_world {
enum class SelectedReplayError { None, InvalidBaseline, WrongCheckpoint, InvalidRange, UnsupportedKind, UnknownLife, InvalidPayload, UnstableLife, LifecycleChange, WriterFailed, ConflictingDeath };
enum class SelectedReplayPolicy { StableOnly, PlanDogDeath, PlanOwnership };
struct SelectedDeathTransition {
    uint32_t life=0;
    uint64_t sequence=0;
    SelectedState at_death;
    std::string killer;
};
struct SelectedReplayFailure { SelectedReplayError error=SelectedReplayError::None;uint64_t sequence=0;uint32_t life=0; };
struct SelectedReplayPlan {
    coop_world_wire::SnapshotCheckpoint checkpoint;
    uint64_t head=0;
    std::vector<SelectedState> rows;
    size_t processed=0,changed=0,poses=0,health=0,uses=0,condition=0,death=0;
    std::vector<SelectedDeathTransition> deaths;
    std::vector<SelectedParentTransition> parents;
    // Sorted indices into rows for a phase containing only State records.
    std::vector<size_t> state_write_indices;
};
// Pure planner. The original checkpoint stays attached to the accumulated rows.
// Unsupported kinds/lives fail closed, never disappear from the sequence stream.
template<class Range>
inline bool plan_selected_records(const SelectedBaseline& baseline,const Range& range,uint64_t after,
    SelectedReplayPlan& out,SelectedReplayFailure& failure,SelectedReplayPolicy policy=SelectedReplayPolicy::StableOnly,
    bool collect_state_writes=false)
{
    const auto reject=[&](SelectedReplayError error,uint64_t sequence=0,uint32_t life=0){failure={error,sequence,life};return false;};
    if(!baseline.checkpoint.valid() || baseline.rows.size()>65535)return reject(SelectedReplayError::InvalidBaseline);
    if(!(range.checkpoint==baseline.checkpoint))return reject(SelectedReplayError::WrongCheckpoint);
    if(after<baseline.checkpoint.base_sequence || range.head<after || range.records.size()>coop_world_wire::journal_record_limit ||
        range.head-after!=range.records.size())return reject(SelectedReplayError::InvalidRange);
    SelectedReplayPlan result;result.checkpoint=baseline.checkpoint;result.head=range.head;result.rows=baseline.rows;
    std::map<uint32_t,size_t> index;uint32_t previous=0;
    std::vector<uint64_t> last(baseline.rows.size(),after);
    for(size_t i=0;i<result.rows.size();++i) {
        const auto& r=result.rows[i];
        if(!r.valid() || r.life<=previous || (!r.parent_life && !initial_pose_rigid(r.pose)) ||
            (r.section==1 && !r.dead && r.health<=0) || (r.section==2 && (r.uses>r.max_uses || r.condition<0 || r.condition>1)))return reject(SelectedReplayError::InvalidBaseline,0,r.life);
        previous=r.life;index.emplace(r.life,i);
    }
    size_t payload=0;
    for(size_t n=0;n<range.records.size();++n) {
        const auto& record=range.records[n];
        if(record.sequence!=after+n+1 || !coop_world_wire::journal_record_shape(record) ||
            record.payload.size()>coop_world_wire::journal_payload_limit-payload)return reject(SelectedReplayError::InvalidRange,record.sequence);
        payload+=record.payload.size();
        const auto life=static_cast<uint32_t>(record.life);
        if(record.kind!=JournalKind::State && !(record.kind==JournalKind::Parent && policy==SelectedReplayPolicy::PlanOwnership))return reject(SelectedReplayError::UnsupportedKind,record.sequence,life);
        const auto found=index.find(life);if(found==index.end())return reject(SelectedReplayError::UnknownLife,record.sequence,life);
        auto& state=result.rows[found->second];last[found->second]=record.sequence;
        if(record.kind==JournalKind::Parent) {
            ParentEvent event;
            if(!decode_parent_event(record,event) || event.previous!=state.parent_life ||
                state.section!=2 || event.state.max_uses!=state.max_uses)
                return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
            result.parents.push_back({record.sequence,state,event.state});state=event.state;
            ++result.processed;continue;
        }
        const auto& p=record.payload;
        if(p.size()<2 || p[0]!=1)return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
        switch(p[1]) {
        case 1:
            if(p.size()!=3 || state.section!=2 || p[2]>state.max_uses)return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
            state.uses=p[2];++result.uses;break;
        case 2:
            if(p.size()!=6 || state.section!=1)return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
            state.health=selected_get_float(p.data()+2);++result.health;break;
        case 3:
            if(p.size()!=51 || p[2]!=state.section || state.parent_life)return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
            for(unsigned i=0;i<12;++i)state.pose[i]=selected_get_float(p.data()+3+i*4);
            if(!initial_pose_rigid(state.pose))return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
            ++result.poses;break;
        case 4:
            if(p.size()!=6 || state.section!=2)return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
            state.condition=selected_get_float(p.data()+2);
            if(state.condition<0 || state.condition>1)return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
            ++result.condition;break;
        case 5: {
            if((p.size()!=18 && p.size()!=50) || state.section!=1)return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
            std::string killer;
            if (p.size()==50) {
                killer.assign(p.begin()+18,p.end());
                if (!coop_valid_identity(killer.c_str(),32) || state.dead)
                    return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
            }
            const bool transition=!state.dead;
            // A second death identity for a life already marked dead
            // cannot create another corpse or silently replace the first event.
            if(policy!=SelectedReplayPolicy::StableOnly && state.dead &&
                (state.level_death!=coop_world_wire::read32(p.data()+6) || state.game_death!=coop_world_wire::get(p.data()+10,8)))
                return reject(SelectedReplayError::ConflictingDeath,record.sequence,life);
            state.health=selected_get_float(p.data()+2);state.dead=1;
            state.level_death=coop_world_wire::read32(p.data()+6);state.game_death=coop_world_wire::get(p.data()+10,8);
            if(transition && policy!=SelectedReplayPolicy::StableOnly)result.deaths.push_back({life,record.sequence,state,killer});
            ++result.death;break;
        }
        default:return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
        }
        if(!state.valid())return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
        ++result.processed;
    }
    for(size_t i=0;i<result.rows.size();++i) {
        const auto& state=result.rows[i];
        if(state.dead!=baseline.rows[i].dead && policy==SelectedReplayPolicy::StableOnly)return reject(SelectedReplayError::LifecycleChange,last[i],state.life);
        if(state.section==1 && !state.dead && state.health<=0)return reject(SelectedReplayError::UnstableLife,last[i],state.life);
        if(compare_loaded_state(state,baseline.rows[i]))++result.changed;
        if(collect_state_writes && last[i]>after)result.state_write_indices.push_back(i);
    }
    failure={};out=std::move(result);return true;
}
// Protocol-13 first-range entry point keeps its original contract.
inline bool plan_selected_replay(const SelectedBaseline& baseline,const coop_world_wire::JournalRange& range,
    SelectedReplayPlan& out,SelectedReplayFailure& failure)
{
    return plan_selected_records(baseline,range,baseline.checkpoint.base_sequence,out,failure);
}

}
