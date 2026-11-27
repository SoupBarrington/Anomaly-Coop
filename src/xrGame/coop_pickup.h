#pragma once
#include "coop_world_scope_wire.h"
#include "coop_selected_types.h"
#include "coop_equipment_receipt.h"
#include <cmath>
#include <cstring>
#include <sstream>
#include <climits>
#include <string>

namespace coop_pickup
{
struct Request {
    coop_world::Scope scope;
    uint64_t snapshot = 0;
    uint32_t number = 0, life = 0, owner = 0;
    bool valid() const { return scope.valid() && snapshot && number && life && owner!=life; }
    bool operator==(const Request& other) const {
        return scope == other.scope && snapshot == other.snapshot && number == other.number && life == other.life && owner==other.owner;
    }
};
enum class Outcome : uint8_t { Unavailable, TooFar, Dead, Granted };
struct Result {
    Request request;
    Outcome outcome = Outcome::Unavailable;
    uint8_t uses = 0, max_uses = 0;
    float condition = 0;
    uint8_t variant = 0;
    std::vector<uint8_t> equipment;
    bool valid() const {
        if (!request.valid() || outcome > Outcome::Granted) return false;
        if (outcome != Outcome::Granted) return !uses && !max_uses && condition == 0 && variant == 0 && equipment.empty();
        if(!equipment.empty()) {
            coop_world::EquipmentReceipt gear;
            return variant==255 && !uses && !max_uses && coop_world::decode_equipment(equipment,request.life,gear) &&
                gear.contents.condition==condition;
        }
        return coop_world::consumable_section(variant) && uses && uses <= max_uses && std::isfinite(condition) && condition >= 0 && condition <= 1;
    }
    bool operator==(const Result& other) const {
        return request == other.request && outcome == other.outcome && uses == other.uses &&
            max_uses == other.max_uses && condition == other.condition && variant==other.variant && equipment==other.equipment;
    }
};
using RequestBytes = std::array<uint8_t,36>;
using ResultBytes = std::array<uint8_t,44>;
inline RequestBytes bytes(const Request& request) {
    using namespace coop_world_wire;
    RequestBytes data{};
    std::array<uint8_t,scope_bytes> scope{};
    encode(request.scope,scope);
    std::memcpy(data.data(),scope.data(),scope.size());
    put(data.data()+16,request.snapshot,8);
    put(data.data()+24,request.number,4);
    put(data.data()+28,request.life,4);
    put(data.data()+32,request.owner,4);
    return data;
}
// A recovery carries the original receipt. Choose the same configured payout each time.
inline int wallet_roll(const Request& request,const char* setting)
{
    if(!request.valid() || !setting)return -1;
    std::istringstream input(setting);
    long long low=0,high=0;
    if(!(input>>low) || low<=0 || low>INT_MAX)return -1;
    high=low;
    input>>std::ws;
    if(!input.eof()) {
        char separator=0;
        if(!(input>>separator>>high) || separator!=',' || high<low || high>INT_MAX)return -1;
        input>>std::ws;
        if(!input.eof())return -1;
    }
    const auto key=bytes(request);
    return int(low+coop_world_wire::checksum(key.data(),key.size())%uint32_t(high-low+1));
}
inline bool read(const uint8_t* data,size_t size,Request& out) {
    using namespace coop_world_wire;
    Request request;
    if (!data || size != RequestBytes{}.size() || !decode(data,scope_bytes,request.scope)) return false;
    request.snapshot = get(data+16,8);
    request.number = uint32_t(get(data+24,4));
    request.life = uint32_t(get(data+28,4));
    request.owner = uint32_t(get(data+32,4));
    if (!request.valid()) return false;
    out = request;
    return true;
}
inline std::vector<uint8_t> bytes(const Result& result) {
    std::vector<uint8_t> data(ResultBytes{}.size());
    const auto request = bytes(result.request);
    std::memcpy(data.data(),request.data(),request.size());
    data[36] = uint8_t(result.outcome);
    data[37] = result.uses;
    data[38] = result.max_uses;
    uint32_t bits;
    std::memcpy(&bits,&result.condition,4);
    coop_world_wire::put(data.data()+39,bits,4);
    data[43]=result.variant;
    data.insert(data.end(),result.equipment.begin(),result.equipment.end());
    return data;
}
inline bool read(const uint8_t* data,size_t size,Result& out) {
    Result result;
    if (!data || size < ResultBytes{}.size() || size>ResultBytes{}.size()+coop_world::equipment_limit || !read(data,RequestBytes{}.size(),result.request)) return false;
    result.outcome = Outcome(data[36]);
    result.variant=data[43];
    result.equipment.assign(data+ResultBytes{}.size(),data+size);
    result.uses = data[37];
    result.max_uses = data[38];
    uint32_t bits = uint32_t(coop_world_wire::get(data+39,4));
    std::memcpy(&result.condition,&bits,4);
    if (!result.valid()) return false;
    out = result;
    return true;
}
// The host uses the same receipt in its persistent outbox and on the wire.
inline std::string pack(const Result& result) {
    static const char digits[] = "0123456789abcdef";
    std::string text;
    for (auto b : bytes(result)) {
        text.push_back(digits[b >> 4]);
        text.push_back(digits[b & 15]);
    }
    return text;
}
inline bool unpack(const char* text,Result& out) {
    if (!text) return false;
    const size_t length=std::strlen(text);
    // Protocol 25 worlds may contain an unacknowledged ground pickup.
    if ((length&1) || (length!=78 && length!=86 && length<2*ResultBytes{}.size()) ||
        length>2*(ResultBytes{}.size()+coop_world::equipment_limit))return false;
    std::vector<uint8_t> data((std::max)(ResultBytes{}.size(),length/2));
    for (size_t i=0; i<length; ++i) {
        const char c = text[i];
        const int n = c >= '0' && c <= '9' ? c-'0' : c >= 'a' && c <= 'f' ? 10+c-'a' : -1;
        if (n < 0) return false;
        const size_t index=i/2+(length==78 && i>=64 ? 4 : 0);
        data[index] = uint8_t((data[index] << 4) | n);
    }
    Result result;
    if (!read(data.data(),data.size(),result) || result.outcome!=Outcome::Granted) return false;
    out=result;
    return true;
}

// The current action and the receipt which originally funded it can belong
// to different snapshots after a recovered delivery.
enum class ReturnPhase : uint8_t { Intent, Reserved, Denied, Withdrawn, Cancel, Committed, Cancelled, Refunded };
struct Return {
    Request action;
    Result item;
    bool valid() const {
        return action.valid() && item.valid() && item.outcome==Outcome::Granted &&
            action.life==item.request.life;
    }
    bool operator==(const Return& other) const { return action==other.action && item==other.item; }
    bool funded_by(const Result& issued,bool pooled_ammo=false) const {
        if(!issued.equipment.empty() || !item.equipment.empty())
            return issued.outcome==Outcome::Granted && item.outcome==Outcome::Granted && item.request==issued.request &&
                item.valid() && issued.valid() && coop_world::equipment_funded(issued.equipment,item.equipment,item.request.life,pooled_ammo);
        return issued.outcome==Outcome::Granted && item.request==issued.request && item.variant==issued.variant && item.max_uses==issued.max_uses &&
            item.uses<=issued.uses && item.condition<=issued.condition;
    }
    Result reservation() const {
        auto result=item;
        result.request=action;
        // A delayed ACK for the first pickup cannot acknowledge this refund.
        result.request.number|=0x80000000u;
        return result;
    }
};
using ReturnBytes=std::array<uint8_t,1+RequestBytes{}.size()+ResultBytes{}.size()>;
inline std::vector<uint8_t> bytes(const Return& value,ReturnPhase phase) {
    std::vector<uint8_t> data(ReturnBytes{}.size()+value.item.equipment.size());
    data.front()=uint8_t(phase);
    const auto header=bytes(value.action);
    const auto item=bytes(value.item);
    std::memcpy(data.data()+1,header.data(),header.size());
    std::memcpy(data.data()+1+header.size(),item.data(),item.size());
    return data;
}
inline bool read(const uint8_t* data,size_t size,Return& out,ReturnPhase& phase) {
    Return value;
    if (!data || size<ReturnBytes{}.size() || size>ReturnBytes{}.size()+coop_world::equipment_limit || data[0]>uint8_t(ReturnPhase::Refunded) ||
        !read(data+1,RequestBytes{}.size(),value.action) ||
        !read(data+1+RequestBytes{}.size(),size-1-RequestBytes{}.size(),value.item) || !value.valid()) return false;
    out=value;
    phase=ReturnPhase(data[0]);
    return true;
}
}
