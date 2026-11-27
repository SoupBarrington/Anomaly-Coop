#pragma once
#include "coop_selected_replay.h"
#include "coop_spawn_bundle.h"
#include "coop_classified_ready.h"
namespace coop_world {
struct BoundRetirement {
    uint32_t life,owner;
    bool online;
    uint32_t private_actor=0;
};
struct RootSpawnReplayPlan {
    SelectedReplayPlan selected;
    std::vector<SelectedSpawnBundle> spawns;
    std::vector<SelectedSpawnBundle> repeated;
    std::vector<SelectedSpawnBundle> activations;
    std::vector<SelectedState> offline;
    std::vector<StalkerVitals> stalkers;
    std::vector<StalkerPresence> presence;
    std::vector<BoundRetirement> retirements;
    std::vector<std::pair<uint32_t,uint32_t>> private_removals,offmap_removals;
    std::vector<StalkerBirth> stalker_births;
    std::vector<InventoryBirth> inventory_births;
    std::vector<GroundPresence> ground_presence;
    std::vector<StorageBox> boxes;
    std::vector<SquadChange> squads;
    std::vector<InventoryMove> inventory_moves;
    std::vector<InventoryGroundPose> ground_poses;
    std::vector<std::pair<uint32_t,InventoryState>> inventory_contents;
    std::vector<uint32_t> removed_offline;
    std::map<uint32_t,uint16_t> spawn_owners; // host life -> host ID in this window's catalog
    std::vector<uint32_t> retired_excluded;
    std::vector<SelectedState> removed_roots;
    // Host life -> (actor life, host numeric ID). Both are checked against the catalog.
    using ActorItems = std::map<uint32_t,std::pair<uint32_t,uint16_t>>;
    ActorItems actor_pickups,actor_drops;
};
// Opt-in planner. With a tracker, registry observations remain provisional
// across windows and only CRD1 completion can admit a new common life.
// Tracker/plan publication is transactional; neither is a runtime ACK.
template<class Range>
bool plan_root_spawn_records(const SelectedBaseline& baseline,const Range& range,uint64_t after,
    RootSpawnReplayPlan& out,SelectedReplayFailure& failure,BirthTracker* births=nullptr)
{
    const auto reject=[&](SelectedReplayError e,uint64_t seq=0,uint32_t life=0){failure={e,seq,life};return false;};
    if(!(range.checkpoint==baseline.checkpoint)||after<baseline.checkpoint.base_sequence||range.head<after||
        range.head-after!=range.records.size()||range.records.size()>coop_world_wire::journal_record_limit)return reject(SelectedReplayError::InvalidRange);
    if(births&&(!(births->scope()==baseline.checkpoint.scope)||births->last()>after))return reject(SelectedReplayError::InvalidRange);
    if(!range.records.empty() && std::all_of(range.records.begin(),range.records.end(),
        [](const JournalRecord& row){return row.kind==JournalKind::State;})) {
        RootSpawnReplayPlan states;
        if(!plan_selected_records(baseline,range,after,states.selected,failure,SelectedReplayPolicy::PlanOwnership,true))return false;
        out=std::move(states);
        return true;
    }
    BirthTracker next;if(births)next=*births;
    coop_world_wire::JournalRange empty{baseline.checkpoint,baseline.checkpoint.base_sequence,{}};
    SelectedReplayPlan initial;
    if(!plan_selected_replay(baseline,empty,initial,failure))return false;
    RootSpawnReplayPlan plan;plan.selected=initial;plan.selected.head=range.head;
    SelectedBaseline current=baseline;std::set<uint16_t> host_ids;std::set<uint32_t> born;size_t bytes=0;
    for(size_t i=0;i<range.records.size();++i) {
        const auto& record=range.records[i];const auto life=static_cast<uint32_t>(record.life);
        if(record.sequence!=after+i+1||!coop_world_wire::journal_record_shape(record)||
            record.payload.size()>coop_world_wire::journal_payload_limit-bytes)return reject(SelectedReplayError::InvalidRange,record.sequence,life);
        bytes+=record.payload.size();
    }
    for(size_t i=0;i<range.records.size();++i) {
        auto record=range.records[i];const auto life=static_cast<uint32_t>(record.life);
        if(births) {
            if(record.kind==JournalKind::RegistryAdd||record.kind==JournalKind::RegistryParent||record.kind==JournalKind::RegistryRemove) {
                const bool known=next.known(life);
                const bool was_offline=next.offline_selected(life);
                bool removed_common=false;
                if(!next.observe(baseline.checkpoint.scope,record,&removed_common))return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                if(removed_common && was_offline) {
                    if(record.parent_life || std::any_of(current.rows.begin(),current.rows.end(),
                        [&](const SelectedState& state){return state.life==life;}))return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                    plan.removed_offline.push_back(life);
                } else if(removed_common) {
                    const auto row=std::find_if(current.rows.begin(),current.rows.end(),[&](const SelectedState& s){return s.life==life;});
                    if(row==current.rows.end()||(row->section!=1&&row->section!=2)||row->parent_life!=record.parent_life||born.count(life))return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                    for(const auto& parent:plan.selected.parents)if(parent.before.life==life)return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                    plan.removed_roots.push_back(*row);current.rows.erase(row);
                } else if(known&&record.kind==JournalKind::RegistryRemove)plan.retired_excluded.push_back(life);
                ++plan.selected.processed;continue;
            }
            if(record.kind==JournalKind::Squad) {
                SquadChange change;
                if(record.parent_life || !decode_squad(life,record.payload,change) ||
                    !next.squad_change(baseline.checkpoint.scope,record.sequence,change))
                    return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                plan.squads.push_back(std::move(change));++plan.selected.processed;continue;
            }
            if(record.kind==JournalKind::StorageBox) {
                StorageBox box;
                if(record.parent_life || !decode_box(life,record.payload,box) ||
                    !next.box_state(baseline.checkpoint.scope,record.sequence,box))return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                plan.boxes.push_back(std::move(box));++plan.selected.processed;continue;
            }
            if(record.kind==JournalKind::GroundPresence) {
                GroundPresence event;
                if(record.parent_life || !decode_ground_presence(life,record.payload,event) ||
                    !next.ground_presence(baseline.checkpoint.scope,record.sequence,event))
                    return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                plan.ground_presence.push_back(std::move(event));++plan.selected.processed;continue;
            }
            if(record.kind==JournalKind::InventoryGroundPose) {
                InventoryGroundPose pose;
                if(record.parent_life || !decode_ground_pose(life,record.payload,pose) ||
                    !next.inventory_contents(baseline.checkpoint.scope,record.sequence,life,0))
                    return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                plan.ground_poses.push_back(pose);++plan.selected.processed;continue;
            }
            if(record.kind==JournalKind::InventoryContents) {
                InventoryState state;size_t size=0;
                const auto owner=static_cast<uint32_t>(record.parent_life);
                if(!read_inventory_state(record.payload.data(),record.payload.size(),state,size) ||
                    size!=record.payload.size() || state.life!=life ||
                    !next.inventory_contents(baseline.checkpoint.scope,record.sequence,life,owner))
                    return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                plan.inventory_contents.emplace_back(owner,std::move(state));++plan.selected.processed;continue;
            }
            if(record.kind==JournalKind::InventoryMove) {
                InventoryMove move;bool hidden=false;
                if(!decode_inventory_move(life,uint32_t(record.parent_life),record.payload,move) ||
                    !next.move_inventory(baseline.checkpoint.scope,record.sequence,move,&hidden))
                    return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                if(hidden)plan.retirements.push_back({life,move.from,true,move.to});
                else plan.inventory_moves.push_back(std::move(move));
                ++plan.selected.processed;continue;
            }
            if(record.kind==JournalKind::InventoryBirth) {
                InventoryBirth birth;
                if(!decode_inventory_birth(life,uint32_t(record.parent_life),record.payload,birth) ||
                    !next.introduce_inventory(baseline.checkpoint.scope,record.sequence,birth))
                    return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                plan.inventory_births.push_back(std::move(birth));++plan.selected.processed;continue;
            }
            if(record.kind==JournalKind::StalkerBirth) {
                StalkerBirth birth;
                if(record.parent_life || !decode_stalker_birth(life,record.payload,birth) ||
                    !next.introduce_stalker(baseline.checkpoint.scope,record.sequence,birth))
                    return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                plan.stalker_births.push_back(std::move(birth));++plan.selected.processed;continue;
            }
            if(record.kind==JournalKind::BoundRemove) {
                if(record.payload.size()==2 && record.payload[0]==3) {
                    if(!next.offmap_remove(baseline.checkpoint.scope,record))return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                    plan.offmap_removals.emplace_back(life,uint32_t(record.parent_life));++plan.selected.processed;continue;
                }
                if(record.payload.size()==2 && record.payload[0]==2) {
                    if(!next.private_remove(baseline.checkpoint.scope,record))return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                    plan.private_removals.emplace_back(life,uint32_t(record.parent_life));++plan.selected.processed;continue;
                }
                if(!next.bound_remove(baseline.checkpoint.scope,record))
                    return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                const auto owner=static_cast<uint32_t>(record.parent_life);
                const auto row=std::find_if(current.rows.begin(),current.rows.end(),[&](const SelectedState& s){return s.life==life;});
                if(row!=current.rows.end()) {
                    if(!owner || row->section!=2 || row->parent_life!=owner || !record.payload[1])
                        return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                    current.rows.erase(row);
                }
                plan.retirements.push_back({life,owner,record.payload[1]!=0});++plan.selected.processed;continue;
            }
            if(record.kind==JournalKind::StalkerPresence) {
                StalkerPresence event;
                if(record.parent_life || !decode_presence(life,record.payload,event) ||
                    !next.stalker_presence(baseline.checkpoint.scope,record.sequence,event))
                    return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                if(event.online) {
                    if(std::any_of(current.rows.begin(),current.rows.end(),[&](const SelectedState& s){return s.parent_life==life;}))
                        return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                    current.rows.insert(current.rows.end(),event.medicine.begin(),event.medicine.end());
                    std::sort(current.rows.begin(),current.rows.end(),[](const SelectedState& a,const SelectedState& b){return a.life<b.life;});
                } else {
                    current.rows.erase(std::remove_if(current.rows.begin(),current.rows.end(),
                        [&](const SelectedState& s){return s.parent_life==life;}),current.rows.end());
                }
                plan.presence.push_back(std::move(event));++plan.selected.processed;continue;
            }
            if(record.kind==JournalKind::StalkerVitals) {
                StalkerVitals event;
                if(record.parent_life || !decode_stalker_vitals(life,record.payload,event) ||
                    !next.stalker_vitals(baseline.checkpoint.scope,record.sequence,event))
                    return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                plan.stalkers.push_back(std::move(event));++plan.selected.processed;continue;
            }
            if(record.kind==JournalKind::CreatureOffline) {
                const auto row=std::find_if(current.rows.begin(),current.rows.end(),[&](const SelectedState& s){return s.life==life;});
                if(row==current.rows.end() || row->parent_life || record.parent_life ||
                    record.payload!=std::vector<uint8_t>{1,row->section} || !next.park_selected(baseline.checkpoint.scope,record.sequence,life,row->section))
                    return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                plan.offline.push_back(*row);current.rows.erase(row);
                ++plan.selected.processed;continue;
            }
            if(record.kind==JournalKind::ActorPickup || record.kind==JournalKind::ActorDrop) {
                const bool pickup=record.kind==JournalKind::ActorPickup;
                const auto actor=static_cast<uint32_t>(record.parent_life);
                if(!next.actor_transfer(baseline.checkpoint.scope,record.sequence,life,actor,pickup))
                    return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                if(pickup) {
                    const auto row=std::find_if(current.rows.begin(),current.rows.end(),[&](const SelectedState& s){return s.life==life;});
                    if(row==current.rows.end() || row->section!=2 || row->parent_life || record.payload.size()!=2)
                        return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
                    const auto id=static_cast<uint16_t>(coop_world_wire::get(record.payload.data(),2));
                    plan.actor_pickups.emplace(life,std::make_pair(actor,id));
                    plan.removed_roots.push_back(*row);current.rows.erase(row);
                    ++plan.selected.processed;continue;
                }
                SelectedSpawnBundle bundle;
                if(!decode_spawn_bundle(record.payload.data(),record.payload.size(),bundle) ||
                    bundle.descriptor.state.section!=2 || bundle.descriptor.domain!=ObjectDomain::CommonItem ||
                    bundle.descriptor.state.parent_life || bundle.descriptor.state.life!=life)
                    return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
                plan.actor_drops.emplace(life,std::make_pair(actor,bundle.descriptor.host_id));
                record.kind=JournalKind::Spawn;record.parent_life=0;
            } else if(record.kind==JournalKind::SelectedReady) {
                ClassifiedReady ready;bool common=false;
                if(next.known(life)) {
                    if(!decode_classified_ready(record,ready)||!next.repeat(baseline.checkpoint.scope,record.sequence,ready.state,ready.domain))
                        return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                    if(common_domain(ready.domain)) {
                        const auto row=std::find_if(current.rows.begin(),current.rows.end(),[&](const SelectedState& s){return s.life==life;});
                        SelectedSpawnBundle bundle;
                        // Re-materialization cannot smuggle a death transition.
                        if(!decode_spawn_bundle(ready.spawn_bundle.data(),ready.spawn_bundle.size(),bundle))
                            return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
                        if(row==current.rows.end()) {
                            if(!selected_common(ready.domain,ready.state.section) || ready.state.parent_life ||
                                current.rows.size()>=65535 || !born.insert(life).second)
                                return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                            const auto insertion=std::lower_bound(current.rows.begin(),current.rows.end(),life,
                                [](const SelectedState& s,uint32_t key){return s.life<key;});
                            current.rows.insert(insertion,ready.state);
                            plan.activations.push_back(std::move(bundle));
                        } else {
                            if(row->dead!=ready.state.dead || row->level_death!=ready.state.level_death || row->game_death!=ready.state.game_death)
                                return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                            *row=ready.state;plan.repeated.push_back(std::move(bundle));
                        }
                    }
                    ++plan.selected.processed;continue;
                }
                if(!admit_classified_ready(baseline.checkpoint.scope,record,next,ready,common))return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
                if(!common){++plan.selected.processed;continue;}
                record.kind=JournalKind::Spawn;record.parent_life=ready.state.parent_life;record.payload=std::move(ready.spawn_bundle);
            } else if(record.kind==JournalKind::Spawn) {
                // CRD1 mode requires an observed registration and classification.
                return reject(SelectedReplayError::UnsupportedKind,record.sequence,life);
            }
        }
        if(record.kind==JournalKind::Spawn) {
            SelectedSpawnBundle spawn;
            if(!decode_spawn_bundle(record.payload.data(),record.payload.size(),spawn)||(spawn.descriptor.state.section!=1&&spawn.descriptor.state.section!=2)||
                record.parent_life!=spawn.descriptor.state.parent_life||spawn.descriptor.state.life!=life)return reject(SelectedReplayError::InvalidPayload,record.sequence,life);
            if(current.rows.size()>=65535||!host_ids.insert(spawn.descriptor.host_id).second||
                std::any_of(current.rows.begin(),current.rows.end(),[&](const SelectedState& s){return s.life==life;}))return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
            born.insert(life);current.rows.push_back(spawn.descriptor.state);
            std::sort(current.rows.begin(),current.rows.end(),[](const SelectedState& a,const SelectedState& b){return a.life<b.life;});
            plan.spawns.push_back(std::move(spawn));++plan.selected.processed;continue;
        }
        // Ownership on a newly created life needs an ordered runtime writer;
        // this first path permits only subsequent scalar/root-pose state.
        if(record.kind==JournalKind::Parent&&born.count(life))return reject(SelectedReplayError::UnsupportedKind,record.sequence,life);
        // Health may reach zero immediately before the completed death record.
        // Validate contiguous State records as one unit, preserving lifecycle
        // and ownership barriers instead of rejecting a valid intermediate state.
        size_t end=i;
        if(record.kind==JournalKind::State)
            while(end+1<range.records.size()&&range.records[end+1].kind==JournalKind::State)++end;
        coop_world_wire::JournalRange one{range.checkpoint,range.records[end].sequence,{}};
        one.records.assign(range.records.begin()+i,range.records.begin()+end+1);SelectedReplayPlan step;
        if(!plan_selected_records(current,one,record.sequence-1,step,failure,SelectedReplayPolicy::PlanOwnership))return false;
        i=end;
        if(births)for(const auto& parent:step.parents)
            if(!next.parent(baseline.checkpoint.scope,parent.sequence,parent.before.life,parent.before.parent_life,parent.after.parent_life))
                return reject(SelectedReplayError::LifecycleChange,record.sequence,life);
        current.rows=std::move(step.rows);plan.selected.processed+=step.processed;
        plan.selected.poses+=step.poses;plan.selected.health+=step.health;plan.selected.uses+=step.uses;
        plan.selected.condition+=step.condition;plan.selected.death+=step.death;
        plan.selected.parents.insert(plan.selected.parents.end(),step.parents.begin(),step.parents.end());
        plan.selected.deaths.insert(plan.selected.deaths.end(),step.deaths.begin(),step.deaths.end());
    }
    for(const auto& state:current.rows) {
        const auto previous=std::find_if(baseline.rows.begin(),baseline.rows.end(),[&](const SelectedState& s){return s.life==state.life;});
        if(previous==baseline.rows.end()||compare_loaded_state(state,*previous))++plan.selected.changed;
    }
    plan.selected.rows=std::move(current.rows);failure={};out=std::move(plan);if(births)*births=std::move(next);return true;
}
}
