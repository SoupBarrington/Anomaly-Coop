#pragma once
#include "coop_stalker_birth.h"

namespace coop_world {
struct StorageBox {
    uint32_t life=0,graph=0,node=0;
    uint16_t host_id=65535;
    bool birth=false,closed=false,can_take=true;
    std::string tip,section,visual;
    std::array<float,3> position{},angles{};
};

inline bool encode_box(const StorageBox& box,std::vector<uint8_t>& output)
{
    if(!box.life || box.tip.size()>255 || std::any_of(box.tip.begin(),box.tip.end(),
        [](unsigned char c){return c<32 || c==127;}))return false;
    const auto flags=uint8_t(uint8_t(box.birth)|(uint8_t(box.closed)<<1)|(uint8_t(box.can_take)<<2));
    std::vector<uint8_t> bytes{1,flags,uint8_t(box.tip.size())};
    bytes.insert(bytes.end(),box.tip.begin(),box.tip.end());
    if(box.birth) {
        if(box.host_id==65535 || box.graph>=65535 || box.node==UINT32_MAX ||
            !birth_token(box.section,63) || (!box.visual.empty() && !birth_token(box.visual,200,true)))return false;
        const size_t offset=bytes.size();bytes.resize(offset+32);
        auto* p=bytes.data()+offset;
        coop_world_wire::put(p,box.host_id,2);coop_world_wire::put(p+2,box.graph,2);coop_world_wire::put(p+4,box.node,4);
        for(size_t i=0;i<3;++i) {
            if(!std::isfinite(box.position[i]) || std::fabs(box.position[i])>100000 ||
                !std::isfinite(box.angles[i]) || std::fabs(box.angles[i])>7)return false;
            selected_put_float(p+8+4*i,box.position[i]);selected_put_float(p+20+4*i,box.angles[i]);
        }
        for(const auto* str:{&box.section,&box.visual}) {
            bytes.push_back(uint8_t(str->size()));bytes.insert(bytes.end(),str->begin(),str->end());
        }
    }
    output=std::move(bytes);return true;
}
inline bool decode_box(uint32_t life,const std::vector<uint8_t>& bytes,StorageBox& out)
{
    if(bytes.size()<3 || bytes.size()>560 || bytes[0]!=1 || bytes[1]>7)return false;
    StorageBox box;box.life=life;box.birth=(bytes[1]&1)!=0;box.closed=(bytes[1]&2)!=0;box.can_take=(bytes[1]&4)!=0;
    size_t pos=2;
    const auto text=[&](std::string& str) {
        if(pos==bytes.size())return false;
        const auto length=bytes[pos++];if(length>bytes.size()-pos)return false;
        str.assign(bytes.begin()+pos,bytes.begin()+pos+length);pos+=length;return true;
    };
    if(!text(box.tip))return false;
    if(box.birth) {
        if(bytes.size()-pos<32)return false;
        const auto* p=bytes.data()+pos;pos+=32;
        box.host_id=uint16_t(coop_world_wire::get(p,2));box.graph=uint32_t(coop_world_wire::get(p+2,2));box.node=coop_world_wire::read32(p+4);
        for(size_t i=0;i<3;++i){box.position[i]=selected_get_float(p+8+4*i);box.angles[i]=selected_get_float(p+20+4*i);}
        if(!text(box.section) || !text(box.visual))return false;
    }
    std::vector<uint8_t> checked;
    if(pos!=bytes.size() || !encode_box(box,checked) || checked!=bytes)return false;
    out=std::move(box);return true;
}
}
