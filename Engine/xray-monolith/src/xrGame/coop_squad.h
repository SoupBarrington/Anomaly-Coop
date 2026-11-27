#pragma once
#include "coop_stalker_birth.h"

namespace coop_world {
enum class SquadOp : uint8_t { Birth, Presence, Member, Retire, Depart, Return };
struct SquadChange {
    SquadOp op=SquadOp::Birth;
    uint32_t life=0,from=0,to=0,graph=0,node=0;
    uint16_t host_id=65535;
    bool online=false;
    std::string section;
    std::array<float,3> position{};
};

inline bool encode_squad(const SquadChange& change,std::vector<uint8_t>& out) {
    if(!change.life || change.op>SquadOp::Return || (change.op==SquadOp::Depart && change.online))return false;
    std::vector<uint8_t> bytes{1,uint8_t(change.op)};
    auto put=[&](uint32_t n,unsigned size){for(unsigned i=0;i<size;++i)bytes.push_back(uint8_t(n>>(8*i)));};
    if(change.op==SquadOp::Member) {
        if(change.from==change.to || change.life==change.from || change.life==change.to)return false;
        put(change.from,4);put(change.to,4);
    } else if(change.op!=SquadOp::Retire) {
        if(change.host_id==65535 || change.graph>=65535 || change.node==UINT32_MAX || !birth_token(change.section,63))return false;
        put(change.online,1);put(change.graph,2);put(change.node,4);
        for(auto value:change.position) {
            if(!std::isfinite(value) || std::fabs(value)>100000)return false;
            uint32_t bits;std::memcpy(&bits,&value,4);put(bits,4);
        }
        put(change.host_id,2);
        bytes.insert(bytes.end(),change.section.begin(),change.section.end());
    }
    out=std::move(bytes);return true;
}
inline bool decode_squad(uint32_t life,const std::vector<uint8_t>& bytes,SquadChange& out) {
    if(bytes.size()<2 || bytes[0]!=1 || bytes[1]>uint8_t(SquadOp::Return))return false;
    SquadChange change;change.life=life;change.op=SquadOp(bytes[1]);
    if(change.op==SquadOp::Member) {
        if(bytes.size()!=10)return false;
        change.from=coop_world_wire::read32(bytes.data()+2);change.to=coop_world_wire::read32(bytes.data()+6);
    } else if(change.op==SquadOp::Retire) {
        if(bytes.size()!=2)return false;
    } else {
        if(bytes.size()<24 || bytes.size()>86 || bytes[2]>1)return false;
        change.online=bytes[2]!=0;change.graph=uint32_t(coop_world_wire::get(bytes.data()+3,2));
        change.node=coop_world_wire::read32(bytes.data()+5);
        for(unsigned i=0;i<3;++i)change.position[i]=selected_get_float(bytes.data()+9+i*4);
        change.host_id=uint16_t(coop_world_wire::get(bytes.data()+21,2));
        change.section.assign(bytes.begin()+23,bytes.end());
    }
    std::vector<uint8_t> checked;
    if(!encode_squad(change,checked) || checked!=bytes)return false;
    out=std::move(change);return true;
}
}
