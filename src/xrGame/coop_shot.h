#pragma once
#include "coop_world_scope_wire.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <map>

namespace coop_shot
{
// The two indices refer to the accepted kit and its native ammo_class list.
// One input represents one cartridge, including a multi-projectile cartridge.
inline std::string kit_item(const char* gear,unsigned slot)
{
    if (!gear || slot>=128) return {};
    while (slot--) {
        const auto comma=std::strchr(gear,',');
        if (!comma) return {};
        gear=comma+1;
    }
    const auto end=std::strchr(gear,',');
    return std::string(gear,end?size_t(end-gear):std::strlen(gear));
}
// Keep cadence on the host timeline. A small arrival jitter allowance cannot
// accumulate: an accepted early input advances the previous deadline in full.
inline bool cadence(uint32_t now,uint32_t previous,unsigned interval,uint32_t& stamp)
{
    const int32_t elapsed=static_cast<int32_t>(now-previous);
    const int32_t tolerance=static_cast<int32_t>(std::min(30u,interval/3));
    if (elapsed<static_cast<int32_t>(interval)-tolerance) return false;
    stamp=elapsed>static_cast<int32_t>(interval)+tolerance ? now : previous+interval;
    return true;
}
struct Input {
    coop_world::Scope scope;
    uint64_t snapshot = 0;
    uint32_t number = 0;
    std::array<float,3> origin{}, direction{};
    uint8_t weapon_slot=0,ammo_type=0;
    std::array<uint8_t,36> weapon_receipt{};
    bool valid() const {
        const bool earned=std::any_of(weapon_receipt.begin(),weapon_receipt.end(),[](uint8_t v){return v!=0;});
        if (!scope.valid() || !snapshot || !number || (earned?weapon_slot!=255:weapon_slot>=128) || ammo_type>=64) return false;
        for (const float p : origin) if (!std::isfinite(p) || std::fabs(p)>100000) return false;
        float squared = 0;
        for (const float d : direction) squared += d*d;
        return std::isfinite(squared) && std::fabs(squared-1.f)<.002f;
    }
};
using Bytes = std::array<uint8_t,90>;
enum class Decision : uint8_t { Refused, Fired };
using Reply = std::array<uint8_t,29>;
inline Bytes encode(const Input& shot) {
    Bytes bytes{};
    std::array<uint8_t,16> scope{};
    coop_world_wire::encode(shot.scope,scope);
    std::copy(scope.begin(),scope.end(),bytes.begin());
    coop_world_wire::put(bytes.data()+16,shot.snapshot,8);
    coop_world_wire::put(bytes.data()+24,shot.number,4);
    size_t offset=28;
    for (const auto* vec : {&shot.origin,&shot.direction}) for (float value : *vec) {
        uint32_t bits;
        std::memcpy(&bits,&value,4);
        coop_world_wire::put(bytes.data()+offset,bits,4);
        offset+=4;
    }
    bytes[52]=shot.weapon_slot;bytes[53]=shot.ammo_type;
    std::copy(shot.weapon_receipt.begin(),shot.weapon_receipt.end(),bytes.begin()+54);
    return bytes;
}
inline bool decode(const uint8_t* bytes,size_t len,Input& result) {
    Input shot;
    if (!bytes || len!=Bytes{}.size() || !coop_world_wire::decode(bytes,16,shot.scope)) return false;
    shot.snapshot=coop_world_wire::get(bytes+16,8);
    shot.number=uint32_t(coop_world_wire::get(bytes+24,4));
    size_t offset=28;
    for (auto* vec : {&shot.origin,&shot.direction}) for (float& value : *vec) {
        uint32_t bits=uint32_t(coop_world_wire::get(bytes+offset,4));
        std::memcpy(&value,&bits,4);
        offset+=4;
    }
    shot.weapon_slot=bytes[52];shot.ammo_type=bytes[53];
    std::copy_n(bytes+54,shot.weapon_receipt.size(),shot.weapon_receipt.begin());
    if (!shot.valid()) return false;
    result=shot;
    return true;
}
}
