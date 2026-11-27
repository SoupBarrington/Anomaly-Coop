#pragma once
#include "coop_native_spawn.h"
namespace coop_world {
// Exact CSE_ALifeItem v128 base layout. Script-derived STATE extensions are
// deliberately rejected, not consumed as arbitrary bytes. No engine import.
inline bool validate_native_item_state(const std::vector<uint8_t>& bytes,size_t begin,size_t end)
{
    if(begin>end || end>bytes.size())return false;
    size_t n=begin;
    const auto skip=[&](size_t size){if(size>end-n)return false;n+=size;return true;};
    const auto string=[&](){while(n<end && bytes[n])++n;if(n==end)return false;++n;return true;};
    const auto real=[&](bool condition){if(end-n<4)return false;float f=selected_get_float(bytes.data()+n);n+=4;return std::isfinite(f)&&(!condition||(f>=0&&f<=1));};
    // ALifeObject: graph,distance,direct,node,flags,ini,story,spawn_story.
    if(!skip(2)||!real(false)||!skip(12)||!string()||!skip(8))return false;
    // DynamicObjectVisual, InventoryItem condition, vector<shared_str> upgrades.
    if(!string()||!skip(1)||!real(true)||end-n<4)return false;
    const auto count=coop_world_wire::read32(bytes.data()+n);n+=4;
    if(count>end-n)return false;
    for(uint32_t i=0;i<count;++i)if(!string())return false;
    return n==end;
}
inline bool validate_native_item_update(const std::vector<uint8_t>& bytes,size_t begin)
{
    if(begin>=bytes.size())return false;
    size_t n=begin;const uint8_t packed=bytes[n++];
    if(!packed)return n==bytes.size();
    if(!(packed&31))return false;
    const unsigned mask=packed>>5;
    const size_t floats=13+((mask&2)?0:3)+((mask&4)?0:3);
    if(bytes.size()-n!=floats*4+1)return false;
    for(size_t i=0;i<floats;++i,n+=4)if(!std::isfinite(selected_get_float(bytes.data()+n)))return false;
    return bytes[n]==1; // writer's canonical trailing freeze byte
}
}
