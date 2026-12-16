#pragma once
#include "coop_world_domains.h"
#include "coop_world_scope_wire.h"
#include "coop_selected_types.h"
#include <string>
#include <set>
#include <algorithm>

namespace coop_world
{
struct SnapshotID
{
    uint16_t local = 65535, parent = 65535;
    uint32_t life = 0;
    ObjectDomain domain = ObjectDomain::Invalid;
    std::string section;
    bool online = false; // Host state at serialization, not the client's switch decision.
};
constexpr std::size_t max_identity_bytes = 8 * 1024 * 1024;
inline bool common_domain(ObjectDomain domain)
{
    return domain == ObjectDomain::CommonCreature || domain == ObjectDomain::CommonItem || domain == ObjectDomain::CommonOther;
}
inline bool selected_common(ObjectDomain domain,uint8_t kind)
{
    return (kind==1 && domain==ObjectDomain::CommonCreature) || (kind==2 && domain==ObjectDomain::CommonItem);
}
inline bool validate_snapshot_ids(const std::vector<SnapshotID>& rows)
{
    if (rows.size() > 65535) return false;
    if (rows.empty()) return true;
    const auto largest = std::max_element(rows.begin(), rows.end(),
        [](const SnapshotID& a, const SnapshotID& b) { return a.local < b.local; })->local;
    if (largest == 65535) return false;
    std::vector<uint16_t> by_local(size_t(largest) + 1, 65535);
    std::vector<uint32_t> lives;
    lives.reserve(rows.size());
    for (size_t index = 0; index < rows.size(); ++index) {
        const auto& row = rows[index];
        if (row.local == 65535 || !row.life || row.section.empty() || row.section.size() > 63 ||
            static_cast<unsigned>(row.domain) >= static_cast<unsigned>(ObjectDomain::Invalid) ||
            by_local[row.local] != 65535) return false;
        by_local[row.local] = static_cast<uint16_t>(index);
        lives.push_back(row.life);
        for (unsigned char c : row.section)
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-')) return false;
    }
    std::sort(lives.begin(), lives.end());
    if (std::adjacent_find(lives.begin(), lives.end()) != lives.end()) return false;
    for (const auto& row : rows) {
        if (row.parent == 65535) {
            if (row.domain == ObjectDomain::Personal) return false;
        }
        else {
            if (row.parent > largest || by_local[row.parent] == 65535 ||
                row.parent == row.local || row.domain == ObjectDomain::Actor) return false;
            const auto owner = rows[by_local[row.parent]].domain;
            if (row.domain == ObjectDomain::Personal && owner != ObjectDomain::Personal && owner != ObjectDomain::Actor) return false;
            if (common_domain(row.domain) && !common_domain(owner)) return false;
            if (row.domain == ObjectDomain::OtherMap && owner != ObjectDomain::OtherMap) return false;
        }
    }
    // Each row has at most one parent. A grey row belongs to this walk;
    // completed chains are black and need never be followed again.
    std::vector<uint8_t> color(rows.size(), 0);
    for (const auto& row : rows) {
        uint16_t id = row.local;
        while (id != 65535 && color[by_local[id]] == 0) {
            color[by_local[id]] = 1;
            id = rows[by_local[id]].parent;
        }
        if (id != 65535 && color[by_local[id]] == 1) return false;
        id = row.local;
        while (id != 65535 && color[by_local[id]] == 1) {
            color[by_local[id]] = 2;
            id = rows[by_local[id]].parent;
        }
    }
    return true;
}
inline bool encode_snapshot_ids(const std::vector<SnapshotID>& rows, std::vector<uint8_t>& out)
{
    if (!validate_snapshot_ids(rows)) return false;
    std::vector<uint8_t> encoded(8);encoded[0]='C';encoded[1]='O';encoded[2]='I';encoded[3]='2';
    coop_world_wire::put(encoded.data()+4,rows.size(),4);
    for (const auto& row : rows) {
        const auto offset=encoded.size();encoded.resize(offset+11+row.section.size());
        auto* p=encoded.data()+offset;
        coop_world_wire::put(p,row.local,2);coop_world_wire::put(p+2,row.life,4);coop_world_wire::put(p+6,row.parent,2);
        p[8]=static_cast<uint8_t>(row.domain);p[9]=static_cast<uint8_t>(row.section.size());
        std::copy(row.section.begin(),row.section.end(),p+10);
        p[10+row.section.size()]=row.online?1:0;
    }
    if (encoded.size()>max_identity_bytes) return false;
    out.swap(encoded);return true;
}
inline bool decode_snapshot_ids(const uint8_t* data, std::size_t size, std::vector<SnapshotID>& out)
{
    if (!data || size<8 || size>max_identity_bytes || data[0]!='C' || data[1]!='O' || data[2]!='I' || data[3]!='2') return false;
    const auto count=coop_world_wire::get(data+4,4);
    if (count>65535 || count>(size-8)/12) return false;
    std::vector<SnapshotID> rows;rows.reserve(static_cast<std::size_t>(count));std::size_t offset=8;
    for (uint64_t i=0; i<count; ++i) {
        if (size-offset<10) return false;
        const auto* p=data+offset;const auto length=p[9];
        if (!length || length>63 || size-offset-10<=length || p[10+length]>1) return false;
        rows.push_back({static_cast<uint16_t>(coop_world_wire::get(p,2)),static_cast<uint16_t>(coop_world_wire::get(p+6,2)),
            static_cast<uint32_t>(coop_world_wire::get(p+2,4)),static_cast<ObjectDomain>(p[8]),std::string(reinterpret_cast<const char*>(p+10),length),p[10+length]!=0});
        offset+=11+length;
    }
    if (offset!=size || !validate_snapshot_ids(rows)) return false;
    out.swap(rows);return true;
}

// A plan contains host lives, never peer-local numeric ids. Building it does not
// spawn objects or confer permission to run their AI. Invalid plans publish nothing.
inline bool materialization_order(const std::vector<SnapshotID>& rows, std::vector<uint32_t>& out)
{
    if (!validate_snapshot_ids(rows)) return false;
    std::map<uint16_t,const SnapshotID*> selected;
    std::map<uint16_t,std::vector<uint16_t>> children;
    std::vector<uint16_t> queue;
    for (const auto& row:rows) if (common_domain(row.domain) && row.online) selected.emplace(row.local,&row);
    for (const auto& pair:selected) {
        const auto& row=*pair.second;
        if (row.parent==65535) queue.push_back(row.local);
        else {
            if (!selected.count(row.parent)) return false;
            children[row.parent].push_back(row.local);
        }
    }
    std::vector<uint32_t> planned; planned.reserve(selected.size());
    for (std::size_t i=0;i<queue.size();++i) {
        planned.push_back(selected.at(queue[i])->life);
        const auto found=children.find(queue[i]);
        if (found!=children.end()) queue.insert(queue.end(),found->second.begin(),found->second.end());
    }
    if (planned.size()!=selected.size()) return false;
    out.swap(planned); return true;
}

// Host life and local life are intentionally separate. Bind only while reading
// the corresponding save record, before on_register/Lua can mutate the world.
// A saved, dormant tree can enter the current map while the peer is live.
inline bool admit_map_stalker(std::vector<SnapshotID>& catalog,const std::vector<SnapshotID>& tree)
{
    if(tree.empty() || tree.size()>513)return false;
    const auto& root=tree.front();
    if(root.domain!=ObjectDomain::CommonCreature || root.parent!=65535)return false;
    std::map<uint32_t,size_t> index;
    for(size_t i=0;i<catalog.size();++i)index.emplace(catalog[i].life,i);
    const bool arriving=index.count(root.life)!=0;
    auto updated=catalog;
    for(size_t i=0;i<tree.size();++i) {
        const auto& row=tree[i];
        if(row.online || (i && (row.parent!=root.local || row.domain!=ObjectDomain::CommonItem)))return false;
        const auto existing=index.find(row.life);
        if(existing==index.end()){updated.push_back(row);continue;}
        auto& previous=updated[existing->second];
        if(!arriving || previous.online || previous.domain!=ObjectDomain::OtherMap || previous.local!=row.local ||
            previous.parent!=row.parent || previous.section!=row.section)return false;
        previous.domain=row.domain;
    }
    // This also rejects omitted dormant children and reused numeric identities.
    if(!validate_snapshot_ids(updated))return false;
    catalog.swap(updated);return true;
}
class SnapshotBindings
{
    struct Bound { SnapshotID row; uint32_t local_life=0; };
    std::map<uint16_t,Bound> local_;
    std::map<uint32_t,uint16_t> host_;
    std::set<uint32_t> retired_;
    Scope scope_;
    std::size_t observed_=0;
    bool failed_=false;
public:
    bool begin(const Scope& scope,const std::vector<SnapshotID>& rows)
    {
        if (scope_.valid() || !scope.valid() || !validate_snapshot_ids(rows)) return false;
        for (const auto& row:rows) { local_.emplace(row.local,Bound{row});host_.emplace(row.life,row.local); }
        scope_=scope;return true;
    }
    void clear() { local_.clear();host_.clear();retired_.clear();scope_=Scope{};observed_=0;failed_=false; }
    bool active() const { return scope_.valid(); }
    Scope scope() const { return scope_; }
    uint32_t host_life(uint16_t local) const
    {
        const auto found = local_.find(local);
        return found == local_.end() ? 0 : found->second.row.life;
    }
    // Immutable identity, independent of a later ownership change. Also usable
    // during loading once this particular record has been observed.
    bool life_domain(uint16_t local,uint32_t life,ObjectDomain& domain) const
    {
        if (!active() || !life) return false;
        const auto found=local_.find(local);
        if (found==local_.end() || found->second.local_life!=life) return false;
        domain=found->second.row.domain;return true;
    }
    const char* section_for_life(const Scope& scope,uint16_t local,uint32_t host_life) const
    {
        if (!(scope==scope_)) return nullptr;
        const auto found=local_.find(local);
        if (found==local_.end() || !found->second.local_life || found->second.row.life!=host_life) return nullptr;
        return found->second.row.section.c_str();
    }
    bool arrive_mutant(const Scope& scope,uint16_t local,uint32_t life,uint32_t local_life,const char* section) {
        uint16_t id=65535;uint32_t observed=0;
        if(!dormant_map_entity(scope,life,id,observed) || id!=local || local_life!=observed || !section)return false;
        auto& row=local_.at(id).row;
        if(row.parent!=65535 || row.section!=section || selected_kind(section)!=1)return false;
        row.domain=ObjectDomain::CommonCreature;row.online=true;return true;
    }
    bool arrive_ground_item(const Scope& scope,uint16_t local,uint32_t life,uint32_t local_life,const std::string& section) {
        uint16_t id=65535;uint32_t saved=0;
        if(!dormant_map_entity(scope,life,id,saved) || id!=local || saved!=local_life)return false;
        auto& row=local_.at(id).row;
        if(row.parent!=65535 || row.section!=section || selected_kind(section.c_str())==1)return false;
        row.domain=ObjectDomain::CommonItem;row.online=true;return true;
    }
    bool set_creature_online(const Scope& scope,uint16_t local,uint32_t host_life,uint32_t local_life,bool online)
    {
        if (!complete() || !(scope==scope_)) return false;
        auto found=local_.find(local);
        if (found==local_.end() || !local_life || found->second.local_life!=local_life) return false;
        auto& row=found->second.row;
        if (row.life!=host_life || row.parent!=65535 || row.domain!=ObjectDomain::CommonCreature || row.online==online) return false;
        row.online=online;
        return true;
    }
    bool arrive_squad(const Scope& scope,uint16_t local,uint32_t life,uint32_t local_life,const std::string& section,bool online) {
        uint16_t id=65535;uint32_t observed=0;
        if(!dormant_map_entity(scope,life,id,observed) || id!=local || local_life!=observed)return false;
        auto& row=local_.at(id).row;
        if(row.parent!=65535 || row.section!=section)return false;
        row.domain=ObjectDomain::CommonOther;row.online=online;return true;
    }
    bool set_squad_online(const Scope& scope,uint16_t local,uint32_t host_life,uint32_t local_life,bool online) {
        auto found=local_.find(local);
        if(!complete() || !(scope==scope_) || found==local_.end() || !local_life ||
            found->second.local_life!=local_life)return false;
        auto& row=found->second.row;
        if(row.life!=host_life || row.domain!=ObjectDomain::CommonOther || row.parent!=65535 || row.online==online)return false;
        row.online=online;return true;
    }
    bool set_ground_inventory_online(const Scope& scope,uint16_t id,uint32_t life,uint32_t local_life,bool online) {
        const auto found=local_.find(id);
        if(!complete() || !(scope==scope_) || found==local_.end() || !local_life || found->second.local_life!=local_life)return false;
        auto& row=found->second.row;
        if(row.life!=life || row.domain!=ObjectDomain::CommonItem || row.parent!=65535 ||
            row.online==online)return false;
        row.online=online;return true;
    }
    bool set_inventory_online(const Scope& scope,uint16_t local,uint32_t host_life,uint32_t local_life,uint16_t owner,bool online,bool box=false)
    {
        if(!complete() || !(scope==scope_) || owner==65535)return false;
        const auto parent=local_.find(owner),child=local_.find(local);
        if(parent==local_.end() || child==local_.end() || !local_life || child->second.local_life!=local_life ||
            parent->second.row.domain!=(box?ObjectDomain::CommonOther:ObjectDomain::CommonCreature) || parent->second.row.parent!=65535 ||
            child->second.row.domain!=ObjectDomain::CommonItem || child->second.row.parent!=owner ||
            child->second.row.life!=host_life || child->second.row.online==online)return false;
        child->second.row.online=online;return true;
    }
    bool switch_target(uint16_t local,uint16_t parent,uint32_t life,ObjectDomain& domain,bool& online) const
    {
        if (!complete()) return false;
        const auto found=local_.find(local);
        if (found==local_.end() || !life || found->second.local_life!=life || found->second.row.parent!=parent) return false;
        domain=found->second.row.domain; online=found->second.row.online; return true;
    }
    bool observe(uint16_t local,uint16_t parent,const char* section,uint32_t local_life)
    {
        auto found=local_.find(local);
        if (failed_ || found==local_.end() || !local_life || !section || found->second.local_life ||
            found->second.row.parent!=parent || found->second.row.section!=section) { failed_=true;return false; }
        found->second.local_life=local_life;++observed_;return true;
    }
    bool complete() const { return active() && !failed_ && observed_==local_.size(); }
    std::size_t size() const { return local_.size(); }
    std::size_t observed() const { return observed_; }
    std::vector<uint32_t> common_keys() const
    {
        std::vector<uint32_t> keys;
        for (const auto& entry:local_) if (common_domain(entry.second.row.domain)) keys.push_back(entry.second.row.life);
        return keys;
    }
    std::vector<uint32_t> online_keys() const
    {
        std::vector<uint32_t> keys;
        for (const auto& entry:local_) if (common_domain(entry.second.row.domain) && entry.second.row.online)
            keys.push_back(entry.second.row.life);
        return keys;
    }
    bool candidate(const Scope& scope,uint32_t host_life,uint16_t& local,uint32_t& local_life) const
    {
        if (!complete() || !(scope==scope_)) return false;
        const auto found=host_.find(host_life);if (found==host_.end()) return false;
        const auto& bound=local_.at(found->second);
        if (!common_domain(bound.row.domain)) return false;
        local=found->second;local_life=bound.local_life;return true;
    }
    std::vector<SnapshotID> catalog() const {
        std::vector<SnapshotID> rows;for(const auto& v:local_)rows.push_back(v.second.row);return rows;
    }
    // Commit only AFTER engine creation/readback. row.local/parent are client
    // ids; row.life remains the host life. This does not authorize creation.
    bool contains_local(uint16_t id)const{return local_.count(id)!=0;}
    bool retired(const Scope& scope,uint32_t life) const {
        return complete() && scope==scope_ && retired_.count(life)!=0;
    }
    uint32_t inventory_owner(const Scope& scope,uint16_t local,uint32_t life,bool box=false) const {
        if (!complete() || !(scope==scope_) || !life) return 0;
        const auto parent=local_.find(local);
        if (parent==local_.end() || parent->second.local_life!=life) return 0;
        const auto& row=parent->second.row;
        return row.online && row.parent==65535 && row.domain==(box ? ObjectDomain::CommonOther : ObjectDomain::CommonCreature) ? row.life : 0;
    }
    uint32_t pickup_item(const Scope& scope,uint16_t id,uint32_t local_life,uint16_t from,
        uint32_t local_owner_life,uint32_t& owner,bool box=false) const {
        if (!complete() || !(scope==scope_) || !local_life) return 0;
        const auto it=local_.find(id);
        if (it==local_.end() || it->second.local_life!=local_life) return 0;
        const auto& row=it->second.row;
        if (!row.online || row.domain!=ObjectDomain::CommonItem || row.parent!=from) return 0;
        owner=0;
        if (from!=65535) {
            owner=inventory_owner(scope,from,local_owner_life,box);
            if (!owner) return 0;
        }
        return row.life;
    }
    uint32_t pickup_medkit(const Scope& scope,uint16_t id,uint32_t local_life,uint16_t from,
        uint32_t local_owner_life,uint32_t& owner,bool box=false) const {
        auto row=local_.find(id);
        return row!=local_.end() && shared_consumable(row->second.row.section.c_str()) ?
            pickup_item(scope,id,local_life,from,local_owner_life,owner,box) : 0;
    }
    // Structural admission before registry.add issues the real local life.
    // Do not invent a stand-in life from holes left by removed personal items.
    bool preflight_materialized(const Scope& scope,const SnapshotID& row,uint32_t parent_life,bool server_squad=false) const {
        if(!complete() || !(scope==scope_) || (!row.online && !server_squad) ||
            (server_squad && (parent_life || row.parent!=65535 || row.domain!=ObjectDomain::CommonOther)) || !common_domain(row.domain) ||
            local_.count(row.local) || host_.count(row.life) || retired_.count(row.life))return false;
        if(parent_life) {
            const auto owner=host_.find(parent_life);
            if(owner==host_.end() || row.parent!=owner->second)return false;
            const auto& parent=local_.at(owner->second);
            if(!parent.local_life || !parent.row.online || !common_domain(parent.row.domain))return false;
        } else if(row.parent!=65535)return false;
        auto rows=catalog();rows.push_back(row);
        return validate_snapshot_ids(rows);
    }
    bool append_materialized(const Scope& scope,const SnapshotID& row,uint32_t local_life,uint32_t parent_life,bool server_squad=false) {
        if(!local_life||!preflight_materialized(scope,row,parent_life,server_squad))return false;
        for(const auto& bound:local_)if(bound.second.local_life==local_life)return false;
        local_.emplace(row.local,Bound{row,local_life});host_.emplace(row.life,row.local);++observed_;
        return true;
    }
    // The complete offline inventory is admitted together. A failed child
    // must never leave a bound owner or consume a host life.
    bool dormant_map_entity(const Scope& scope,uint32_t life,uint16_t& id,uint32_t& local_life) const {
        auto found=host_.find(life);
        if(!complete() || !(scope==scope_) || found==host_.end())return false;
        const auto& bound=local_.at(found->second);
        if(bound.row.domain!=ObjectDomain::OtherMap || bound.row.online || !bound.local_life)return false;
        id=found->second;local_life=bound.local_life;return true;
    }
    bool admit_stalker(const Scope& scope,const std::vector<SnapshotID>& tree,
        const std::vector<uint32_t>& local_lives,bool commit) {
        if(!complete() || !(scope==scope_) || tree.empty() || tree.size()>513 ||
            (commit && local_lives.size()!=tree.size()) || (!commit && !local_lives.empty()))return false;
        const auto& root=tree.front();
        if(root.parent!=65535 || root.domain!=ObjectDomain::CommonCreature)return false;
        auto rows=catalog();
        std::set<uint32_t> observed;
        if(commit)for(const auto& bound:local_)observed.insert(bound.second.local_life);
        for(size_t i=0;i<tree.size();++i) {
            const auto& row=tree[i];
            if(retired_.count(row.life))return false;
            const auto existing=local_.find(row.local);
            if(commit && (!local_lives[i] || (existing!=local_.end()?existing->second.local_life!=local_lives[i]:
                !observed.insert(local_lives[i]).second)))return false;
        }
        if(!admit_map_stalker(rows,tree))return false;
        if(commit)for(size_t i=0;i<tree.size();++i) {
            const auto& row=tree[i];
            auto existing=local_.find(row.local);
            if(existing!=local_.end())existing->second.row=row;
            else {local_.emplace(row.local,Bound{row,local_lives[i]});host_.emplace(row.life,row.local);++observed_;}
        }
        return true;
    }
    // Retire a verified removed leaf only. Children must be removed/reparented
    // first; tombstones survive until Scope clear and prevent life resurrection.
    bool retire_offmap(const Scope& scope,uint32_t life,uint32_t local_life,uint16_t parent) {
        uint16_t id=65535;uint32_t observed=0;
        if(retired_.size()>=65535 || !dormant_map_entity(scope,life,id,observed) || observed!=local_life ||
            local_.at(id).row.parent!=parent)return false;
        if(std::any_of(local_.begin(),local_.end(),[&](const auto& child){return child.second.row.parent==id;}))return false;
        retired_.insert(life);host_.erase(life);local_.erase(id);--observed_;return true;
    }
    bool retire_materialized(const Scope& scope,uint32_t life,uint32_t local_life,bool actor_pickup=false,bool hide_equipment=false) {
        if(!complete() || !(scope==scope_) || !local_life || (!actor_pickup && !hide_equipment && retired_.size()>=65535))return false;
        const auto found=host_.find(life);if(found==host_.end())return false;
        const auto local=found->second;const auto& bound=local_.at(local);
        if(bound.local_life!=local_life || !common_domain(bound.row.domain))return false;
        for(const auto& child:local_)if(child.second.row.parent==local)return false;
        if(hide_equipment) {
            if(actor_pickup || !bound.row.online || bound.row.domain!=ObjectDomain::CommonItem || shared_consumable(bound.row.section.c_str()))return false;
        } else if(actor_pickup) {
            if(!shared_consumable(bound.row.section.c_str()) || bound.row.domain!=ObjectDomain::CommonItem || bound.row.parent!=65535)return false;
        } else retired_.insert(life);
        local_.erase(local);host_.erase(found);--observed_;return true;
    }
    bool release_private_item(const Scope& scope,uint32_t life,uint32_t actor,bool medical,const char* section=nullptr) {
        if(!complete() || !(scope==scope_) || retired_.count(life) || !host_.count(actor))return false;
        const auto& owner=local_.at(host_.at(actor)).row;
        if(owner.domain!=ObjectDomain::Actor || owner.parent!=65535 || !owner.online)return false;
        const auto found=host_.find(life);
        if(found==host_.end())return true;
        const auto id=found->second;const auto& item=local_.at(id).row;
        if(item.domain!=ObjectDomain::Personal || shared_consumable(item.section.c_str())!=medical || (section && item.section!=section) || item.parent!=owner.local)return false;
        for(const auto& child:local_)if(child.second.row.parent==id)return false;
        local_.erase(id);host_.erase(found);--observed_;return true;
    }
    bool release_private_medkit(const Scope& scope,uint32_t life,uint32_t actor) {
        return release_private_item(scope,life,actor,true);
    }
    bool retire_private_equipment(const Scope& scope,uint32_t life,uint32_t actor) {
        if(retired_.size()>=65535 || !release_private_item(scope,life,actor,false))return false;
        retired_.insert(life);return true;
    }
    // Change topology only. Identity, domain, online status and local-life binding stay fixed.
    bool reparent(uint32_t life,uint32_t previous,uint32_t parent) {
        if(!complete() || !host_.count(life) || (previous && !host_.count(previous)) || (parent && !host_.count(parent)))return false;
        auto rows=catalog();auto& bound=local_.at(host_.at(life));
        if(!common_domain(bound.row.domain) || !bound.row.online ||
            bound.row.parent!=(previous?host_.at(previous):65535))return false;
        if(parent) { const auto& owner=local_.at(host_.at(parent)).row;if(!common_domain(owner.domain) || !owner.online)return false; }
        for(auto& row:rows)if(row.life==life)row.parent=parent?host_.at(parent):uint16_t(65535);
        if(!validate_snapshot_ids(rows))return false;
        bound.row.parent=parent?host_.at(parent):uint16_t(65535);return true;
    }
    template<class Lookup> bool resolve(const Scope& scope,uint32_t host_life,Lookup lookup,uint16_t& local) const
    {
        uint16_t id=65535;uint32_t expected=0,current=0;
        if (!candidate(scope,host_life,id,expected) || !lookup(id,current) || current!=expected) return false;
        local=id;return true;
    }
};
}
