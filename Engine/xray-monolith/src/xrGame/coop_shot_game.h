#pragma once
#include "coop_shot.h"
#include "coop_equipment_receipt.h"
#include <string>
#include <vector>
class CEntity;
class CEntityAlive;
struct SHit;

namespace coop_shot
{
struct Loadout {
    std::string weapon,ammo;
    unsigned rounds=0,interval_ms=0,projectiles=0;
};
void submit(uint16_t local,const char* weapon,uint8_t ammo_type,const std::array<float,3>& origin,const std::array<float,3>& direction);
bool cartridge_counts(const coop_world::EquipmentReceipt&,std::map<std::string,unsigned>&);
bool load_earned_weapon(const char* gear,const std::string& section,uint8_t ammo_type,const std::string& issued_ammo,Loadout& result);
bool load_weapon(const char* gear,uint8_t slot,uint8_t ammo_type,Loadout& result);
bool launch(const Input&,const Loadout&,uint16_t shooter,float x,float y,float z,std::vector<uint32_t>& bullets);
// Returns the stable shooter's identity for a single native impact on this life.
const char* impact(uint32_t bullet,uint16_t target,int bone,float power);
bool remote(uint32_t bullet);
void removed(uint32_t bullet);
uint32_t dog_target(uint16_t id);
void note_source(CEntityAlive*,const SHit&);
bool finish_death(CEntity*);
}
