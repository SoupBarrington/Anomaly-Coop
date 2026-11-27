#pragma once
#include "coop_snapshot_ids.h"
#include "coop_selected_types.h"
#include "coop_world_checkpoint.h"
#include <cmath>

namespace coop_world
{
// Initial values for the selected replicated fields, NOT a replacement for
// native Spawn_Write/Lua state. Only supported common, online sections are included.
struct SelectedState
{
    uint32_t life=0,parent_life=0,graph=0,node=0;
    uint8_t section=0,uses=0,max_uses=0;
    uint8_t dead=0;
    uint32_t level_death=0;
    uint64_t game_death=0;
    float health=0,condition=0;
    std::array<float,12> pose{};
    bool valid() const
    {
        if (!life || life==parent_life || (section!=1 && section!=2) ||
            !std::isfinite(health) || !std::isfinite(condition)) return false;
        if (section==1 && (condition!=0 || uses || max_uses)) return false;
        if (dead>1 || (!dead && (level_death || game_death))) return false;
        if (dead && (!level_death || health>0)) return false;
        if (section==2 && (health!=0 || dead || level_death || game_death)) return false;
        for (float v:pose) if (!std::isfinite(v) || (parent_life && v!=0)) return false;
        return true;
    }
};
struct SelectedBaseline
{
    coop_world_wire::SnapshotCheckpoint checkpoint;
    std::vector<SelectedState> rows;
};

// Reader must read current runtime state and check the exact registry life.
// Output is transactional; any missing selected online object rejects the table.
template<class Reader>
bool build_selected_baseline(const coop_world_wire::SnapshotCheckpoint& checkpoint,
    const std::vector<SnapshotID>& ids,Reader read,SelectedBaseline& out)
{
    if (!checkpoint.valid() || !validate_snapshot_ids(ids)) return false;
    std::map<uint16_t,const SnapshotID*> by_local;
    for (const auto& row:ids) by_local.emplace(row.local,&row);
    SelectedBaseline result;result.checkpoint=checkpoint;
    for (const auto& row:ids) {
        const uint8_t section=selected_kind(row.section.c_str());
        if (!section || !row.online || !common_domain(row.domain)) continue;
        SelectedState state;state.life=row.life;state.section=section;
        if (row.parent!=65535) {
            const auto parent=by_local.find(row.parent);
            if (parent==by_local.end() || !parent->second->online || !common_domain(parent->second->domain)) return false;
            state.parent_life=parent->second->life;
        }
        const auto life=state.life,parent_life=state.parent_life;
        if (!read(row,state) || state.life!=life || state.parent_life!=parent_life ||
            state.section!=section || !state.valid()) return false;
        result.rows.push_back(state);
    }
    std::sort(result.rows.begin(),result.rows.end(),[](const SelectedState& a,const SelectedState& b){return a.life<b.life;});
    out=std::move(result);return true;
}

constexpr size_t selected_header_bytes=40,selected_row_bytes=89;
inline void selected_put_float(uint8_t* out,float value)
{
    static_assert(sizeof(float)==4,"float32 required");
    uint32_t bits=0;std::memcpy(&bits,&value,4);coop_world_wire::write32(out,bits);
}
inline float selected_get_float(const uint8_t* in)
{
    const uint32_t bits=coop_world_wire::read32(in);float value=0;std::memcpy(&value,&bits,4);return value;
}
inline bool write_selected_state(const SelectedState& r,uint8_t* p)
{
    if (!p || !r.valid()) return false;
    coop_world_wire::write32(p,r.life);coop_world_wire::write32(p+4,r.parent_life);
    coop_world_wire::write32(p+8,r.graph);coop_world_wire::write32(p+12,r.node);
    p[16]=r.section;p[17]=r.parent_life?0:1;p[18]=r.uses;p[19]=r.max_uses;
    selected_put_float(p+20,r.health);selected_put_float(p+24,r.condition);
    for (unsigned n=0;n<12;++n) selected_put_float(p+28+n*4,r.pose[n]);
    p[76]=r.dead;
    coop_world_wire::write32(p+77,r.level_death);
    coop_world_wire::put(p+81,r.game_death,8);
    return true;
}
inline bool read_selected_state(const uint8_t* p,size_t size,SelectedState& out)
{
    if(!p || size!=selected_row_bytes)return false;
    SelectedState r;
        r.life=coop_world_wire::read32(p);r.parent_life=coop_world_wire::read32(p+4);
        r.graph=coop_world_wire::read32(p+8);r.node=coop_world_wire::read32(p+12);
        r.section=p[16];r.uses=p[18];r.max_uses=p[19];
        r.health=selected_get_float(p+20);r.condition=selected_get_float(p+24);
        for (unsigned n=0;n<12;++n) r.pose[n]=selected_get_float(p+28+n*4);
        r.dead=p[76];r.level_death=coop_world_wire::read32(p+77);r.game_death=coop_world_wire::get(p+81,8);
        if (!r.valid() || p[17]!=(r.parent_life?0:1)) return false;
        out=r;return true;
}
inline bool encode_selected_baseline(const SelectedBaseline& source,std::vector<uint8_t>& out)
{
    if (!source.checkpoint.valid() || source.rows.size()>65535) return false;
    uint32_t previous=0;
    for (const auto& row:source.rows) {
        if (!row.valid() || row.life<=previous) return false;
        previous=row.life;
    }
    std::vector<uint8_t> bytes(selected_header_bytes+source.rows.size()*selected_row_bytes);
    std::memcpy(bytes.data(),"CSB2",4);
    std::array<uint8_t,coop_world_wire::scope_bytes> scope{};
    if (!coop_world_wire::encode(source.checkpoint.scope,scope)) return false;
    std::memcpy(bytes.data()+4,scope.data(),scope.size());
    coop_world_wire::put(bytes.data()+20,source.checkpoint.snapshot_id,8);
    coop_world_wire::put(bytes.data()+28,source.checkpoint.base_sequence,8);
    coop_world_wire::write32(bytes.data()+36,static_cast<uint32_t>(source.rows.size()));
    for (size_t i=0;i<source.rows.size();++i) {
        auto* p=bytes.data()+selected_header_bytes+i*selected_row_bytes;const auto& r=source.rows[i];
        if (!write_selected_state(r,p)) return false;
    }
    out.swap(bytes);return true;
}
inline bool decode_selected_baseline(const uint8_t* in,size_t size,SelectedBaseline& out)
{
    if (!in || size<selected_header_bytes || std::memcmp(in,"CSB2",4)) return false;
    const auto count=coop_world_wire::read32(in+36);
    if (count>65535 || size!=selected_header_bytes+size_t(count)*selected_row_bytes) return false;
    SelectedBaseline result;
    if (!coop_world_wire::decode(in+4,16,result.checkpoint.scope)) return false;
    result.checkpoint.snapshot_id=coop_world_wire::get(in+20,8);
    result.checkpoint.base_sequence=coop_world_wire::get(in+28,8);
    if (!result.checkpoint.valid()) return false;
    result.rows.reserve(count);uint32_t previous=0;
    for (uint32_t i=0;i<count;++i) {
        const auto* p=in+selected_header_bytes+size_t(i)*selected_row_bytes;SelectedState r;
        if(!read_selected_state(p,selected_row_bytes,r) || r.life<=previous)return false;
        previous=r.life;result.rows.push_back(r);
    }
    out=std::move(result);return true;
}
}
