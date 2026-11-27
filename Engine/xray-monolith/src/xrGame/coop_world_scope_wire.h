#pragma once
#include "coop_world_registry.h"
#include <array>

// Proposed B1 envelope. Not added to protocol 7 packets.
namespace coop_world_wire
{
constexpr std::size_t scope_bytes = 16;
constexpr std::size_t checkpoint_bytes = 24;
struct Checkpoint { coop_world::Scope scope; uint64_t sequence = 0; };

inline void put(uint8_t* out, uint64_t value, unsigned bytes)
{
    for (unsigned i=0; i<bytes; ++i) out[i] = static_cast<uint8_t>(value >> (8*i));
}
inline uint64_t get(const uint8_t* in, unsigned bytes)
{
    uint64_t value = 0;
    for (unsigned i=0; i<bytes; ++i) value |= uint64_t(in[i]) << (8*i);
    return value;
}
inline bool encode(const coop_world::Scope& scope, std::array<uint8_t,scope_bytes>& out)
{
    if (!scope.valid()) return false;
    put(out.data(),scope.session,8);
    put(out.data()+8,scope.map,4);
    put(out.data()+12,scope.authority_epoch,4);
    return true;
}
inline bool decode(const uint8_t* in, std::size_t size, coop_world::Scope& out)
{
    if (!in || size != scope_bytes) return false;
    coop_world::Scope parsed{get(in,8),static_cast<uint32_t>(get(in+8,4)),static_cast<uint32_t>(get(in+12,4))};
    if (!parsed.valid()) return false;
    out = parsed; return true;
}
inline bool encode(const Checkpoint& checkpoint, std::array<uint8_t,checkpoint_bytes>& out)
{
    std::array<uint8_t,scope_bytes> scope;
    if (!encode(checkpoint.scope,scope)) return false;
    for (std::size_t i=0; i<scope.size(); ++i) out[i]=scope[i];
    put(out.data()+scope_bytes,checkpoint.sequence,8);
    return true;
}
inline bool decode(const uint8_t* in, std::size_t size, Checkpoint& out)
{
    if (!in || size != checkpoint_bytes) return false;
    Checkpoint parsed;
    if (!decode(in,scope_bytes,parsed.scope)) return false;
    parsed.sequence=get(in+scope_bytes,8);
    out=parsed; return true;
}
}
