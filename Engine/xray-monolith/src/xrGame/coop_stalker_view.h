#pragma once
#include "coop_world_scope_wire.h"
#include "coop_stalker_vitals.h"
#include <array>
#include <cmath>
#include <cstring>
#include <set>
#include <vector>

class CAI_Stalker;
class CGameObject;
namespace coop_stalker_view
{
// Visual samples expire. Inventory, death and lifetime changes use the journal.
constexpr unsigned max_rows=40;
constexpr unsigned slice_ms=50;
struct Clip {
    uint64_t signature=0; // actual motion resource and cycle name
    uint16_t slot=0, index=0, phase=0;
    float speed=0;
};
struct Row {
    uint32_t life=0;
    uint64_t model=0;
    std::array<float,4> root{}; // world position and model heading
    std::array<Clip,4> parts{};
    bool hidden_flyer=false;
};
struct Frame {
    coop_world::Scope scope;
    uint64_t snapshot=0;
    std::vector<Row> rows;
};
inline bool valid(const Row& row)
{
    if(!row.life || !row.model)return false;
    for(unsigned i=0;i<4;++i)
        if(!std::isfinite(row.root[i]) || std::fabs(row.root[i])>(i==3?6.3f:100000.f))return false;
    for(const auto& c:row.parts)
        if(!std::isfinite(c.speed) || std::fabs(c.speed)>16.f ||
            (!c.signature && (c.slot || c.index || c.phase || c.speed)))return false;
    return true;
}
constexpr unsigned header_bytes=25, row_bytes=29, clip_bytes=18;
static_assert(header_bytes+max_rows*(row_bytes+4*clip_bytes)<8192,"presentation frame must fit the session buffer");
inline bool encode(const Frame& frame,std::vector<uint8_t>& output)
{
    std::array<uint8_t,16> scope{};
    if(!coop_world_wire::encode(frame.scope,scope) || !frame.snapshot || frame.rows.empty() || frame.rows.size()>max_rows)return false;
    std::vector<uint8_t> bytes(scope.begin(),scope.end());
    const auto put=[&](uint64_t value,unsigned width){
        auto offset=bytes.size();bytes.resize(offset+width);coop_world_wire::put(bytes.data()+offset,value,width);
    };
    const auto number=[&](float value){uint32_t bits;std::memcpy(&bits,&value,4);put(bits,4);};
    put(frame.snapshot,8);put(frame.rows.size(),1);
    std::set<uint32_t> lives;
    for(const auto& row:frame.rows) {
        if(!valid(row) || !lives.insert(row.life).second)return false;
        put(row.life,4);put(row.model,8);
        for(float v:row.root)number(v);
        unsigned mask=row.hidden_flyer?16:0;
        for(unsigned i=0;i<4;++i)if(row.parts[i].signature)mask|=1u<<i;
        put(mask,1);
        for(const auto& c:row.parts)if(c.signature) {
            put(c.signature,8);put(c.slot,2);put(c.index,2);put(c.phase,2);number(c.speed);
        }
    }
    output=std::move(bytes);return true;
}
inline bool decode(const uint8_t* bytes,size_t size,Frame& output)
{
    Frame frame;
    if(!bytes || size<header_bytes || !coop_world_wire::decode(bytes,16,frame.scope))return false;
    size_t offset=16;
    const auto get=[&](unsigned width){
        const auto n=coop_world_wire::get(bytes+offset,width);offset+=width;return n;
    };
    const auto number=[&](){const uint32_t bits=uint32_t(get(4));float v;std::memcpy(&v,&bits,4);return v;};
    frame.snapshot=get(8);
    const unsigned count=unsigned(get(1));
    if(!frame.snapshot || !count || count>max_rows)return false;
    std::set<uint32_t> lives;
    for(unsigned n=0;n<count;++n) {
        if(size-offset<row_bytes)return false;
        Row row;row.life=uint32_t(get(4));row.model=get(8);
        for(auto& v:row.root)v=number();
        const unsigned mask=unsigned(get(1));
        if(mask>31)return false;
        row.hidden_flyer=(mask&16)!=0;
        for(unsigned part=0;part<4;++part)if(mask&(1u<<part)) {
            if(size-offset<clip_bytes)return false;
            auto& c=row.parts[part];c.signature=get(8);c.slot=uint16_t(get(2));c.index=uint16_t(get(2));
            c.phase=uint16_t(get(2));c.speed=number();if(!c.signature)return false;
        }
        if(!valid(row) || !lives.insert(row.life).second)return false;
        frame.rows.push_back(row);
    }
    if(offset!=size)return false;
    output=std::move(frame);return true;
}

void clear();
bool bind_host(uint16_t local,uint32_t life);
void unbind_host(uint16_t local,uint32_t life);
uint32_t watched(uint16_t local);
bool read_bones(CAI_Stalker& npc,coop_world::StalkerVitals& event);
bool apply_vitals(const coop_world::Scope& scope,const coop_world::StalkerVitals& event,bool preflight);
void capture(Frame& frame);
void receive(const Frame& frame);
void update(CAI_Stalker* object);
// Returns an interpolated root for drawing a living mirror mutant. Physics keeps its journal pose.
Fmatrix* visual_root(CGameObject* object);
void status();
}
