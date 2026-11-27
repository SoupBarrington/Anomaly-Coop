#pragma once
#include "coop_pickup.h"
class CSE_Abstract;
class CObject;
namespace coop_pickup
{
uint32_t target(const coop_world::Scope&,uint16_t actor,uint16_t item,uint16_t from,uint32_t& owner);
bool retired(const Request&);
int load_delivery(const char* identity,Result& result);
bool clear_delivery(const char* identity,const Result&);
bool visible(float x,float y,float z,bool crouched,uint16_t observer,CObject* target);
bool claim(const char* identity,float x,float y,float z,bool crouched,uint16_t observer,Result&);
struct Grant { uint16_t local = UINT16_MAX; CSE_Abstract* server = nullptr; int cash=0; };
int wallet_amount(const Result&);
bool spawn_grant(const Result&,Grant&);
int finish_grant(const Result&,const Grant&);
struct DropSite { float x=0,y=0,z=0; uint32_t node=0; uint16_t graph=0,parent=65535; };
uint32_t personal_life(uint16_t local);
bool actor_owns(uint16_t actor,uint16_t local);
bool read_personal(uint16_t actor,uint16_t local,uint32_t life,Result& receipt);
bool withdraw(uint16_t local,uint32_t life,const Result& receipt);
bool is_squad_section(const std::string&);
bool is_storage_box(const coop_world::Scope&,uint32_t life);
uint32_t destination(const coop_world::Scope&,uint16_t id);
bool drop_site(float x,float y,float z,bool crouched,uint16_t observer,uint32_t owner,DropSite&);
bool reserve_return(const char* identity,const Result&);
bool finish_return_state(uint16_t local);
bool restore_returned_equipment(uint16_t local,const char* receipt);
bool publish_return(const char* identity,const Result&,const DropSite&);
}
// Returns true when the co-op mirror owns this pickup attempt.
bool coop_request_pickup(uint16_t actor,uint16_t item,uint16_t from=UINT16_MAX);
bool coop_request_drop(uint16_t actor,uint16_t local,uint16_t to=UINT16_MAX);
bool coop_return_pending(uint16_t local);
bool coop_mirror_common_inventory(uint16_t local);
