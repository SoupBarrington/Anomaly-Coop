#pragma once
#include "coop_world_scope_wire.h"
#include "coop_identity.h"
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace coop_world
{
struct StalkerVitals {
    uint32_t life=0,level_death=0;
    uint64_t game_death=0;
    float health=0;
    std::array<float,3> position{};
    std::string killer;
    uint32_t skeleton=0;
    // World-space centers and unit quaternions in native physics-element order.
    std::vector<std::array<float,7>> bones;
    bool dead()const{return level_death!=0;}
    bool valid()const {
        if(!life || !std::isfinite(health) || dead()!=(health<=0) ||
            (!dead() && (game_death || !killer.empty())) ||
            (!killer.empty() && !coop_valid_identity(killer.c_str(),unsigned(killer.size()))))return false;
        for(float v:position)if(!std::isfinite(v) || std::fabs(v)>100000 || (!dead() && v!=0))return false;
        if(dead()!=(skeleton!=0) || dead()!=!bones.empty() || bones.size()>64)return false;
        for(const auto& bone:bones) {
            float length=0;
            for(size_t i=0;i<bone.size();++i) {
                if(!std::isfinite(bone[i]))return false;
                if(i<3) {
                    if(std::fabs(bone[i]-position[i])>32.f)return false;
                } else length+=bone[i]*bone[i];
            }
            if(std::fabs(length-1.f)>.002f)return false;
        }
        return true;
    }
};
inline bool same_corpse_pose(const StalkerVitals& a,const StalkerVitals& b)
{
    if(a.skeleton!=b.skeleton || a.bones.size()!=b.bones.size())return false;
    for(size_t i=0;i<a.bones.size();++i) {
        const auto& x=a.bones[i];const auto& y=b.bones[i];
        for(unsigned c=0;c<3;++c)if(std::fabs(x[c]-y[c])>.015f)return false;
        float dot=0;for(unsigned c=3;c<7;++c)dot+=x[c]*y[c];
        if(std::fabs(dot)<.9999f)return false;
    }
    return true;
}
inline bool encode_stalker_vitals(const StalkerVitals& v,std::vector<uint8_t>& output)
{
    if(!v.valid())return false;
    std::vector<uint8_t> bytes(6);
    bytes[0]=2;bytes[1]=v.dead()?1:0;
    const auto put_float=[&](size_t offset,float value){uint32_t bits;std::memcpy(&bits,&value,4);coop_world_wire::put(bytes.data()+offset,bits,4);};
    put_float(2,v.health);
    if(v.dead()) {
        bytes.resize(36+28*v.bones.size());coop_world_wire::put(bytes.data()+6,v.level_death,4);
        coop_world_wire::put(bytes.data()+10,v.game_death,8);
        for(unsigned i=0;i<3;++i)put_float(18+4*i,v.position[i]);
        coop_world_wire::put(bytes.data()+30,v.skeleton,4);
        bytes[34]=uint8_t(v.bones.size());bytes[35]=uint8_t(v.killer.size());
        size_t offset=36;
        for(const auto& bone:v.bones)for(float value:bone) {put_float(offset,value);offset+=4;}
        bytes.insert(bytes.end(),v.killer.begin(),v.killer.end());
    }
    output=std::move(bytes);return true;
}
inline bool decode_stalker_vitals(uint32_t life,const std::vector<uint8_t>& bytes,StalkerVitals& output)
{
    if(bytes.size()<6 || bytes[0]!=2 || bytes[1]>1)return false;
    if(bytes[1]) {
        if(bytes.size()<36 || !bytes[34] || bytes[34]>64 || (bytes[35]!=0 && bytes[35]!=32) ||
            bytes.size()!=36+28*size_t(bytes[34])+bytes[35])return false;
    } else if(bytes.size()!=6)return false;
    const auto number=[&](size_t offset){uint32_t bits=uint32_t(coop_world_wire::get(bytes.data()+offset,4));float v;std::memcpy(&v,&bits,4);return v;};
    StalkerVitals v;v.life=life;v.health=number(2);
    if(bytes[1]) {
        v.level_death=uint32_t(coop_world_wire::get(bytes.data()+6,4));v.game_death=coop_world_wire::get(bytes.data()+10,8);
        for(unsigned i=0;i<3;++i)v.position[i]=number(18+4*i);
        v.skeleton=uint32_t(coop_world_wire::get(bytes.data()+30,4));size_t offset=36;
        v.bones.resize(bytes[34]);
        for(auto& bone:v.bones)for(auto& value:bone){value=number(offset);offset+=4;}
        v.killer.assign(bytes.begin()+offset,bytes.end());
        if(!v.dead())return false;
    }
    if(!v.valid())return false;
    output=std::move(v);return true;
}
}
