#pragma once
#include "coop_selected_spawn.h"
#include "coop_world_protocol.h"

namespace coop_world {
// Candidate container only. Native bytes must still be parsed, checked against
// descriptor identity, and remapped before any engine import. CRC is not auth.
struct SelectedSpawnBundle {
    SelectedSpawnDescriptor descriptor;
    std::vector<uint8_t> native;
    std::map<uint16_t,uint32_t> navigation_lives;
    uint32_t skeleton_layout=0;
    std::vector<uint8_t> corpse_bones;
};
constexpr size_t spawn_native_limit=16*1024-1;
constexpr size_t spawn_bundle_header=12+selected_spawn_bytes;
// Every entry needs at least one 16-bit occurrence in the bounded STATE.
constexpr size_t spawn_reference_limit=spawn_native_limit/2;
constexpr size_t corpse_bones_limit=36+64*8;
inline bool encode_spawn_bundle(const SelectedSpawnBundle& b,std::vector<uint8_t>& out)
{
    if(b.native.size()<2 || b.native.size()>spawn_native_limit)return false;
    std::vector<uint8_t> descriptor;
    if(!encode_selected_spawn(b.descriptor,descriptor))return false;
    const bool corpse=b.descriptor.state.dead!=0;
    if(corpse) {
        if(b.corpse_bones.size()<44 || b.corpse_bones.size()>corpse_bones_limit)return false;
    } else if(!b.corpse_bones.empty() || b.skeleton_layout)return false;
    const bool extended=corpse || !b.navigation_lives.empty();
    if(extended && (b.descriptor.state.section!=1 || b.navigation_lives.size()>spawn_reference_limit))return false;
    const size_t table_bytes=extended ? 2+6*b.navigation_lives.size() : 0;
    std::vector<uint8_t> bytes(spawn_bundle_header+table_bytes+b.native.size()+(corpse?6+b.corpse_bones.size():0));
    bytes[0]='C';bytes[1]='S';bytes[2]='P';bytes[3]=corpse?'3':extended?'2':'1';
    coop_world_wire::put(bytes.data()+4,bytes.size()-spawn_bundle_header,4);
    std::copy(descriptor.begin(),descriptor.end(),bytes.begin()+12);
    size_t pos=spawn_bundle_header;
    if(extended) {
        coop_world_wire::put(bytes.data()+pos,b.navigation_lives.size(),2);pos+=2;
        std::set<uint32_t> lives;
        for(const auto& ref:b.navigation_lives) {
            if(ref.first==65535 || ref.first==b.descriptor.host_id || !ref.second ||
                ref.second==b.descriptor.state.life || !lives.insert(ref.second).second)return false;
            coop_world_wire::put(bytes.data()+pos,ref.first,2);
            coop_world_wire::put(bytes.data()+pos+2,ref.second,4);pos+=6;
        }
    }
    if(corpse) {
        coop_world_wire::put(bytes.data()+pos,b.skeleton_layout,4);
        coop_world_wire::put(bytes.data()+pos+4,b.corpse_bones.size(),2);
        pos+=6;std::copy(b.corpse_bones.begin(),b.corpse_bones.end(),bytes.begin()+pos);pos+=b.corpse_bones.size();
    }
    std::copy(b.native.begin(),b.native.end(),bytes.begin()+pos);
    coop_world_wire::put(bytes.data()+8,coop_world_wire::checksum(bytes.data()+12,bytes.size()-12),4);
    out.swap(bytes);return true;
}
inline bool decode_spawn_bundle(const uint8_t* data,size_t size,SelectedSpawnBundle& out)
{
    if(!data || size<spawn_bundle_header+2 || size>spawn_bundle_header+spawn_native_limit+2+6*spawn_reference_limit+6+corpse_bones_limit ||
        data[0]!='C' || data[1]!='S' || data[2]!='P' || data[3]<'1' || data[3]>'3')return false;
    const auto count=coop_world_wire::get(data+4,4);
    if(count!=size-spawn_bundle_header || coop_world_wire::get(data+8,4)!=coop_world_wire::checksum(data+12,size-12))return false;
    SelectedSpawnBundle b;
    if(!decode_selected_spawn(data+12,selected_spawn_bytes,b.descriptor))return false;
    size_t pos=spawn_bundle_header;
    const bool corpse=data[3]=='3';
    if(corpse!=(b.descriptor.state.dead!=0))return false;
    if(data[3]!='1') {
        const size_t entries=size_t(coop_world_wire::get(data+pos,2));pos+=2;
        if(b.descriptor.state.section!=1 || (!corpse&&!entries) || entries>spawn_reference_limit || entries>(size-pos)/6)return false;
        std::set<uint32_t> lives;
        for(size_t i=0;i<entries;++i,pos+=6) {
            const auto id=uint16_t(coop_world_wire::get(data+pos,2));
            const auto life=coop_world_wire::read32(data+pos+2);
            if(id==65535 || id==b.descriptor.host_id || !life || life==b.descriptor.state.life ||
                (!b.navigation_lives.empty() && id<=b.navigation_lives.rbegin()->first) || !lives.insert(life).second)return false;
            b.navigation_lives.emplace(id,life);
        }
    }
    if(corpse) {
        if(size-pos<6)return false;
        b.skeleton_layout=coop_world_wire::read32(data+pos);
        const auto length=size_t(coop_world_wire::get(data+pos+4,2));pos+=6;
        if(length<44 || length>corpse_bones_limit || length>size-pos)return false;
        b.corpse_bones.assign(data+pos,data+pos+length);pos+=length;
    }
    if(size-pos<2 || size-pos>spawn_native_limit)return false;
    b.native.assign(data+pos,data+size);
    out=std::move(b);return true;
}
}
