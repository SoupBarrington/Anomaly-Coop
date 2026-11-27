#pragma once
#include "coop_stalker_birth.h"
#include "coop_initial_pose.h"

namespace coop_world {
// An inventory object that becomes visible after its owner was introduced.
// The event envelope supplies the authority life and the owner's life.
struct InventoryBirth {
    InventorySeed item;
    InventoryState state;
    uint32_t owner=0,graph=0,node=0,private_actor=0;
    std::array<float,3> position{},angles{};
};

inline bool valid_inventory_birth(const InventoryBirth& b) {
    if(!valid_inventory_seed(b.item) || !b.state.valid() || b.item.life!=b.state.life ||
        (b.private_actor && (b.private_actor==b.item.life || b.private_actor==b.owner)) ||
        b.item.life==b.owner || b.item.original_owner==b.item.life || shared_consumable(b.item.section.c_str()) ||
        b.graph>=65535 || b.node==UINT32_MAX)return false;
    for(float v:b.position)if(!std::isfinite(v) || std::fabs(v)>100000)return false;
    for(float v:b.angles)if(!std::isfinite(v) || std::fabs(v)>7)return false;
    return true;
}
inline bool encode_inventory_birth(const InventoryBirth& b,std::vector<uint8_t>& out) {
    if(!valid_inventory_birth(b))return false;
    std::vector<uint8_t> data(b.private_actor?35:31);data[0]=b.private_actor?2:1;
    if(b.private_actor)coop_world_wire::put(data.data()+31,b.private_actor,4);
    coop_world_wire::put(data.data()+1,b.graph,2);coop_world_wire::put(data.data()+3,b.node,4);
    for(size_t i=0;i<3;++i) {
        selected_put_float(data.data()+7+4*i,b.position[i]);selected_put_float(data.data()+19+4*i,b.angles[i]);
    }
    auto put=[&](uint32_t v,unsigned n){for(unsigned i=0;i<n;++i)data.push_back(uint8_t(v>>(8*i)));};
    auto text=[&](const std::string& s){put(uint32_t(s.size()),1);data.insert(data.end(),s.begin(),s.end());};
    write_inventory_seed(b.item,put,text);
    if(!write_inventory_state(b.state,data))return false;
    out=std::move(data);return true;
}
inline bool decode_inventory_birth(uint32_t life,uint32_t owner,const std::vector<uint8_t>& bytes,InventoryBirth& out) {
    if(bytes.size()<31 || bytes.size()>65536 || (bytes[0]!=1 && (bytes[0]!=2 || bytes.size()<35)))return false;
    InventoryBirth b;b.owner=owner;b.graph=uint32_t(coop_world_wire::get(bytes.data()+1,2));b.node=coop_world_wire::read32(bytes.data()+3);
    for(size_t i=0;i<3;++i) {
        b.position[i]=selected_get_float(bytes.data()+7+4*i);b.angles[i]=selected_get_float(bytes.data()+19+4*i);
    }
    if(bytes[0]==2 && !(b.private_actor=coop_world_wire::read32(bytes.data()+31)))return false;
    size_t pos=b.private_actor?35:31;bool ok=true;
    auto get=[&](unsigned n)->uint32_t {
        if(n>bytes.size()-pos){ok=false;return 0;}
        const auto value=uint32_t(coop_world_wire::get(bytes.data()+pos,n));pos+=n;return value;
    };
    auto text=[&](std::string& s){
        const auto n=get(1);if(n>bytes.size()-pos){ok=false;return;}
        s.assign(bytes.begin()+pos,bytes.begin()+pos+n);pos+=n;
    };
    size_t consumed=0;
    if(!read_inventory_seed(b.item,get,text) || !ok || b.item.life!=life ||
        !read_inventory_state(bytes.data()+pos,bytes.size()-pos,b.state,consumed) || consumed!=bytes.size()-pos ||
        !valid_inventory_birth(b))return false;
    out=std::move(b);return true;
}

// A dormant root retains its A-Life object and both lifetime keys. A wake
// carries all item state, including changes made by authority while asleep.
struct GroundPresence {
    uint32_t life=0;
    uint16_t host_id=65535;
    bool online=false;
    InventoryBirth wake;
};
inline bool decode_ground_presence(uint32_t life,const std::vector<uint8_t>& bytes,GroundPresence& out) {
    if(!life || bytes.empty())return false;
    GroundPresence event;event.life=life;
    if(bytes[0]==0) {
        if(bytes.size()!=3)return false;
        event.host_id=uint16_t(coop_world_wire::get(bytes.data()+1,2));
    } else {
        if(!decode_inventory_birth(life,0,bytes,event.wake) || event.wake.private_actor)return false;
        event.online=true;event.host_id=event.wake.item.host_id;
    }
    if(!event.host_id || event.host_id==65535)return false;
    out=std::move(event);return true;
}

struct InventoryGroundPose {
    uint32_t life=0,graph=0,node=0;
    std::array<float,12> pose{};
    bool valid() const {
        return life && graph<65535 && node!=UINT32_MAX && initial_pose_rigid(pose) &&
            std::fabs(pose[9])<=100000 && std::fabs(pose[10])<=100000 && std::fabs(pose[11])<=100000;
    }
};
inline bool encode_ground_pose(const InventoryGroundPose& p,std::vector<uint8_t>& out) {
    if(!p.valid())return false;
    std::vector<uint8_t> bytes(55);bytes[0]=1;
    coop_world_wire::put(bytes.data()+1,p.graph,2);coop_world_wire::put(bytes.data()+3,p.node,4);
    for(size_t i=0;i<12;++i)selected_put_float(bytes.data()+7+4*i,p.pose[i]);
    out=std::move(bytes);return true;
}
inline bool decode_ground_pose(uint32_t life,const std::vector<uint8_t>& bytes,InventoryGroundPose& out) {
    if(bytes.size()!=55 || bytes[0]!=1)return false;
    InventoryGroundPose p;p.life=life;p.graph=uint32_t(coop_world_wire::get(bytes.data()+1,2));
    p.node=coop_world_wire::read32(bytes.data()+3);
    for(size_t i=0;i<12;++i)p.pose[i]=selected_get_float(bytes.data()+7+4*i);
    if(!p.valid())return false;
    out=p;return true;
}

struct InventoryMove {
    uint32_t life=0,from=0,to=0,graph=0,node=0;
    std::array<float,12> pose{};
    InventoryState contents;
    bool valid() const {
        if(!life || from==to || from==life || to==life || graph>=65535 || node==UINT32_MAX ||
            contents.life!=life || !contents.valid())return false;
        if(to)return std::all_of(pose.begin(),pose.end(),[](float f){return f==0;});
        return initial_pose_rigid(pose) && std::fabs(pose[9])<=100000 && std::fabs(pose[10])<=100000 && std::fabs(pose[11])<=100000;
    }
};
inline bool encode_inventory_move(const InventoryMove& event,std::vector<uint8_t>& out) {
    if(!event.valid())return false;
    std::vector<uint8_t> bytes(59);bytes[0]=1;
    coop_world_wire::put(bytes.data()+1,event.from,4);coop_world_wire::put(bytes.data()+5,event.graph,2);
    coop_world_wire::put(bytes.data()+7,event.node,4);
    for(size_t i=0;i<12;++i)selected_put_float(bytes.data()+11+i*4,event.pose[i]);
    if(!write_inventory_state(event.contents,bytes))return false;
    out=std::move(bytes);return true;
}
inline bool decode_inventory_move(uint32_t life,uint32_t to,const std::vector<uint8_t>& bytes,InventoryMove& out) {
    if(bytes.size()<59 || bytes[0]!=1)return false;
    InventoryMove event;event.life=life;event.to=to;event.from=coop_world_wire::read32(bytes.data()+1);
    event.graph=uint32_t(coop_world_wire::get(bytes.data()+5,2));event.node=coop_world_wire::read32(bytes.data()+7);
    for(size_t i=0;i<12;++i)event.pose[i]=selected_get_float(bytes.data()+11+i*4);
    size_t n=0;
    if(!read_inventory_state(bytes.data()+59,bytes.size()-59,event.contents,n) || n!=bytes.size()-59 || !event.valid())return false;
    out=std::move(event);return true;
}
}
