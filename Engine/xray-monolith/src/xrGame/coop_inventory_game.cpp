#include "stdafx.h"
#include "coop_inventory_game.h"
#include "coop_world.h"
#include "GameObject.h"
#include "inventory_item.h"
#include "eatable_item.h"
#include "WeaponAmmo.h"
#include "WeaponMagazinedWGrenade.h"
#include "xrServer_Objects_ALife_Items.h"
#include "xrServer.h"
#include "Level.h"

using coop_world::InventoryForm;
using coop_world::InventoryState;
using coop_world::MagazineState;

struct CoopInventoryAccess {
    // Only called after validating a received inventory against its registered native object.
    static void restore_uses(CEatableItem& item,u8 uses) { item.m_iRemainingUses=uses; }
    static bool read_definitions(CWeapon& weapon,coop_world::EquipmentReceipt& receipt) {
        auto* gl=smart_cast<CWeaponMagazinedWGrenade*>(&weapon);
        const bool swapped=gl && gl->GetGrenadeLauncherMode();
        const auto read=[](coop_world::MagazineDefinition& out,int capacity,const xr_vector<shared_str>& types) {
            if(capacity>2048 || (capacity<0 && !types.empty()) || types.size()>64)return false;
            out.capacity=capacity<0?0:u16(capacity);
            for(const auto& type:types){if(!type.c_str())return false;out.types.emplace_back(type.c_str());}
            return true;
        };
        receipt.has_magazines=true;
        return read(swapped?receipt.grenades:receipt.bullets,weapon.GetAmmoMagSize(),weapon.m_ammoTypes) &&
            (!gl || read(swapped?receipt.bullets:receipt.grenades,gl->GetAmmoMagSize2(),gl->m_ammoTypes2)) &&
            receipt.magazines_valid();
    }
    static bool read_weapon(CWeapon& weapon,InventoryState& state) {
        const auto magazine=[](MagazineState& out,u8 type,const xr_vector<CCartridge>& rounds) {
            out.type=type;
            for(const auto& c:rounds)out.rounds.push_back(c.m_LocalAmmoType);
        };
        state.form=InventoryForm::Weapon;state.addons=weapon.GetAddonsState();state.scope=weapon.m_cur_scope;
        if(weapon.GetAmmoElapsed()!=int(weapon.m_magazine.size()))return false;
        magazine(state.main,weapon.m_ammoType,weapon.m_magazine);
        if(auto* mag=smart_cast<CWeaponMagazined*>(&weapon)) {
            if(!mag->m_aFireModes.empty()) {
                if(mag->m_iCurFireMode<0 || size_t(mag->m_iCurFireMode)>=mag->m_aFireModes.size())return false;
                state.fire_mode=u8(mag->m_iCurFireMode);
            }
        }
        if(auto* gl=smart_cast<CWeaponMagazinedWGrenade*>(&weapon)) {
            state.launcher=true;state.grenade_mode=gl->GetGrenadeLauncherMode();
            if(gl->GetAmmoElapsed2()!=int(gl->m_magazine2.size()))return false;
            magazine(state.secondary,gl->m_ammoType2,gl->m_magazine2);
        }
        return true;
    }
    static bool apply_weapon(CWeapon& w,const InventoryState& state,bool preflight) {
        auto* gl=smart_cast<CWeaponMagazinedWGrenade*>(&w);
        auto* mag=smart_cast<CWeaponMagazined*>(&w);
        if((gl!=nullptr)!=state.launcher || (!mag && state.fire_mode) ||
            (mag && (mag->m_aFireModes.empty()?state.fire_mode!=0:state.fire_mode>=mag->m_aFireModes.size())) ||
            (w.m_scopes.empty()?state.scope!=0:state.scope>=w.m_scopes.size()))return false;
        const bool switch_mode=gl && gl->GetGrenadeLauncherMode()!=state.grenade_mode;
        const auto fits=[](const MagazineState& m,const xr_vector<shared_str>& types,int capacity) {
            if(types.empty())return m.empty();
            if(m.type>=types.size() || (!m.rounds.empty() && (capacity<0 || m.rounds.size()>size_t(capacity)+1)))return false;
            return std::all_of(m.rounds.begin(),m.rounds.end(),[&](u8 i){return i<types.size();});
        };
        if(!fits(state.main,switch_mode?gl->m_ammoTypes2:w.m_ammoTypes,switch_mode?gl->GetAmmoMagSize2():w.GetAmmoMagSize()) ||
            (gl && !fits(state.secondary,switch_mode?w.m_ammoTypes:gl->m_ammoTypes2,switch_mode?w.GetAmmoMagSize():gl->GetAmmoMagSize2())))return false;
        if(w.GetAddonsState()!=state.addons)return false; // installed before native net_Spawn
        if(state.grenade_mode && !w.IsGrenadeLauncherAttached())return false;
        if(preflight)return true;
        if(w.m_cur_scope!=state.scope) {
            w.m_cur_scope=state.scope;
            if(mag && !w.m_scopes.empty() && w.m_modular_attachments && w.IsScopeAttached()) {
                mag->LoadScopeKoeffs();
                if(w.m_scopeItem)w.m_scopeItem->Load(w.m_scopes[state.scope].c_str());
            }
            w.InitAddons();w.UpdateAddonsVisibility();
        }
        if(switch_mode)gl->SetGrenadeLauncherMode(state.grenade_mode);
        if(mag && !mag->m_aFireModes.empty())mag->SetFireMode(state.fire_mode);
        const auto restore=[&](const MagazineState& src,const xr_vector<shared_str>& types,xr_vector<CCartridge>& dst) {
            for(size_t i=0;i<src.rounds.size();++i) {
                const auto type=src.rounds[i];
                if(dst[i].m_LocalAmmoType!=type || dst[i].m_ammoSect!=types[type])
                    dst[i].Load(types[type].c_str(),type,w.m_APk);
            }
        };
        w.m_ammoType=state.main.type;w.SetAmmoElapsed(int(state.main.rounds.size()));
        restore(state.main,w.m_ammoTypes,w.m_magazine);
        if(gl) {
            gl->m_ammoType2=state.secondary.type;gl->SetAmmoElapsed2(int(state.secondary.rounds.size()));
            restore(state.secondary,gl->m_ammoTypes2,gl->m_magazine2);
        }
        return true;
    }
};

bool coop_read_magazines(CGameObject& object,coop_world::EquipmentReceipt& receipt)
{
    auto* weapon=smart_cast<CWeapon*>(&object);
    return weapon?CoopInventoryAccess::read_definitions(*weapon,receipt):receipt.contents.form!=InventoryForm::Weapon;
}

bool coop_verify_magazines(CGameObject& object,const coop_world::EquipmentReceipt& receipt)
{
    if(!receipt.has_magazines)return true;
    coop_world::EquipmentReceipt native;
    native.contents=receipt.contents;
    if(!coop_read_magazines(object,native))return false;
    return native.bullets.capacity==receipt.bullets.capacity && native.bullets.types==receipt.bullets.types &&
        native.grenades.capacity==receipt.grenades.capacity && native.grenades.types==receipt.grenades.types;
}

bool coop_read_inventory(CGameObject& object,uint32_t life,InventoryState& out)
{
    auto* item=object.cast_inventory_item();
    if(!item || object.getDestroy())return false;
    InventoryState s;s.life=life;s.condition=item->GetCondition();
    if(auto* weapon=smart_cast<CWeapon*>(&object)) {
        if(!CoopInventoryAccess::read_weapon(*weapon,s))return false;
    } else if(auto* ammo=smart_cast<CWeaponAmmo*>(&object)) {
        s.form=InventoryForm::AmmoBox;s.quantity=ammo->m_boxCurr;s.capacity=ammo->m_boxSize;
    } else if(auto* food=item->cast_eatable_item()) {
        s.form=InventoryForm::Consumable;s.quantity=food->GetRemainingUses();s.capacity=food->GetMaxUses();
        // Some script tools inherit CEatableItem with no charge counter.
        if(!s.capacity && !s.quantity)s.form=InventoryForm::Item;
    }
    if(!s.valid())return false;
    out=std::move(s);return true;
}

bool coop_restore_inventory(CGameObject& object,CSE_Abstract* expected_object,const InventoryState& expected,bool preflight)
{
    InventoryState actual;
    if(!expected.valid() || !coop_read_inventory(object,expected.life,actual) || actual.form!=expected.form ||
        actual.capacity!=expected.capacity)return false;
    auto* se=Level().Server->ID_to_entity(object.ID());
    auto* persistent=smart_cast<CSE_ALifeInventoryItem*>(se);
    if(!persistent || se!=expected_object || object.cNameSect()!=se->s_name)return false;
    auto* item=object.cast_inventory_item();
    if(expected.form==InventoryForm::Weapon && !CoopInventoryAccess::apply_weapon(*smart_cast<CWeapon*>(&object),expected,preflight))return false;
    if(preflight)return true;
    if(expected.form==InventoryForm::Consumable)CoopInventoryAccess::restore_uses(*item->cast_eatable_item(),u8(expected.quantity));
    if(expected.form==InventoryForm::AmmoBox) {
        auto* server_ammo=smart_cast<CSE_ALifeItemAmmo*>(se);
        if(!server_ammo)return false;
        smart_cast<CWeaponAmmo*>(&object)->m_boxCurr=server_ammo->a_elapsed=expected.quantity;
    }
    item->SetCondition(expected.condition);persistent->m_fCondition=expected.condition;
    std::vector<u8> wanted,observed;
    return coop_read_inventory(object,expected.life,actual) && coop_world::write_inventory_state(actual,observed) &&
        coop_world::write_inventory_state(expected,wanted) && wanted==observed;
}

bool coop_apply_inventory(CGameObject& object,const InventoryState& expected,bool preflight)
{
    auto* se=Level().Server->ID_to_entity(object.ID());
    return coop_world_is_bound_mirror_entity(se) && coop_restore_inventory(object,se,expected,preflight);
}
