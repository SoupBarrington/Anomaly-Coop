#pragma once
#include "coop_selected_baseline.h"
#include "coop_stalker_vitals.h"
#include "coop_inventory_state.h"

namespace coop_world
{
// A saved stalker and its attached inventory enter/leave the online level
// together. Only host lives cross the wire. Item sections and owners already
// belong to the checked snapshot catalog.
struct StalkerPresence {
    uint32_t life=0, graph=0, node=0;
    bool online=false,storage_box=false;
    std::array<float,3> position{}, angles{};
    std::vector<uint32_t> children;
    std::vector<SelectedState> medicine;
    std::vector<InventoryState> gear;
    StalkerVitals vitals;
};

inline bool valid_presence(const StalkerPresence& p)
{
    if(!p.life || p.graph>=65535 || p.node==UINT32_MAX || p.children.size()>512 ||
        p.medicine.size()>p.children.size())return false;
    for(float v:p.position)if(!std::isfinite(v) || std::fabs(v)>100000)return false;
    for(float v:p.angles)if(!std::isfinite(v) || std::fabs(v)>7)return false;
    uint32_t previous=0;
    for(auto child:p.children) {
        if(child<=previous || child==p.life)return false;
        previous=child;
    }
    if(!p.online)return p.medicine.empty() && p.gear.empty() && p.vitals.life==0;
    if(p.gear.size()!=p.children.size())return false;
    for(size_t i=0;i<p.gear.size();++i)if(!p.gear[i].valid() || p.gear[i].life!=p.children[i])return false;
    if(p.storage_box ? p.vitals.life!=0 : (p.vitals.life!=p.life || !p.vitals.valid() || std::fabs(p.vitals.health)>10000))return false;
    previous=0;
    for(const auto& m:p.medicine) {
        if(!m.valid() || m.section!=2 || m.life<=previous || m.parent_life!=p.life ||
            !m.max_uses || m.uses>m.max_uses || m.condition<0 || m.condition>1 ||
            !std::binary_search(p.children.begin(),p.children.end(),m.life))return false;
        const auto& item=p.gear[size_t(std::lower_bound(p.children.begin(),p.children.end(),m.life)-p.children.begin())];
        if(item.form!=InventoryForm::Consumable || item.condition!=m.condition || item.quantity!=m.uses || item.capacity!=m.max_uses)return false;
        previous=m.life;
    }
    return true;
}

inline bool encode_presence(const StalkerPresence& p,std::vector<uint8_t>& out)
{
    if(!valid_presence(p))return false;
    std::vector<uint8_t> vitals;
    if(p.online && !p.storage_box && !encode_stalker_vitals(p.vitals,vitals))return false;
    std::vector<uint8_t> bytes(40+4*p.children.size()+selected_row_bytes*p.medicine.size());
    bytes[0]=p.storage_box?3:2;bytes[1]=p.online?1:0;
    coop_world_wire::put(bytes.data()+2,p.graph,4);
    coop_world_wire::put(bytes.data()+6,p.node,4);
    for(unsigned i=0;i<3;++i) {
        selected_put_float(bytes.data()+10+4*i,p.position[i]);
        selected_put_float(bytes.data()+22+4*i,p.angles[i]);
    }
    coop_world_wire::put(bytes.data()+34,p.children.size(),2);
    coop_world_wire::put(bytes.data()+36,p.medicine.size(),2);
    coop_world_wire::put(bytes.data()+38,vitals.size(),2);
    size_t offset=40;
    for(auto child:p.children) {coop_world_wire::put(bytes.data()+offset,child,4);offset+=4;}
    for(const auto& item:p.medicine) {
        if(!write_selected_state(item,bytes.data()+offset))return false;
        offset+=selected_row_bytes;
    }
    bytes.insert(bytes.end(),vitals.begin(),vitals.end());
    for(const auto& item:p.gear) {
        if(!write_inventory_state(item,bytes) || bytes.size()>65536)return false;
    }
    out=std::move(bytes);return true;
}

inline bool decode_presence(uint32_t life,const std::vector<uint8_t>& bytes,StalkerPresence& out)
{
    if(bytes.size()<40 || bytes.size()>65536 || (bytes[0]!=2 && bytes[0]!=3) || bytes[1]>1)return false;
    const auto n=coop_world_wire::get(bytes.data()+34,2),m=coop_world_wire::get(bytes.data()+36,2);
    const auto length=coop_world_wire::get(bytes.data()+38,2);
    if(n>512 || m>n || bytes.size()<40+n*4+m*selected_row_bytes+length)return false;
    StalkerPresence p;p.life=life;p.online=bytes[1]!=0;p.storage_box=bytes[0]==3;
    p.graph=coop_world_wire::read32(bytes.data()+2);p.node=coop_world_wire::read32(bytes.data()+6);
    for(unsigned i=0;i<3;++i) {
        p.position[i]=selected_get_float(bytes.data()+10+i*4);
        p.angles[i]=selected_get_float(bytes.data()+22+i*4);
    }
    size_t offset=40;
    for(unsigned i=0;i<n;++i) {p.children.push_back(coop_world_wire::read32(bytes.data()+offset));offset+=4;}
    for(unsigned i=0;i<m;++i) {
        SelectedState item;
        if(!read_selected_state(bytes.data()+offset,selected_row_bytes,item))return false;
        p.medicine.push_back(item);offset+=selected_row_bytes;
    }
    if(p.online) {
        if(p.storage_box ? length!=0 : !decode_stalker_vitals(life,{bytes.begin()+offset,bytes.begin()+offset+length},p.vitals))return false;
        offset+=length;
        for(unsigned i=0;i<n;++i) {
            size_t consumed=0;InventoryState gear;
            if(!read_inventory_state(bytes.data()+offset,bytes.size()-offset,gear,consumed))return false;
            p.gear.push_back(std::move(gear));offset+=consumed;
        }
    } else if(length)return false;
    if(offset!=bytes.size() || !valid_presence(p))return false;
    out=std::move(p);return true;
}
}
