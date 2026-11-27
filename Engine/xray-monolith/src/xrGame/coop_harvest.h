#pragma once
#include "coop_world_scope_wire.h"
#include <algorithm>
#include <string>
#include <vector>

namespace coop_harvest
{
enum class Op : uint8_t { Query, Take, Offer, Refused, Grant, Recover, Receipt };
struct Frame {
    Op op=Op::Query;
    coop_world::Scope scope;
    uint64_t snapshot=0;
    uint32_t number=0,life=0;
    unsigned knife=0,condition=0;
    bool kit=false;
    std::string data;
};
inline bool section(const std::string& s)
{
    if(s.empty() || s.size()>63)return false;
    for(char c:s)if(!(c>='a' && c<='z') && !(c>='0' && c<='9') && c!='_')return false;
    return true;
}
inline bool decimal(const std::string& s,unsigned maximum,unsigned& value)
{
    if(s.empty() || s.size()>5 || (s.size()>1 && s.front()=='0'))return false;
    value=0;
    for(char c:s) {
        if(c<'0' || c>'9')return false;
        value=value*10+(c-'0');
    }
    return value<=maximum;
}
// Offers enumerate a sorted stock table. A grant describes the exact
// condition of one part, or two of the same part with a hunting kit.
inline bool items(const std::string& data,bool offer)
{
    if(data.empty())return offer;
    size_t start=0;
    unsigned count=0,total=0;
    std::string previous;
    while(start<data.size()) {
        const size_t eq=data.find('=',start),comma=data.find(',',start);
        const size_t end=comma==std::string::npos ? data.size() : comma;
        if(eq==std::string::npos || eq>=end)return false;
        const std::string name=data.substr(start,eq-start);
        unsigned n=0;
        if(!section(name) || !decimal(data.substr(eq+1,end-eq-1),offer?128:100,n) || !n)return false;
        if(!previous.empty() && (offer ? name<=previous : name!=previous))return false;
        previous=name;
        if(++count>(offer?32u:2u) || (offer && (total+=n)>128))return false;
        if(end==data.size())return true;
        start=end+1;
    }
    return false;
}
inline bool valid(const Frame& f)
{
    if(!f.scope.valid() || !f.snapshot || f.data.size()>2048 || f.knife>8 || f.condition>10000)return false;
    if(f.op==Op::Recover || (f.op==Op::Receipt && !f.number)) {
        if(f.number || f.life)return false;
    } else if(!f.number || !f.life)return false;
    switch(f.op) {
    case Op::Query: case Op::Take:
        return f.knife && (f.op==Op::Query ? f.data.empty() : section(f.data));
    case Op::Offer: case Op::Refused:
        return !f.knife && !f.condition && !f.kit && (f.op==Op::Offer ? items(f.data,true) : f.data.empty());
    case Op::Recover:
        if(f.data.empty())return !f.knife && !f.condition && !f.kit;
        // Nonempty recovery carries the durable contents of the pending grant.
        break;
    case Op::Grant: case Op::Receipt: break;
    default: return false;
    }
    return f.knife && !f.kit && items(f.data,false);
}
constexpr unsigned header_size=37;
inline bool encode(const Frame& f,std::vector<uint8_t>& dst)
{
    std::array<uint8_t,16> scope;
    if(!valid(f) || !coop_world_wire::encode(f.scope,scope))return false;
    std::vector<uint8_t> b(header_size);
    std::copy(scope.begin(),scope.end(),b.begin()+1);b[0]=uint8_t(f.op);
    coop_world_wire::put(b.data()+17,f.snapshot,8);coop_world_wire::put(b.data()+25,f.number,4);
    coop_world_wire::put(b.data()+29,f.life,4);b[33]=uint8_t(f.knife);
    coop_world_wire::put(b.data()+34,f.condition,2);b[36]=uint8_t(f.kit);
    b.insert(b.end(),f.data.begin(),f.data.end());dst=std::move(b);return true;
}
inline bool decode(const uint8_t* b,size_t n,Frame& out)
{
    Frame f;
    if(!b || n<header_size || n>header_size+2048 || !coop_world_wire::decode(b+1,16,f.scope) || b[36]>1)return false;
    f.op=Op(b[0]);f.snapshot=coop_world_wire::get(b+17,8);f.number=uint32_t(coop_world_wire::get(b+25,4));
    f.life=uint32_t(coop_world_wire::get(b+29,4));f.knife=b[33];f.condition=unsigned(coop_world_wire::get(b+34,2));
    f.kit=b[36]!=0;f.data.assign(reinterpret_cast<const char*>(b+header_size),n-header_size);
    if(!valid(f))return false;
    out=std::move(f);return true;
}
inline std::string pack(const Frame& value)
{
    return std::to_string(value.knife)+":"+std::to_string(value.condition)+":"+value.data;
}
inline bool unpack(const std::string& s,Frame& value)
{
    const auto a=s.find(':'), b=s.find(':',a==std::string::npos?a:a+1);
    if(a==std::string::npos || b==std::string::npos || !decimal(s.substr(0,a),8,value.knife) ||
        !decimal(s.substr(a+1,b-a-1),10000,value.condition))return false;
    value.data=s.substr(b+1);return valid(value);
}
uint32_t target(const coop_world::Scope&,uint16_t local);
bool decide(const Frame&,const char* identity,const char* gear,float x,float y,float z,bool crouched,uint16_t observer,Frame& result);
bool mailbox(const char* identity,std::string& value);
bool acknowledge(const char* identity,const Frame&);
bool show(uint16_t local,const std::string& stock,bool refused);
bool begin_grant(const Frame&);
int finish_grant();
}
