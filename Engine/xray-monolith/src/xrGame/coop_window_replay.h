#pragma once
#include "coop_journal_window.h"
#include "coop_selected_replay.h"
#include "coop_spawn_replay.h"
#include <memory>

namespace coop_world_wire {
// Bounded fragmented CJR2 reception. Completion is never an application ACK.
class JournalWindowReceiver {
    SnapshotCheckpoint expected_;
    uint64_t after_=0;
    size_t size_=0;
    uint32_t crc_=0;
    bool begun_=false,failed_=false,complete_=false;
    std::vector<uint8_t> bytes_;
    bool reject(){failed_=true;complete_=false;return false;}
public:
    void clear(){*this=JournalWindowReceiver{};}
    bool complete()const{return complete_;}
    bool failed()const{return failed_;}
    size_t received()const{return bytes_.size();}
    bool begin(const SnapshotCheckpoint& cp,uint64_t after,size_t size,uint32_t crc) {
        if(failed_ || begun_ || !cp.valid() || after<cp.base_sequence || size<journal_window_header_bytes || size>journal_window_limit)return reject();
        expected_=cp;after_=after;size_=size;crc_=crc;begun_=true;return true;
    }
    bool append(size_t offset,const uint8_t* bytes,size_t size) {
        if(failed_ || !begun_ || complete_ || !bytes || !size || size>4096 || offset>bytes_.size())return reject();
        if(offset<bytes_.size()) {
            if(size>bytes_.size()-offset || !std::equal(bytes,bytes+size,bytes_.begin()+offset))return reject();
            return true;
        }
        if(size>size_-bytes_.size())return reject();
        bytes_.insert(bytes_.end(),bytes,bytes+size);return true;
    }
    bool finish(JournalWindow& out) {
        if(failed_ || !begun_ || complete_ || bytes_.size()!=size_ || checksum(bytes_.data(),bytes_.size())!=crc_)return reject();
        JournalWindow result;
        if(!decode_journal_window(bytes_.data(),bytes_.size(),expected_,after_,result))return reject();
        out=std::move(result);complete_=true;return true;
    }
};
}

namespace coop_world {
// CRD1-capable opt-in receiver. A new baseline owns both the selected state
// and registry lifetime tracker. Never reuse either across mirror worlds.
using ExternalTerrainReference=bool (*)(const SelectedSpawnBundle&,uint16_t);
class ClassifiedWindowReplay {
    ExternalTerrainReference external_terrain_=nullptr;
    ResolveStorageBox is_box_=nullptr;
    SelectedBaseline state_;
    BirthTracker births_;
    using Catalog = std::vector<SnapshotID>;
    std::shared_ptr<const Catalog> catalog_;
    SelectedBaseline next_state_;
    BirthTracker next_births_;
    std::shared_ptr<const Catalog> next_catalog_;
    uint64_t next_head_=0;
    bool pending_apply_=false,needs_completion_=false;
    uint64_t applied_=0;
    bool active_=false,failed_=false;
    bool prepare_catalog(uint64_t head, RootSpawnReplayPlan& plan, const BirthTracker& births,
        SelectedReplayFailure& failure)
    {
        Catalog catalog=*catalog_;
        for(const auto& change:plan.squads) {
            if(change.op==SquadOp::Member)continue;
            auto row=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==change.life;});
            if(change.op==SquadOp::Birth && row==catalog.end()) {
                catalog.push_back({change.host_id,65535,change.life,ObjectDomain::CommonOther,change.section,change.online});
            } else {
                if(row==catalog.end() || row->parent!=65535 ||
                    (change.op!=SquadOp::Retire && (row->section!=change.section || row->local!=change.host_id)) ||
                    (change.op==SquadOp::Birth ? (row->domain!=ObjectDomain::OtherMap || row->online) : row->domain!=ObjectDomain::CommonOther)) {
                    failure={SelectedReplayError::LifecycleChange,head,change.life};failed_=true;return false;
                }
                if(change.op==SquadOp::Retire)catalog.erase(row);
                else {row->domain=ObjectDomain::CommonOther;row->online=change.online;}
            }
        }
        for(const auto& box:plan.boxes)if(box.birth)
            catalog.push_back({box.host_id,65535,box.life,ObjectDomain::CommonOther,box.section,true});
        for(const auto& move:plan.inventory_moves) {
            auto find=[&](uint32_t life){return std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==life;});};
            const auto item=find(move.life),from=find(move.from),to=find(move.to);
            if(item==catalog.end() || (move.from && from==catalog.end()) || (move.to && to==catalog.end()) ||
                item->parent!=(move.from?from->local:65535)) {
                failure={SelectedReplayError::LifecycleChange,head,move.life};failed_=true;return false;
            }
            item->parent=move.to?to->local:65535;
        }
        for(const auto& event:plan.ground_presence) {
            const auto row=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==event.life;});
            if(row==catalog.end() || row->local!=event.host_id || row->domain!=ObjectDomain::CommonItem || row->parent!=65535 ||
                row->online==event.online || selected_kind(row->section.c_str()) || (event.online && row->section!=event.wake.item.section)) {
                failure={SelectedReplayError::LifecycleChange,head,event.life};failed_=true;return false;
            }
            row->online=event.online;
        }
        for(const auto& birth:plan.inventory_births) {
            uint16_t owner=65535;
            if(birth.owner) {
                const auto row=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==birth.owner;});
                if(row==catalog.end()){failure={SelectedReplayError::LifecycleChange,head,birth.owner};failed_=true;return false;}
                owner=row->local;
            }
            const auto old=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==birth.item.life;});
            if(birth.private_actor) {
                const auto actor=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==birth.private_actor && r.domain==ObjectDomain::Actor;});
                if(actor==catalog.end() || old==catalog.end() || old->parent!=actor->local || old->domain!=ObjectDomain::Personal ||
                    old->local!=birth.item.host_id || old->section!=birth.item.section) {
                    failure={SelectedReplayError::LifecycleChange,head,birth.item.life};failed_=true;return false;
                }
                catalog.erase(old);
            } else if(old!=catalog.end()) {
                if(old->domain!=ObjectDomain::OtherMap || old->parent!=65535 || old->online || birth.owner ||
                    old->local!=birth.item.host_id || old->section!=birth.item.section) {
                    failure={SelectedReplayError::LifecycleChange,head,birth.item.life};failed_=true;return false;
                }
                catalog.erase(old);
            }
            catalog.push_back({birth.item.host_id,owner,birth.item.life,ObjectDomain::CommonItem,birth.item.section,true});
        }
        for(const auto& birth:plan.stalker_births) {
            if(!admit_map_stalker(catalog,stalker_catalog_tree(birth))) {
                failure={SelectedReplayError::LifecycleChange,head,birth.life};failed_=true;return false;
            }
        }
        for(const auto& change:plan.retirements) {
            const auto row=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==change.life;});
            if(row==catalog.end()){failure={SelectedReplayError::LifecycleChange,head,change.life};failed_=true;return false;}
            if(change.private_actor) {
                const auto actor=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==change.private_actor && r.domain==ObjectDomain::Actor;});
                if(actor==catalog.end() || row->domain!=ObjectDomain::CommonItem) {
                    failure={SelectedReplayError::LifecycleChange,head,change.life};failed_=true;return false;
                }
                row->domain=ObjectDomain::Personal;row->parent=actor->local;
            } else catalog.erase(row);
        }
        for(const auto* removals:{&plan.private_removals,&plan.offmap_removals})for(const auto& removed:*removals)
            catalog.erase(std::remove_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==removed.first;}),catalog.end());
        for(const auto& change:plan.presence) {
            const auto root=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==change.life;});
            if(root==catalog.end()){failure={SelectedReplayError::LifecycleChange,head,change.life};failed_=true;return false;}
            root->online=change.online;
            for(auto& row:catalog)if(row.parent==root->local)row.online=change.online;
        }
        for(const auto life:plan.retired_excluded)
            catalog.erase(std::remove_if(catalog.begin(),catalog.end(),[&](const SnapshotID& row){return row.life==life;}),catalog.end());
        for(const auto life:plan.removed_offline) {
            const auto row=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& item){return item.life==life;});
            if(row==catalog.end() || row->online || row->parent!=65535 || !selected_common(row->domain,selected_kind(row->section.c_str()))) {
                failure={SelectedReplayError::LifecycleChange,head,life};failed_=true;return false;
            }
            catalog.erase(row);
        }
        for(const auto* transfers:{&plan.actor_pickups,&plan.actor_drops}) {
            const bool pickup=transfers==&plan.actor_pickups;
            for(const auto& transfer:*transfers) {
                const auto actor=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==transfer.second.first;});
                const auto item=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==transfer.first;});
                if(actor==catalog.end() || actor->domain!=ObjectDomain::Actor || !actor->online || actor->parent!=65535 ||
                    (pickup && item==catalog.end()) || (item!=catalog.end() && (!item->online || !shared_consumable(item->section.c_str()) ||
                    item->local!=transfer.second.second || item->domain!=(pickup?ObjectDomain::CommonItem:ObjectDomain::Personal) ||
                    item->parent!=(pickup?65535:actor->local)))) {
                    failure={SelectedReplayError::LifecycleChange,head,transfer.first};failed_=true;return false;
                }
                if(pickup){item->domain=ObjectDomain::Personal;item->parent=actor->local;}
                else if(item!=catalog.end())catalog.erase(item);
            }
        }
        for(const auto& state:plan.removed_roots)if(!plan.actor_pickups.count(state.life))
            catalog.erase(std::remove_if(catalog.begin(),catalog.end(),[&](const SnapshotID& row){return row.life==state.life;}),catalog.end());
        const auto references_present=[&](const SelectedSpawnBundle& bundle) {
            if(bundle.navigation_lives.empty())return true;
            size_t matched=0;
            for(const auto& row:catalog) {
                const auto ref=bundle.navigation_lives.find(row.local);
                if(ref==bundle.navigation_lives.end())continue;
                if(ref->second!=row.life || row.parent!=65535)return false;
                if(row.domain!=ObjectDomain::CommonOther && (row.domain!=ObjectDomain::OtherMap || row.online ||
                    !external_terrain_ || !external_terrain_(bundle,row.local)))return false;
                ++matched;
            }
            return matched==bundle.navigation_lives.size();
        };
        for(const auto& spawn:plan.spawns) {
            SelectedSpawnPlan admission;SpawnAdmissionError error;
            // A CommonOther candidate is checked against the native CInventoryBox before insertion.
            const auto storage_owner=[&](uint32_t life) {
                return std::any_of(catalog.begin(),catalog.end(),[&](const SnapshotID& r) {
                    return r.life==life && (r.domain==ObjectDomain::CommonCreature ||
                        (r.domain==ObjectDomain::CommonOther && births.verified_box(state_.checkpoint.scope,life))) && r.parent==65535 && r.online;
                });
            };
            if(!references_present(spawn) || !plan_selected_spawn(catalog,{},spawn.descriptor,storage_owner,admission,error)) {
                failure={SelectedReplayError::LifecycleChange,head,spawn.descriptor.state.life};failed_=true;return false;
            }
            if(spawn.descriptor.state.parent_life)
                plan.spawn_owners.emplace(spawn.descriptor.state.parent_life,admission.catalog.back().parent);
            catalog=std::move(admission.catalog);
        }
        for(const auto& state:plan.offline) {
            const auto row=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==state.life;});
            if(row==catalog.end() || !row->online || !selected_common(row->domain,state.section) || row->parent!=65535 ||
                selected_kind(row->section.c_str())!=state.section) {
                failure={SelectedReplayError::LifecycleChange,head,state.life};failed_=true;return false;
            }
            row->online=false;
        }
        for(const auto& bundle:plan.activations) {
            const auto& d=bundle.descriptor;
            const auto row=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==d.state.life;});
            if(row==catalog.end() || row->online || row->local!=d.host_id ||
                (!selected_common(row->domain,d.state.section) && row->domain!=ObjectDomain::OtherMap) ||
                row->parent!=65535 || row->section!=d.section_name() || !references_present(bundle)) {
                failure={SelectedReplayError::LifecycleChange,head,d.state.life};failed_=true;return false;
            }
            row->domain=d.domain;row->online=true;
        }
        for(const auto& bundle:plan.repeated) {
            const auto& repeat=bundle.descriptor;
            const auto row=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==repeat.state.life;});
            if(row==catalog.end()||row->local!=repeat.host_id||row->domain!=repeat.domain||row->section!=repeat.section_name()||!row->online||!references_present(bundle)) {
                failure={SelectedReplayError::LifecycleChange,head,repeat.state.life};failed_=true;return false;
            }
        }
        for(const auto& parent:plan.selected.parents) {
            auto row=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==parent.before.life;});
            uint16_t owner=65535;
            if(parent.after.parent_life) {
                const auto found=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==parent.after.parent_life;});
                if(found==catalog.end()){failure={SelectedReplayError::LifecycleChange,parent.sequence,parent.before.life};failed_=true;return false;}
                owner=found->local;
            }
            if(row==catalog.end()){failure={SelectedReplayError::LifecycleChange,parent.sequence,parent.before.life};failed_=true;return false;}
            row->parent=owner;
        }
        if(!validate_snapshot_ids(catalog)){failure={SelectedReplayError::LifecycleChange,head,0};failed_=true;return false;}
        next_catalog_=std::make_shared<Catalog>(std::move(catalog));
        return true;
    }
public:
    void clear(){*this=ClassifiedWindowReplay{};}
    bool active()const{return active_;}
    bool failed()const{return failed_;}
    uint64_t applied()const{return applied_;}
    size_t pending()const{return births_.pending();}
    bool applying()const{return pending_apply_;}
    uint64_t prepared_head()const{return next_head_;}
    const SelectedBaseline& state()const{return state_;}
    bool begin(const SelectedBaseline& baseline,const std::vector<SnapshotID>& catalog,ResolveStorageBox is_box=nullptr,SquadSection is_squad=nullptr,ExternalTerrainReference terrain=nullptr) {
        is_box_=is_box;external_terrain_=terrain;
        if(active_||failed_)return false;
        BirthTracker births;
        coop_world_wire::JournalRange empty{baseline.checkpoint,baseline.checkpoint.base_sequence,{}};
        RootSpawnReplayPlan plan;SelectedReplayFailure failure;
        if(!births.begin(baseline.checkpoint.scope,catalog,baseline.checkpoint.base_sequence,is_box,is_squad)||
            !plan_root_spawn_records(baseline,empty,baseline.checkpoint.base_sequence,plan,failure,&births)) {failed_=true;return false;}
        // A baseline row must refer to the exact common, online catalog life.
        for(const auto& state:baseline.rows) {
            const auto row=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.life==state.life;});
            if(row==catalog.end()||!row->online||
                (state.section==1?(row->domain!=ObjectDomain::CommonCreature||selected_kind(row->section.c_str())!=1):
                                 (row->domain!=ObjectDomain::CommonItem||!shared_consumable(row->section.c_str())))) {failed_=true;return false;}
            uint32_t parent=0;
            if(row->parent!=65535) {
                const auto owner=std::find_if(catalog.begin(),catalog.end(),[&](const SnapshotID& r){return r.local==row->parent;});
                if(owner==catalog.end()){failed_=true;return false;}
                parent=owner->life;
            }
            if(state.parent_life!=parent){failed_=true;return false;}
        }
        state_=baseline;births_=std::move(births);catalog_=std::make_shared<Catalog>(catalog);applied_=baseline.checkpoint.base_sequence;active_=true;return true;
    }
    template<class Writer>
    bool prepare(const coop_world_wire::JournalWindow& window,Writer write,SelectedReplayFailure& failure) {
        if(!active_||failed_||pending_apply_||window.after!=applied_) {
            failure={SelectedReplayError::InvalidRange,window.after,0};failed_=true;return false;
        }
        auto births=births_;RootSpawnReplayPlan plan;
        if(!plan_root_spawn_records(state_,window,window.after,plan,failure,&births)){failed_=true;return false;}
        // These records only modify the state of existing lives. The planner
        // still validates their payload, owner, sequence and life against the tracker.
        const bool same_catalog=std::all_of(window.records.begin(),window.records.end(),[](const JournalRecord& r) {
            return r.kind==JournalKind::State || r.kind==JournalKind::StalkerVitals ||
                r.kind==JournalKind::InventoryGroundPose || r.kind==JournalKind::InventoryContents;
        });
        if(same_catalog)next_catalog_=catalog_;
        else if(!prepare_catalog(window.head,plan,births,failure))return false;
        // A writer failure can leave runtime objects registered. The session
        // must unload; neither the sequence nor provisional metadata commits.
        if(!write(static_cast<const RootSpawnReplayPlan&>(plan))) {
            failure={SelectedReplayError::WriterFailed,window.head,0};failed_=true;return false;
        }
        next_births_=std::move(births);next_state_.checkpoint=state_.checkpoint;
        next_state_.rows=std::move(plan.selected.rows);next_head_=window.head;pending_apply_=true;needs_completion_=!plan.retirements.empty() || !plan.removed_roots.empty() || !plan.offline.empty() ||
            std::any_of(plan.ground_presence.begin(),plan.ground_presence.end(),[](const GroundPresence& p){return !p.online;}) ||
            std::any_of(plan.presence.begin(),plan.presence.end(),[](const StalkerPresence& p){return !p.online;});failure={};return true;
    }
    // Caller has verified completion of every queued runtime deletion.
    bool commit() {
        if(!pending_apply_||failed_)return false;
        births_=std::move(next_births_);catalog_=std::move(next_catalog_);state_=std::move(next_state_);applied_=next_head_;
        pending_apply_=false;needs_completion_=false;return true;
    }
    template<class Writer>
    bool apply(const coop_world_wire::JournalWindow& window,Writer write,SelectedReplayFailure& failure) {
        if(!prepare(window,write,failure))return false;
        // The convenience API cannot acknowledge deferred destruction.
        if(needs_completion_){failure={SelectedReplayError::WriterFailed,window.head,0};failed_=true;return false;}
        return commit();
    }
};
// A transport window may outlive several native actions, including deferred
// net_Destroy. Only publish its final head after all actions have completed.
class OrderedWindowReplay {
    using Window = coop_world_wire::JournalWindow;
    ClassifiedWindowReplay committed_, staged_;
    std::vector<Window> phases_;
    size_t current_ = 0, checked_ = 0;
    bool validating_ = false;
    bool failed_ = false;

    bool validate_next(SelectedReplayFailure& failure) {
        const auto accept = [](const RootSpawnReplayPlan&) { return true; };
        if (!staged_.prepare(phases_[checked_], accept, failure) || !staged_.commit()) {
            failed_ = true;
            return false;
        }
        if (++checked_ == phases_.size()) {
            staged_ = committed_;
            validating_ = false;
        }
        return true;
    }

    static std::vector<size_t> phase_ends(const Window& window) {
        std::vector<size_t> ends;
        std::set<uint32_t> ready, changed;
        bool removal = false;
        for (size_t i = 0; i < window.records.size(); ++i) {
            const auto& record = window.records[i];
            const auto life = static_cast<uint32_t>(record.life);
            // The native writer admits a life under its original owner. A
            // removal must see the preceding pose/parent in the runtime. A
            // subsequent admission can also reuse the removed numeric ID.
            if(i && record.kind!=window.records[i-1].kind &&
                (record.kind==JournalKind::StalkerVitals || window.records[i-1].kind==JournalKind::StalkerVitals ||
                 record.kind==JournalKind::InventoryGroundPose || window.records[i-1].kind==JournalKind::InventoryGroundPose ||
                 record.kind==JournalKind::InventoryContents || window.records[i-1].kind==JournalKind::InventoryContents) &&
                (ends.empty() || ends.back()!=i)) {
                ends.push_back(i);ready.clear();changed.clear();removal=false;
            }
            if(record.kind==JournalKind::ActorPickup || record.kind==JournalKind::ActorDrop || record.kind==JournalKind::CreatureOffline || record.kind==JournalKind::StalkerPresence || record.kind==JournalKind::BoundRemove || record.kind==JournalKind::StalkerBirth || record.kind==JournalKind::InventoryBirth || record.kind==JournalKind::InventoryMove || record.kind==JournalKind::StorageBox || record.kind==JournalKind::Squad || record.kind==JournalKind::GroundPresence) {
                if(i && (ends.empty() || ends.back()!=i))ends.push_back(i);
                if(i+1<window.records.size())ends.push_back(i+1);
                ready.clear();changed.clear();removal=false;
                continue;
            }
            const bool dependent =
                (record.kind == JournalKind::Parent && ready.count(life)) ||
                (record.kind == JournalKind::RegistryRemove && (ready.count(life) || changed.count(life))) ||
                (record.kind == JournalKind::SelectedReady && (removal || ready.count(life) || changed.count(life)));
            if (dependent) {
                ends.push_back(i);
                ready.clear();
                changed.clear();
                removal = false;
            }
            if (record.kind == JournalKind::SelectedReady) ready.insert(life);
            if (record.kind == JournalKind::State || record.kind == JournalKind::Parent) changed.insert(life);
            if (record.kind == JournalKind::RegistryRemove) removal = true;
        }
        ends.push_back(window.records.size());
        return ends;
    }
public:
    void clear() { *this = OrderedWindowReplay{}; }
    bool active() const { return committed_.active(); }
    bool applying() const { return !failed_ && (committed_.applying() || !phases_.empty()); }
    uint64_t applied() const { return committed_.applied(); }
    const SelectedBaseline& state() const { return committed_.state(); }
    size_t phase_count() const { return phases_.empty() ? 1 : phases_.size(); }
    bool begin(const SelectedBaseline& baseline, const std::vector<SnapshotID>& catalog,ResolveStorageBox is_box=nullptr,SquadSection is_squad=nullptr,ExternalTerrainReference terrain=nullptr) {
        return !failed_ && committed_.begin(baseline, catalog,is_box,is_squad,terrain);
    }

    template<class Writer>
    bool prepare(const Window& window, Writer write, SelectedReplayFailure& failure, bool defer_phases=false) {
        if (failed_ || !active() || applying() || window.after != applied() ||
            !coop_world_wire::journal_window_shape(window)) {
            failure = {SelectedReplayError::InvalidRange, window.after, 0};
            failed_ = true;
            return false;
        }
        const auto ends = phase_ends(window);
        if (ends.size() == 1) return committed_.prepare(window, write, failure);

        size_t start = 0;
        for (const size_t end : ends) {
            Window phase{window.checkpoint, window.after + start, window.after + end, {}};
            phase.records.assign(window.records.begin() + start, window.records.begin() + end);
            phases_.push_back(std::move(phase));
            start = end;
        }
        staged_ = committed_;
        current_ = checked_ = 0;
        validating_ = true;
        if (defer_phases) return true;
        while (validating_) if (!validate_next(failure)) return false;
        if (staged_.prepare(phases_.front(), write, failure)) return true;
        failed_ = true;
        return false;
    }

    // A later invalid record must reject the entire window before its first
    // native write. Each completed phase is also a safe point to yield.
    // -1: unload, 0: resume next frame, 1: ACK the complete window.
    template<class Writer, class Poll, class Budget>
    int advance(Writer write, Poll finish_removals, SelectedReplayFailure& failure, Budget can_start_phase) {
        if(failed_)return -1;
        while (validating_) {
            if (!can_start_phase()) return 0;
            if (!validate_next(failure)) return -1;
        }
        auto& replay = phases_.empty() ? committed_ : staged_;
        while (applying()) {
            if (!replay.applying()) {
                if (!can_start_phase()) return 0;
                if (!replay.prepare(phases_[current_], write, failure)) break;
            }
            const int result = finish_removals();
            if (result == 0) return 0;
            if (result < 0 || !replay.commit()) {
                failure = {SelectedReplayError::WriterFailed, replay.prepared_head(), 0};
                break;
            }
            if (phases_.empty()) return 1;
            if (++current_ == phases_.size()) {
                committed_ = std::move(staged_);
                staged_.clear();
                phases_.clear();
                return 1;
            }
        }
        failed_ = true;
        return -1;
    }
    template<class Writer, class Poll>
    int advance(Writer write, Poll finish_removals, SelectedReplayFailure& failure) {
        return advance(write,finish_removals,failure,[]{return true;});
    }
};
// Owns the last successfully applied target, not a fresh/rebased snapshot.
// A failed writer may have partially changed the engine: caller must unload.
class SelectedWindowReplay {
    SelectedBaseline state_;
    uint64_t applied_=0;
    bool active_=false,failed_=false;
public:
    void clear(){state_={};applied_=0;active_=failed_=false;}
    bool active()const{return active_;}
    bool failed()const{return failed_;}
    uint64_t applied()const{return applied_;}
    const SelectedBaseline& state()const{return state_;}
    // Caller must already have applied and verified this baseline in the engine.
    bool begin(const SelectedBaseline& baseline) {
        if(active_ || failed_)return false;
        coop_world_wire::JournalRange empty;empty.checkpoint=baseline.checkpoint;empty.head=baseline.checkpoint.base_sequence;
        SelectedReplayPlan plan;SelectedReplayFailure failure;
        if(!plan_selected_replay(baseline,empty,plan,failure)){failed_=true;return false;}
        state_=baseline;applied_=baseline.checkpoint.base_sequence;active_=true;return true;
    }
    template<class Writer>
    bool apply(const coop_world_wire::JournalWindow& window,Writer write,SelectedReplayFailure& failure) {
        if(!active_ || failed_ || window.after!=applied_) {
            failure={SelectedReplayError::InvalidRange,window.after,0};failed_=true;return false;
        }
        SelectedReplayPlan plan;
        if(!plan_selected_records(state_,window,window.after,plan,failure,SelectedReplayPolicy::PlanOwnership)){failed_=true;return false;}
        // Writer returns success only after runtime/physics readback of this exact plan.
        if(!write(static_cast<const SelectedReplayPlan&>(plan))){failure={SelectedReplayError::WriterFailed,window.head,0};failed_=true;return false;}
        state_.rows=std::move(plan.rows);applied_=window.head;failure={};return true;
    }
};
}
