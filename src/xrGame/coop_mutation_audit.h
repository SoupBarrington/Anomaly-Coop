#pragma once
#include <array>
#include <cstdint>
#include <mutex>

namespace coop_world {
enum class Mutation { AlifeSpawn, AlifeRelease, ServerSpawn, ServerDestroy, Take, Reject, Hit, Count };
// Diagnostic buckets, NOT permissions. Unknown includes runtime objects and stale bindings.
class MutationAudit {
public:
    static constexpr unsigned kinds=static_cast<unsigned>(Mutation::Count), phases=3, domains=4, samples=4;
    using Counts=std::array<uint64_t,kinds*phases*domains>;
private:
    std::mutex mutex_;
    Counts counts_{};
public:
    void reset() { std::lock_guard<std::mutex> lock(mutex_); counts_.fill(0); }
    bool record(Mutation kind,unsigned phase,unsigned domain) {
        const auto k=static_cast<unsigned>(kind);
        if(k>=kinds || phase>=phases || domain>=domains) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        return ++counts_[(k*phases+phase)*domains+domain]<=samples;
    }
    Counts snapshot() { std::lock_guard<std::mutex> lock(mutex_); return counts_; }
};
}
