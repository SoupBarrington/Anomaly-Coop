#pragma once
#include "coop_selected_baseline.h"

namespace coop_world {
enum class InventoryForm : uint8_t { Item, Consumable, AmmoBox, Weapon };

struct MagazineState {
    uint8_t type=0;
    std::vector<uint8_t> rounds;
    bool empty() const { return !type && rounds.empty(); }
};

// Native online values. A cartridge index is meaningful only for the verified
// item section and its local set of ammunition types after upgrades are loaded.
struct InventoryState {
    uint32_t life=0;
    float condition=0;
    InventoryForm form=InventoryForm::Item;
    uint16_t quantity=0,capacity=0;
    uint8_t addons=0,scope=0,fire_mode=0;
    bool launcher=false,grenade_mode=false;
    MagazineState main,secondary;

    bool valid() const {
        if(!life || !std::isfinite(condition) || condition<0 || condition>1 ||
            form>InventoryForm::Weapon || quantity>capacity)return false;
        if(form==InventoryForm::Consumable && (!capacity || capacity>255))return false;
        if(form==InventoryForm::AmmoBox && !capacity)return false;
        if(form==InventoryForm::Weapon)
            return !quantity && !capacity && !(addons & ~7u) && main.rounds.size()<=2048 &&
                secondary.rounds.size()<=2048 && (launcher || (!grenade_mode && secondary.empty()));
        return (form!=InventoryForm::Item || !capacity) && !addons && !scope && !fire_mode &&
            !launcher && !grenade_mode && main.empty() && secondary.empty();
    }
};

inline bool write_inventory_state(const InventoryState& state,std::vector<uint8_t>& bytes) {
    if(!state.valid())return false;
    const size_t start=bytes.size();
    bytes.resize(start+24);
    auto* p=bytes.data()+start;
    coop_world_wire::put(p,state.life,4);
    selected_put_float(p+4,state.condition);
    p[8]=uint8_t(state.form);p[9]=uint8_t(state.launcher)|(uint8_t(state.grenade_mode)<<1);
    coop_world_wire::put(p+10,state.quantity,2);coop_world_wire::put(p+12,state.capacity,2);
    p[14]=state.addons;p[15]=state.scope;p[16]=state.fire_mode;
    p[17]=state.main.type;p[18]=state.secondary.type;p[19]=0;
    coop_world_wire::put(p+20,state.main.rounds.size(),2);
    coop_world_wire::put(p+22,state.secondary.rounds.size(),2);
    bytes.insert(bytes.end(),state.main.rounds.begin(),state.main.rounds.end());
    bytes.insert(bytes.end(),state.secondary.rounds.begin(),state.secondary.rounds.end());
    return true;
}

inline bool read_inventory_state(const uint8_t* p,size_t left,InventoryState& output,size_t& consumed) {
    if(!p || left<24 || p[8]>uint8_t(InventoryForm::Weapon) || p[9]>3 || p[19])return false;
    const size_t first=size_t(coop_world_wire::get(p+20,2)),second=size_t(coop_world_wire::get(p+22,2));
    if(first>2048 || second>2048 || first+second>left-24)return false;
    InventoryState state;state.life=coop_world_wire::read32(p);state.condition=selected_get_float(p+4);
    state.form=InventoryForm(p[8]);state.launcher=(p[9]&1)!=0;state.grenade_mode=(p[9]&2)!=0;
    state.quantity=uint16_t(coop_world_wire::get(p+10,2));state.capacity=uint16_t(coop_world_wire::get(p+12,2));
    state.addons=p[14];state.scope=p[15];state.fire_mode=p[16];
    state.main.type=p[17];state.secondary.type=p[18];
    state.main.rounds.assign(p+24,p+24+first);state.secondary.rounds.assign(p+24+first,p+24+first+second);
    if(!state.valid())return false;
    consumed=24+first+second;output=std::move(state);return true;
}
}
