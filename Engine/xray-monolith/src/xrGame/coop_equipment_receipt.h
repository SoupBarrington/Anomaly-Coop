#pragma once
#include "coop_stalker_birth.h"

namespace coop_world {
struct MagazineDefinition {
    uint16_t capacity=0;
    std::vector<std::string> types;

    bool accepts(const MagazineState& magazine) const {
        if(capacity>2048 || types.size()>64 || (types.empty() && (capacity || !magazine.empty())))return false;
        for(const auto& type:types)if(!birth_token(type,63))return false;
        if(types.empty())return true;
        return magazine.type<types.size() && magazine.rounds.size()<=size_t(capacity)+1 &&
            std::all_of(magazine.rounds.begin(),magazine.rounds.end(),[&](uint8_t type){return type<types.size();});
    }
};
struct EquipmentReceipt {
    InventorySeed item;
    InventoryState contents;
    bool has_magazines=false;
    MagazineDefinition bullets,grenades;

    bool magazines_valid() const {
        if(!has_magazines)return true; // Version 1 deliveries can survive a host save/load.
        return contents.form==InventoryForm::Weapon &&
            bullets.accepts(contents.grenade_mode?contents.secondary:contents.main) &&
            grenades.accepts(contents.grenade_mode?contents.main:contents.secondary) &&
            (contents.launcher || (grenades.types.empty() && !grenades.capacity));
    }
};

// Reserve space for the request, action phase and fixed result header.
constexpr size_t equipment_limit=8000;
inline bool encode_equipment(const EquipmentReceipt& receipt,std::vector<uint8_t>& out) {
    const auto& item=receipt.item;
    if(!valid_inventory_seed(item) || receipt.contents.life!=item.life || !receipt.contents.valid() ||
        shared_consumable(item.section.c_str()))return false;
    if(!receipt.magazines_valid())return false;
    std::vector<uint8_t> bytes{uint8_t(receipt.has_magazines?2:1)};
    auto put=[&](uint32_t v,unsigned n){for(unsigned i=0;i<n;++i)bytes.push_back(uint8_t(v>>(8*i)));};
    auto text=[&](const std::string& s){put(uint32_t(s.size()),1);bytes.insert(bytes.end(),s.begin(),s.end());};
    write_inventory_seed(item,put,text);
    if(receipt.has_magazines)for(const auto* magazine:{&receipt.bullets,&receipt.grenades}) {
        put(magazine->capacity,2);put(uint32_t(magazine->types.size()),1);
        for(const auto& type:magazine->types)text(type);
    }
    if(!write_inventory_state(receipt.contents,bytes) || bytes.size()>equipment_limit)return false;
    out=std::move(bytes);return true;
}
inline bool decode_equipment(const std::vector<uint8_t>& bytes,uint32_t life,EquipmentReceipt& out) {
    if(!life || bytes.empty() || bytes.size()>equipment_limit || (bytes.front()!=1 && bytes.front()!=2))return false;
    size_t pos=1;bool ok=true;
    auto get=[&](unsigned n)->uint32_t {
        if(n>bytes.size()-pos){ok=false;return 0;}
        const auto v=uint32_t(coop_world_wire::get(bytes.data()+pos,n));pos+=n;return v;
    };
    auto text=[&](std::string& s){auto n=get(1);if(n>bytes.size()-pos){ok=false;return;}
        s.assign(bytes.begin()+pos,bytes.begin()+pos+n);pos+=n;};
    EquipmentReceipt r;size_t used=0;
    if(!read_inventory_seed(r.item,get,text) || !ok || r.item.life!=life || shared_consumable(r.item.section.c_str()))return false;
    r.has_magazines=bytes.front()==2;
    if(r.has_magazines)for(auto* magazine:{&r.bullets,&r.grenades}) {
        magazine->capacity=uint16_t(get(2));
        const auto count=get(1);if(!ok || count>64)return false;
        for(unsigned i=0;i<count;++i){std::string type;text(type);if(!ok)return false;magazine->types.push_back(std::move(type));}
    }
    if(!read_inventory_state(bytes.data()+pos,bytes.size()-pos,r.contents,used) || used!=bytes.size()-pos ||
        r.contents.life!=life || !r.magazines_valid())return false;
    out=std::move(r);return true;
}
inline bool equipment_funded(const std::vector<uint8_t>& original,const std::vector<uint8_t>& returned,uint32_t life,bool pooled_ammo=false) {
    EquipmentReceipt a,b;
    if(!decode_equipment(original,life,a) || !decode_equipment(returned,life,b))return false;
    const auto& paid=a.contents;const auto& now=b.contents;
    if(now.form!=paid.form || now.capacity!=paid.capacity || ((now.form!=InventoryForm::AmmoBox || !pooled_ammo) && now.quantity>paid.quantity) || now.condition>paid.condition ||
        now.launcher!=paid.launcher || (now.addons & ~paid.addons) || now.scope!=paid.scope)return false;
    const auto funded_rounds=[](const MagazineState& from,const MagazineState& to){
        std::array<unsigned,256> count{};
        for(auto type:from.rounds)++count[type];
        for(auto type:to.rounds){if(!count[type])return false;--count[type];}
        return true;
    };
    const bool flip=paid.grenade_mode!=now.grenade_mode;
    if((!pooled_ammo || !a.has_magazines) && (!funded_rounds(paid.main,flip?now.secondary:now.main) || !funded_rounds(paid.secondary,flip?now.main:now.secondary)))return false;
    // Compare every immutable native field, including original PDA owner and upgrades.
    b.contents=a.contents;
    std::vector<uint8_t> normalized;
    return encode_equipment(b,normalized) && normalized==original;
}
}
