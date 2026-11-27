#pragma once
#include "coop_stalker_presence.h"
#include <set>

namespace coop_world {
struct InventorySeed {
    uint32_t life=0,original_owner=0;
    uint16_t host_id=65535;
    std::string section,visual,pda_character,pda_info;
    std::vector<std::string> upgrades;
};

struct StalkerBirth {
    uint32_t life=0,graph=0,node=0,squad_life=0,terrain_life=0,money=0;
    uint16_t host_id=65535;
    int32_t community=0,rank=0,reputation=0;
    uint8_t team=0,squad=0,group=0;
    bool can_take=true,closed=false;
    std::array<float,3> position{},angles{};
    std::string section,visual,profile,character,name,translated,static_out,static_in;
    std::vector<uint32_t> out_restrictors,in_restrictors;
    std::vector<InventorySeed> items;
};

inline bool birth_token(const std::string& s,size_t limit,bool path=false) {
    if(s.empty() || s.size()>limit || s.find("..")!=std::string::npos || s.front()=='\\' || s.front()=='/')return false;
    for(unsigned char c:s)
        if(!(c>='a' && c<='z') && !(c>='A' && c<='Z') && !(c>='0' && c<='9') &&
            c!='_' && c!='-' && c!='.' && !(path && (c=='\\' || c=='/')))return false;
    return true;
}
inline bool valid_inventory_seed(const InventorySeed& item) {
    if(!item.life || item.host_id==65535 || !birth_token(item.section,63) || !birth_token(item.visual,200,true) ||
        item.upgrades.size()>64 || (!item.pda_character.empty() && !birth_token(item.pda_character,127)) ||
        (!item.pda_info.empty() && !birth_token(item.pda_info,127)))return false;
    std::set<std::string> seen;
    for(const auto& upgrade:item.upgrades)if(!birth_token(upgrade,127) || !seen.insert(upgrade).second)return false;
    return true;
}
template<class Put,class Text>
inline void write_inventory_seed(const InventorySeed& item,Put put,Text text) {
    put(item.life,4);put(item.host_id,2);put(item.original_owner,4);
    text(item.section);text(item.visual);text(item.pda_character);text(item.pda_info);
    put(uint32_t(item.upgrades.size()),1);for(const auto& upgrade:item.upgrades)text(upgrade);
}
template<class Get,class Text>
inline bool read_inventory_seed(InventorySeed& item,Get get,Text text) {
    item.life=get(4);item.host_id=uint16_t(get(2));item.original_owner=get(4);
    text(item.section);text(item.visual);text(item.pda_character);text(item.pda_info);
    const auto n=get(1);if(n>64)return false;
    for(unsigned j=0;j<n;++j){std::string upgrade;text(upgrade);item.upgrades.push_back(std::move(upgrade));}
    return valid_inventory_seed(item);
}
inline bool valid_stalker_birth(const StalkerBirth& b) {
    if(!b.life || b.host_id==65535 || b.graph>=65535 || b.node==UINT32_MAX ||
        !birth_token(b.section,63) || !birth_token(b.visual,200,true) || !birth_token(b.profile,127) ||
        !birth_token(b.character,127) || b.items.size()>512 || b.community<0 || b.community>255 ||
        b.name.empty() || b.name.size()>255 || b.translated.size()>255)return false;
    for(const auto* name:{&b.name,&b.translated})for(unsigned char c:*name)if(c<32 || c==127)return false;
    std::set<uint32_t> lives{b.life};std::set<uint16_t> ids{b.host_id};
    for(const auto& item:b.items)if(!valid_inventory_seed(item) || !lives.insert(item.life).second ||
        !ids.insert(item.host_id).second)return false;
    for(float v:b.position)if(!std::isfinite(v) || std::fabs(v)>100000)return false;
    for(float v:b.angles)if(!std::isfinite(v) || std::fabs(v)>7)return false;
    for(const auto* list:{&b.static_out,&b.static_in}) {
        if(list->size()>=4096)return false;
        size_t count=1,length=0;
        for(unsigned char c:*list) {
            if(c==','){if(++count>128)return false;length=0;}
            else if(c<32 || c==127 || ++length>=256)return false;
        }
    }
    for(auto ref:{b.squad_life,b.terrain_life})if(ref && lives.count(ref))return false;
    for(const auto* refs:{&b.out_restrictors,&b.in_restrictors}) {
        if(refs->size()>128)return false;
        std::set<uint32_t> unique;
        for(auto ref:*refs)if(!ref || lives.count(ref) || !unique.insert(ref).second)return false;
    }
    return true;
}

inline std::vector<SnapshotID> stalker_catalog_tree(const StalkerBirth& birth) {
    std::vector<SnapshotID> tree{{birth.host_id,65535,birth.life,ObjectDomain::CommonCreature,birth.section,false}};
    for(const auto& item:birth.items)tree.push_back({item.host_id,birth.host_id,item.life,ObjectDomain::CommonItem,item.section,false});
    return tree;
}
inline bool encode_stalker_birth(const StalkerBirth& b,std::vector<uint8_t>& output) {
    if(!valid_stalker_birth(b))return false;
    std::vector<uint8_t> data{1};
    auto put=[&](uint32_t v,unsigned count){for(unsigned i=0;i<count;++i)data.push_back(uint8_t(v>>(8*i)));};
    auto text=[&](const std::string& s){put(uint32_t(s.size()),1);data.insert(data.end(),s.begin(),s.end());};
    auto real=[&](float v){uint32_t bits;std::memcpy(&bits,&v,4);put(bits,4);};
    put(b.host_id,2);put(b.graph,2);put(b.node,4);put(b.squad_life,4);put(b.terrain_life,4);
    put(b.money,4);put(uint32_t(b.community),4);put(uint32_t(b.rank),4);put(uint32_t(b.reputation),4);
    put(b.team,1);put(b.squad,1);put(b.group,1);put(unsigned(b.can_take)|(unsigned(b.closed)<<1),1);
    for(float v:b.position)real(v);
    for(float v:b.angles)real(v);
    for(const auto* s:{&b.section,&b.visual,&b.profile,&b.character,&b.name,&b.translated})text(*s);
    for(const auto* list:{&b.static_out,&b.static_in}) {
        put(uint32_t(list->size()),2);data.insert(data.end(),list->begin(),list->end());
    }
    for(const auto* refs:{&b.out_restrictors,&b.in_restrictors}) {
        put(uint32_t(refs->size()),1);for(auto ref:*refs)put(ref,4);
    }
    put(uint32_t(b.items.size()),2);
    for(const auto& item:b.items) {
        write_inventory_seed(item,put,text);
        if(data.size()>65536)return false;
    }
    output=std::move(data);return true;
}

inline bool decode_stalker_birth(uint32_t life,const std::vector<uint8_t>& data,StalkerBirth& output) {
    if(data.empty() || data.size()>65536 || data.front()!=1)return false;
    size_t cursor=1;bool valid=true;
    auto get=[&](unsigned count)->uint32_t {
        if(count>data.size()-cursor){valid=false;return 0;}
        const auto v=uint32_t(coop_world_wire::get(data.data()+cursor,count));cursor+=count;return v;
    };
    auto text=[&](std::string& s){const auto n=get(1);if(n>data.size()-cursor){valid=false;return;}
        s.assign(data.begin()+cursor,data.begin()+cursor+n);cursor+=n;};
    auto real=[&](){auto bits=get(4);float v;std::memcpy(&v,&bits,4);return v;};
    StalkerBirth b;b.life=life;b.host_id=uint16_t(get(2));b.graph=get(2);b.node=get(4);
    b.squad_life=get(4);b.terrain_life=get(4);b.money=get(4);b.community=int32_t(get(4));b.rank=int32_t(get(4));b.reputation=int32_t(get(4));
    b.team=uint8_t(get(1));b.squad=uint8_t(get(1));b.group=uint8_t(get(1));const auto flags=get(1);
    if(flags>3)return false;
    b.can_take=(flags&1)!=0;b.closed=(flags&2)!=0;
    for(auto& v:b.position)v=real();
    for(auto& v:b.angles)v=real();
    for(auto* s:{&b.section,&b.visual,&b.profile,&b.character,&b.name,&b.translated})text(*s);
    for(auto* list:{&b.static_out,&b.static_in}) {
        const auto n=get(2);if(n>=4096 || n>data.size()-cursor)return false;
        list->assign(data.begin()+cursor,data.begin()+cursor+n);cursor+=n;
    }
    for(auto* refs:{&b.out_restrictors,&b.in_restrictors}) {
        const auto n=get(1);if(n>128)return false;
        for(unsigned i=0;i<n;++i)refs->push_back(get(4));
    }
    const auto count=get(2);if(count>512)return false;
    for(unsigned i=0;i<count && valid;++i) {
        InventorySeed item;if(!read_inventory_seed(item,get,text))return false;
        b.items.push_back(std::move(item));
    }
    if(!valid || cursor!=data.size() || !valid_stalker_birth(b))return false;
    output=std::move(b);return true;
}
}
