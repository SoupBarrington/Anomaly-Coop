#pragma once
#include <cstdint>
#include <map>
#include <limits>

namespace coop_world
{
// Owned by one CALifeObjectRegistry. Uses the same serialization/thread contract
// as that registry. No pointers, save data, network side effects or engine id allocation.
class LifeIDs
{
    std::map<uint16_t,uint32_t> live_;
    uint32_t next_;
    bool healthy_ = true;
public:
    explicit LifeIDs(uint32_t first = 1) : next_(first) {}
    bool add(uint16_t local)
    {
        if (!healthy_ || local == 65535 || live_.count(local)) return false;
        if (!next_) { healthy_ = false; return false; }
        live_.emplace(local,next_);
        next_ = next_ == (std::numeric_limits<uint32_t>::max)() ? 0 : next_ + 1;
        return true;
    }
    bool remove(uint16_t local) { return live_.erase(local) != 0; }
    bool lookup(uint16_t local, uint32_t& id) const
    {
        if (!healthy_) return false;
        const auto it = live_.find(local);
        if (it == live_.end()) return false;
        id = it->second; return true;
    }
    bool find_local(uint32_t life, uint16_t& local) const
    {
        if (!healthy_ || !life) return false;
        for (const auto& row : live_) if (row.second == life) { local = row.first; return true; }
        return false;
    }
    // Reloading into this registry cannot recycle an identity from an earlier life.
    void clear() { live_.clear(); }
    std::size_t size() const { return live_.size(); }
    bool healthy() const { return healthy_; }
};
}
