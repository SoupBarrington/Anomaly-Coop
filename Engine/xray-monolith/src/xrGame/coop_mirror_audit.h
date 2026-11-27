#pragma once
#include <array>
#include <cstdint>
#include <mutex>

namespace coop_world
{
// Observations only; never authorizes or suppresses simulation.
enum class MirrorWork { Switch, Scheduled, Think, Visibility, Memory, SpawnRoot, SpawnAttached, Release, ScheduledBlocked,
    StalkerScheduleBlocked, StalkerFrameBlocked, StalkerHandlerBlocked, StalkerVisionBlocked,
    StalkerScheduleRan, StalkerFrameRan, StalkerHandlerRan,
    MonsterScheduleBlocked, MonsterFrameBlocked, MonsterVisionBlocked, MonsterSoundBlocked,
    MonsterScheduleRan, MonsterFrameRan, MonsterSoundRan, ProtectedDeleteBlocked, ProtectedOwnershipBlocked, AttachedSpawnBlocked, ProtectedHitBlocked, ProtectedAmmoTransferBlocked, PopulationBlocked, ProtectedStateBlocked, ServerSpawnBlocked, ServerBoltAllowed, SpawnIdBlocked, RootSpawnBlocked, PersonalRootAllowed, ServerRootBlocked, Count };
class MirrorAudit
{
public:
    using Counts = std::array<uint64_t, static_cast<unsigned>(MirrorWork::Count)>;
private:
    mutable std::mutex mutex_;
    const void* registry_ = nullptr;
    bool pending_ = false;
    Counts counts_{};
public:
    bool prepare()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (registry_ || pending_) return false;
        pending_ = true; counts_.fill(0); return true;
    }
    bool attach(const void* registry)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!registry || !pending_ || registry_) return false;
        registry_ = registry; pending_ = false; return true;
    }
    // Transport cleanup precedes deferred destruction. Track the loaded world
    // until its registry dies, including updates from the parallel queue.
    void cancel_pending()
    {
        std::lock_guard<std::mutex> lock(mutex_); pending_ = false;
    }
    bool detach(const void* registry)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!registry || registry != registry_) return false;
        registry_ = nullptr; return true;
    }
    void record(const void* registry, MirrorWork work)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto i = static_cast<unsigned>(work);
        if (registry && registry == registry_ && i < counts_.size()) ++counts_[i];
    }
    bool snapshot(const void* registry, Counts& out) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!registry || registry != registry_) return false;
        out = counts_; return true;
    }
    void record_current(MirrorWork work)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto i=static_cast<unsigned>(work);
        if (registry_ && i<counts_.size()) ++counts_[i];
    }
};
}
