#pragma once
#include "coop_equipment_receipt.h"

class CGameObject;
class CSE_Abstract;
bool coop_restore_inventory(CGameObject& object,CSE_Abstract* expected_object,const coop_world::InventoryState& expected,bool preflight);
bool coop_verify_magazines(CGameObject& object,const coop_world::EquipmentReceipt& receipt);
bool coop_read_magazines(CGameObject& object,coop_world::EquipmentReceipt& receipt);
bool coop_read_inventory(CGameObject& object,uint32_t life,coop_world::InventoryState& out);
bool coop_apply_inventory(CGameObject& object,const coop_world::InventoryState& expected,bool preflight);
