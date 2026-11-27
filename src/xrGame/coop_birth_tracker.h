#pragma once
#include "coop_selected_spawn.h"
#include "coop_world_journal.h"
#include "coop_inventory_birth.h"
#include "coop_storage_box.h"
#include "coop_squad.h"
#include <memory>
namespace coop_world {
// Tracks provisional registry lives, NOT client materialization or an ACK.
// Caller snapshots/copies this state with its replay transaction. Scope reset
// must come from a new authoritative baseline, never from a window boundary.
using ResolveStorageBox = bool (*)(const Scope&,uint32_t);
using SquadSection = bool (*)(const std::string&);
class BirthTracker {
    std::map<uint32_t,std::string> squads_;
    std::set<uint32_t> away_squads_;
    std::map<uint32_t,uint32_t> memberships_;
    ResolveStorageBox is_box_=nullptr;
    std::set<uint32_t> boxes_;
    bool storage(const Scope& scope,uint32_t life)const{return boxes_.count(life) || (is_box_ && is_box_(scope,life));}
    // RegistryAdd v1 does not carry the initial parent; zero is NOT evidence
    // that a freshly registered item was on the ground.
    struct Pending { uint8_t section;uint32_t parent=0;bool parent_known=false; };
    struct Known { ObjectDomain domain;uint8_t section;uint32_t parent;bool online=true; };
    using Registry = std::map<uint32_t,Known>;
    // Replay stages share the identity index until a lifecycle event changes it.
    std::shared_ptr<Registry> registry_ = std::make_shared<Registry>();
    Registry& edit_registry() {
        if(registry_.use_count()!=1)registry_=std::make_shared<Registry>(*registry_);
        return *registry_;
    }
    Scope scope_;std::set<uint32_t> retired_;std::map<uint32_t,Pending> pending_;
    std::map<uint32_t,StalkerVitals> dead_stalkers_;
    uint64_t last_=0;
    bool fresh(const Scope& scope,uint64_t sequence)const{return scope_.valid()&&scope==scope_&&sequence>last_;}
public:
    bool begin(const Scope& scope,const std::vector<SnapshotID>& catalog,uint64_t base,ResolveStorageBox is_box=nullptr,SquadSection is_squad=nullptr) {
        if(scope_.valid()||!scope.valid()||!validate_snapshot_ids(catalog))return false;
        std::map<uint32_t,Known> known;
        std::map<uint16_t,uint32_t> ids;for(const auto& row:catalog)ids.emplace(row.local,row.life);
        for(const auto& row:catalog)known.emplace(row.life,Known{row.domain,
            selected_kind(row.section.c_str()),row.parent==65535?0:ids.at(row.parent),row.online});
        if(is_squad)for(const auto& row:catalog)if(row.domain==ObjectDomain::CommonOther && row.parent==65535 &&
            is_squad(row.section))squads_.emplace(row.life,row.section);
        scope_=scope;is_box_=is_box;registry_=std::make_shared<Registry>(std::move(known));last_=base;return true;
    }
    void clear(){*this=BirthTracker{};}
    size_t pending()const{return pending_.size();}
    uint64_t last()const{return last_;}
    const Scope& scope()const{return scope_;}
    bool verified_box(const Scope& scope,uint32_t life)const{return scope==scope_ && storage(scope,life);}
    bool known(uint32_t life)const{return registry_->count(life)!=0;}
    bool offline_selected(uint32_t life)const {
        const auto& registry=*registry_;
        const auto row=registry.find(life);
        return row!=registry.end() && selected_common(row->second.domain,row->second.section) &&
            !row->second.parent && !row->second.online;
    }
    bool retired(uint32_t life)const{return retired_.count(life)!=0;}
    bool observe(const Scope& scope,const JournalRecord& record,bool* common_removed=nullptr) {
        const auto& registry=*registry_;
        if(!fresh(scope,record.sequence)||!record.life||record.life>UINT32_MAX||record.parent_life>UINT32_MAX||record.life==record.parent_life||
            record.payload.size()!=2||record.payload[0]!=1||(record.payload[1]!=1&&record.payload[1]!=2))return false;
        const auto life=static_cast<uint32_t>(record.life),parent=static_cast<uint32_t>(record.parent_life);
        const auto found=pending_.find(life);
        bool removed_common=false;
        if(record.kind==JournalKind::RegistryAdd) {
            if(parent||registry.count(life)||retired_.count(life)||found!=pending_.end()||registry.size()+retired_.size()+pending_.size()>=65535)return false;
            pending_.emplace(life,Pending{record.payload[1],0});
        } else if(record.kind==JournalKind::RegistryParent) {
            if(found==pending_.end()||found->second.section!=record.payload[1]||(found->second.parent_known&&found->second.parent==parent)||
                (parent&&!registry.count(parent)&&!pending_.count(parent)))return false;
            // Reject cycles while following provisional ownership.
            std::set<uint32_t> seen{life};uint32_t cursor=parent;
            while(cursor){if(!seen.insert(cursor).second)return false;const auto p=pending_.find(cursor);if(p==pending_.end())break;cursor=p->second.parent;}
            found->second.parent=parent;found->second.parent_known=true;
        } else if(record.kind==JournalKind::RegistryRemove) {
            const auto active=registry.find(life);
            if(found==pending_.end()) {
                // Excluded lives have no common runtime object to destroy.
                // Common lives require a separate runtime removal transaction.
                if(active==registry.end()||active->second.section!=record.payload[1])return false;
                removed_common=(active->second.domain==ObjectDomain::CommonItem&&active->second.section==2)||
                    (active->second.domain==ObjectDomain::CommonCreature&&active->second.section==1&&!active->second.parent);
                if(removed_common) {
                    if(!common_removed || parent!=active->second.parent)return false;
                    if(parent) {
                        const auto owner=registry.find(parent);
                        if(owner==registry.end() || owner->second.parent)return false;
                        if(owner->second.domain!=ObjectDomain::CommonCreature &&
                            !(owner->second.domain==ObjectDomain::CommonOther && storage(scope,parent)))return false;
                    }
                } else if(parent || (active->second.domain!=ObjectDomain::Personal&&active->second.domain!=ObjectDomain::OtherMap))return false;
                for(const auto& child:registry)if(child.second.parent==life)return false;
            } else if(parent || found->second.section!=record.payload[1])return false;
            for(const auto& child:pending_)if(child.second.parent==life)return false;
            retired_.insert(life);if(found!=pending_.end())pending_.erase(found);else edit_registry().erase(life);
        } else return false;
        last_=record.sequence;if(common_removed)*common_removed=removed_common;return true;
    }
    // Classification is supplied by the authority AFTER callbacks. A result of
    // common=true is only a request to build/apply a completed Spawn elsewhere.
    bool finish(const Scope& scope,uint64_t sequence,const SelectedState& state,ObjectDomain domain,bool& common) {
        auto& registry=edit_registry();
        if(!fresh(scope,sequence)||!state.valid())return false;
        const auto found=pending_.find(state.life);
        if(found==pending_.end()||found->second.section!=state.section||(found->second.parent_known&&found->second.parent!=state.parent_life))return false;
        bool selected=false;
        if(domain==ObjectDomain::CommonItem||domain==ObjectDomain::CommonCreature) {
            SelectedSpawnDescriptor descriptor;descriptor.host_id=0;descriptor.domain=domain;descriptor.state=state;
            if(!selected_spawn_valid(descriptor))return false;
            selected=true;
        } else if(domain!=ObjectDomain::Personal&&domain!=ObjectDomain::OtherMap)return false;
        if(domain==ObjectDomain::Personal&&!state.parent_life)return false;
        // Owner must have completed registration before child publication.
        if(state.parent_life&&!registry.count(state.parent_life))return false;
        if(state.parent_life) {
            const auto owner=registry.at(state.parent_life).domain;
            if((selected&&!common_domain(owner)) || (domain==ObjectDomain::Personal&&owner!=ObjectDomain::Actor&&owner!=ObjectDomain::Personal) ||
                (domain==ObjectDomain::OtherMap&&owner!=ObjectDomain::OtherMap))return false;
        }
        registry.emplace(state.life,Known{domain,state.section,state.parent_life});pending_.erase(found);last_=sequence;common=selected;return true;
    }
    // Repeated completion is not a new registration. Domain/owner changes
    // require explicit lifecycle/ownership events, not an implicit replacement.
    bool repeat(const Scope& scope,uint64_t sequence,const SelectedState& state,ObjectDomain domain) {
        auto& registry=edit_registry();
        if(!fresh(scope,sequence)||!state.valid()||pending_.count(state.life))return false;
        const auto found=registry.find(state.life);
        if(found==registry.end() || found->second.section!=state.section || found->second.parent!=state.parent_life)return false;
        if(found->second.domain!=domain) {
            if(found->second.domain!=ObjectDomain::OtherMap || found->second.online || !selected_common(domain,state.section) || state.parent_life)return false;
            found->second.domain=domain;
        }
        found->second.online=true;last_=sequence;return true;
    }
    bool park_selected(const Scope& scope,uint64_t sequence,uint32_t life,uint8_t kind)
    {
        auto& registry=edit_registry();
        const auto found=registry.find(life);
        if (!fresh(scope,sequence) || found==registry.end() || !selected_common(found->second.domain,kind) ||
            found->second.section!=kind || found->second.parent || !found->second.online || pending_.count(life)) return false;
        found->second.online=false;last_=sequence;
        return true;
    }
    // A native registry removal is terminal. Children must have committed
    // their own retirement (or transfer) before their owner can disappear.
    bool offmap_remove(const Scope& scope,const JournalRecord& record) {
        auto& registry=edit_registry();
        if(!fresh(scope,record.sequence) || record.kind!=JournalKind::BoundRemove || record.payload!=std::vector<uint8_t>({3,0}) ||
            !record.life || record.life>UINT32_MAX || record.parent_life>UINT32_MAX || retired_.size()>=65535)return false;
        const auto life=uint32_t(record.life),parent=uint32_t(record.parent_life);
        const auto found=registry.find(life);
        if(found==registry.end() || found->second.domain!=ObjectDomain::OtherMap || found->second.online || found->second.parent!=parent)return false;
        for(const auto& child:registry)if(child.second.parent==life)return false;
        for(const auto& child:pending_)if(child.second.parent==life)return false;
        retired_.insert(life);registry.erase(found);last_=record.sequence;return true;
    }
    bool bound_remove(const Scope& scope,const JournalRecord& record) {
        auto& registry=edit_registry();
        if(!fresh(scope,record.sequence) || record.kind!=JournalKind::BoundRemove ||
            record.payload.size()!=2 || record.payload[0]!=1 || record.payload[1]>1 ||
            retired_.size()>=65535 || record.life>UINT32_MAX || record.parent_life>UINT32_MAX)return false;
        const auto life=static_cast<uint32_t>(record.life),parent=static_cast<uint32_t>(record.parent_life);
        const auto found=registry.find(life);
        if(found==registry.end() || found->second.parent!=parent || found->second.online!=bool(record.payload[1]))return false;
        if(parent) {
            const auto owner=registry.find(parent);
            if(found->second.domain!=ObjectDomain::CommonItem || owner==registry.end() ||
                (owner->second.domain!=ObjectDomain::CommonCreature &&
                 (owner->second.domain!=ObjectDomain::CommonOther || !storage(scope,parent))) || owner->second.section ||
                owner->second.parent || owner->second.online!=found->second.online)return false;
        } else if((found->second.domain!=ObjectDomain::CommonCreature && found->second.domain!=ObjectDomain::CommonItem &&
            (found->second.domain!=ObjectDomain::CommonOther || !storage(scope,life))) || found->second.section)return false;
        for(const auto& child:registry)if(child.second.parent==life)return false;
        for(const auto& child:pending_)if(child.second.parent==life)return false;
        retired_.insert(life);registry.erase(found);dead_stalkers_.erase(life);boxes_.erase(life);last_=record.sequence;return true;
    }
    bool inventory_contents(const Scope& scope,uint64_t sequence,uint32_t life,uint32_t parent) {
        const auto& registry=*registry_;
        if(!fresh(scope,sequence))return false;
        const auto item=registry.find(life);
        if(item==registry.end() || !item->second.online || item->second.section ||
            item->second.domain!=ObjectDomain::CommonItem || item->second.parent!=parent)return false;
        if(parent) {
            const auto owner=registry.find(parent);
            if(owner==registry.end() || !owner->second.online || owner->second.parent ||
                (owner->second.domain!=ObjectDomain::CommonCreature &&
                 (owner->second.domain!=ObjectDomain::CommonOther || !storage(scope,parent))))return false;
        }
        last_=sequence;return true;
    }
    bool squad_change(const Scope& scope,uint64_t seq,const SquadChange& event) {
        auto& registry=edit_registry();
        if(!fresh(scope,seq) || !event.life)return false;
        auto found=registry.find(event.life);
        if(event.op==SquadOp::Birth) {
            if(pending_.count(event.life) || retired_.count(event.life) || squads_.count(event.life))return false;
            if(found!=registry.end()) {
                if(found->second.domain!=ObjectDomain::OtherMap || found->second.online || found->second.parent)return false;
            } else if(registry.size()+pending_.size()+retired_.size()>=65535)return false;
            squads_.emplace(event.life,event.section);registry[event.life]=Known{ObjectDomain::CommonOther,0,0,event.online};
        } else if(event.op==SquadOp::Member) {
            if(found==registry.end() || found->second.domain!=ObjectDomain::CommonCreature || found->second.parent ||
                (event.from && !squads_.count(event.from)) || (event.to && !squads_.count(event.to)) || event.from==event.to)return false;
            auto previous=memberships_.find(event.life);
            if(previous!=memberships_.end() && previous->second!=event.from)return false;
            memberships_[event.life]=event.to;
        } else {
            if(found==registry.end() || !squads_.count(event.life))return false;
            if(event.op!=SquadOp::Retire) {
                if(squads_.at(event.life)!=event.section)return false;
                if(event.op==SquadOp::Depart) {
                    if(event.online || !away_squads_.insert(event.life).second)return false;
                } else if(event.op==SquadOp::Return) {
                    if(!away_squads_.erase(event.life))return false;
                } else if(away_squads_.count(event.life) || found->second.online==event.online)return false;
                found->second.online=event.online;
            } else {
                away_squads_.erase(event.life);
                if(retired_.size()>=65535)return false;
                for(auto& member:memberships_)if(member.second==event.life)member.second=0;
                retired_.insert(event.life);squads_.erase(event.life);registry.erase(found);
            }
        }
        last_=seq;return true;
    }
    bool box_state(const Scope& scope,uint64_t sequence,const StorageBox& box) {
        auto& registry=edit_registry();
        if(!fresh(scope,sequence) || !box.life)return false;
        const auto found=registry.find(box.life);
        if(box.birth) {
            if(found!=registry.end() || retired_.count(box.life) || pending_.count(box.life) ||
                registry.size()+retired_.size()+pending_.size()>=65535)return false;
            registry.emplace(box.life,Known{ObjectDomain::CommonOther,0,0,true});boxes_.insert(box.life);
        } else if(found==registry.end() || !found->second.online || found->second.parent ||
            found->second.domain!=ObjectDomain::CommonOther || !storage(scope,box.life))return false;
        last_=sequence;return true;
    }
    bool private_remove(const Scope& scope,const JournalRecord& record) {
        auto& registry=edit_registry();
        if(!fresh(scope,record.sequence) || record.kind!=JournalKind::BoundRemove || !record.parent_life ||
            record.payload!=std::vector<uint8_t>({2,1}) || retired_.size()>=65535)return false;
        const auto life=static_cast<uint32_t>(record.life);
        const auto item=registry.find(life),actor=registry.find(static_cast<uint32_t>(record.parent_life));
        if(item==registry.end() || actor==registry.end() || actor->second.domain!=ObjectDomain::Actor ||
            item->second.domain!=ObjectDomain::Personal || item->second.parent!=actor->first || item->second.section)return false;
        for(const auto& child:registry)if(child.second.parent==life)return false;
        retired_.insert(life);registry.erase(item);last_=record.sequence;return true;
    }
    bool move_inventory(const Scope& scope,uint64_t seq,const InventoryMove& event,bool* hidden=nullptr) {
        auto& registry=edit_registry();
        if(hidden)*hidden=false;
        if(!fresh(scope,seq) || !event.valid())return false;
        const auto item=registry.find(event.life);
        if(item==registry.end() || item->second.domain!=ObjectDomain::CommonItem || item->second.section ||
            !item->second.online || item->second.parent!=event.from)return false;
        for(auto id:{event.from,event.to})if(id) {
            const auto p=registry.find(id);
            if(id==event.to && p!=registry.end() && p->second.domain==ObjectDomain::Actor && p->second.online && !p->second.parent && hidden) {
                *hidden=true;continue;
            }
            if(p==registry.end() || !p->second.online || p->second.parent || (p->second.domain!=ObjectDomain::CommonCreature &&
                (p->second.domain!=ObjectDomain::CommonOther || !storage(scope,id))))return false;
        }
        if(hidden && *hidden)item->second.domain=ObjectDomain::Personal;
        item->second.parent=event.to;last_=seq;return true;
    }
    bool ground_presence(const Scope& scope,uint64_t sequence,const GroundPresence& event) {
        auto& registry=edit_registry();
        const auto item=registry.find(event.life);
        if(!fresh(scope,sequence) || item==registry.end() || item->second.domain!=ObjectDomain::CommonItem ||
            item->second.parent || item->second.section || item->second.online==event.online ||
            (event.online && event.wake.item.original_owner && !known(event.wake.item.original_owner)))return false;
        item->second.online=event.online;last_=sequence;return true;
    }
    bool introduce_inventory(const Scope& scope,uint64_t sequence,const InventoryBirth& birth) {
        auto& registry=edit_registry();
        const auto life=birth.item.life;
        if(!fresh(scope,sequence) || !valid_inventory_birth(birth) || pending_.count(life) || retired(life) ||
            (birth.item.original_owner && !known(birth.item.original_owner)) ||
            (!registry.count(life) && registry.size()+pending_.size()+retired_.size()>=65535))return false;
        const auto old=registry.find(life);
        if(birth.private_actor) {
            const auto actor=registry.find(birth.private_actor);
            if(actor==registry.end() || actor->second.domain!=ObjectDomain::Actor || !actor->second.online || actor->second.parent ||
                old==registry.end() || old->second.domain!=ObjectDomain::Personal || old->second.section || old->second.parent!=birth.private_actor)return false;
        } else if(old!=registry.end() && (old->second.domain!=ObjectDomain::OtherMap || old->second.parent ||
            old->second.online || old->second.section || birth.owner))return false;
        if(birth.owner) {
            const auto p=registry.find(birth.owner);
            if(p==registry.end() || !p->second.online || p->second.parent ||
                (p->second.domain!=ObjectDomain::CommonCreature &&
                 (p->second.domain!=ObjectDomain::CommonOther || !storage(scope,birth.owner))))return false;
        }
        registry[life]=Known{ObjectDomain::CommonItem,0,birth.owner,true};last_=sequence;return true;
    }
    bool introduce_stalker(const Scope& scope,uint64_t sequence,const StalkerBirth& birth) {
        auto& registry=edit_registry();
        if(!fresh(scope,sequence) || !valid_stalker_birth(birth) || retired_.count(birth.life) || pending_.count(birth.life))return false;
        const auto root=registry.find(birth.life);
        const bool arriving=root!=registry.end();
        if(arriving && (root->second.domain!=ObjectDomain::OtherMap || root->second.parent || root->second.online))return false;
        for(auto ref:{birth.squad_life,birth.terrain_life})if(ref && !known(ref))return false;
        for(const auto* refs:{&birth.in_restrictors,&birth.out_restrictors})
            for(auto ref:*refs)if(!known(ref))return false;
        size_t additional=arriving?0:1;
        std::set<uint32_t> expected;
        if(arriving)for(const auto& child:registry)if(child.second.parent==birth.life)expected.insert(child.first);
        for(const auto& item:birth.items) {
            if(retired(item.life) || (item.original_owner && item.original_owner!=birth.life && !known(item.original_owner)))return false;
            const auto existing=registry.find(item.life);
            if(existing!=registry.end()) {
                if(!arriving || existing->second.domain!=ObjectDomain::OtherMap || existing->second.online ||
                    existing->second.section!=selected_kind(item.section.c_str()) || !expected.erase(item.life))return false;
                continue;
            }
            const auto found=pending_.find(item.life);
            if(found!=pending_.end()) {
                if(found->second.section!=selected_kind(item.section.c_str()) ||
                    (found->second.parent_known && found->second.parent!=birth.life))return false;
            } else ++additional;
        }
        if(!expected.empty() || registry.size()+pending_.size()+retired_.size()+additional>65535)return false;
        registry[birth.life]=Known{ObjectDomain::CommonCreature,0,0,false};
        for(const auto& item:birth.items) {
            pending_.erase(item.life);
            registry[item.life]=Known{ObjectDomain::CommonItem,selected_kind(item.section.c_str()),birth.life,false};
        }
        last_=sequence;return true;
    }
    bool stalker_presence(const Scope& scope,uint64_t sequence,const StalkerPresence& event) {
        auto& registry=edit_registry();
        if(!fresh(scope,sequence) || !valid_presence(event))return false;
        auto found=registry.find(event.life);
        if(found==registry.end() || found->second.domain!=(event.storage_box?ObjectDomain::CommonOther:ObjectDomain::CommonCreature) ||
            (event.storage_box && !storage(scope,event.life)) || found->second.section || found->second.parent ||
            found->second.online==event.online)return false;
        std::vector<uint32_t> children,medicine;
        for(const auto& child:registry) {
            if(child.second.parent!=event.life)continue;
            if(child.second.domain!=ObjectDomain::CommonItem || child.second.online==event.online)return false;
            children.push_back(child.first);
            if(event.online && child.second.section==2)medicine.push_back(child.first);
        }
        if(children!=event.children || medicine.size()!=event.medicine.size())return false;
        for(size_t i=0;i<medicine.size();++i)if(medicine[i]!=event.medicine[i].life)return false;
        if(event.online && !event.storage_box) {
            const auto dead=dead_stalkers_.find(event.life);
            if(dead!=dead_stalkers_.end() && (!event.vitals.dead() ||
                dead->second.level_death!=event.vitals.level_death || dead->second.game_death!=event.vitals.game_death ||
                dead->second.killer!=event.vitals.killer))return false;
            if(event.vitals.dead())dead_stalkers_[event.life]=event.vitals;
        }
        found->second.online=event.online;
        for(auto child:children)registry.at(child).online=event.online;
        last_=sequence;return true;
    }
    bool stalker_vitals(const Scope& scope,uint64_t sequence,const StalkerVitals& state) {
        const auto& registry=*registry_;
        const auto found=registry.find(state.life);
        if(!fresh(scope,sequence) || !state.valid() || found==registry.end() || !found->second.online ||
            found->second.section || found->second.parent || found->second.domain!=ObjectDomain::CommonCreature)return false;
        const auto dead=dead_stalkers_.find(state.life);
        if(dead!=dead_stalkers_.end() && (!state.dead() || dead->second.level_death!=state.level_death ||
            dead->second.game_death!=state.game_death || dead->second.killer!=state.killer))return false;
        if(state.dead())dead_stalkers_[state.life]=state;
        last_=sequence;return true;
    }
    bool actor_transfer(const Scope& scope,uint64_t sequence,uint32_t life,uint32_t actor,bool pickup) {
        auto& registry=edit_registry();
        if(!fresh(scope,sequence))return false;
        const auto owner=registry.find(actor),item=registry.find(life);
        if(owner==registry.end() || owner->second.domain!=ObjectDomain::Actor || owner->second.parent ||
            item==registry.end() || item->second.section!=2 ||
            item->second.domain!=(pickup?ObjectDomain::CommonItem:ObjectDomain::Personal) ||
            item->second.parent!=(pickup?0:actor))return false;
        for(const auto& child:registry)if(child.second.parent==life)return false;
        for(const auto& child:pending_)if(child.second.parent==life)return false;
        item->second={pickup?ObjectDomain::Personal:ObjectDomain::CommonItem,2,pickup?actor:0};
        last_=sequence;return true;
    }
    bool parent(const Scope& scope,uint64_t sequence,uint32_t life,uint32_t before,uint32_t after) {
        auto& registry=edit_registry();
        if(!fresh(scope,sequence)||before==after||life==after)return false;
        const auto item=registry.find(life);
        if(item==registry.end()||item->second.domain!=ObjectDomain::CommonItem||item->second.section!=2||item->second.parent!=before)return false;
        std::set<uint32_t> seen{life};auto cursor=after;
        while(cursor) {
            const auto owner=registry.find(cursor);
            if(owner==registry.end()||!common_domain(owner->second.domain)||!seen.insert(cursor).second)return false;
            cursor=owner->second.parent;
        }
        item->second.parent=after;last_=sequence;return true;
    }
};
}
