#pragma once
#include <mutex>

namespace coop_world
{
// Partial mirror policy: only offline scheduled simulation. Switch, online AI,
// script mutations and imports require separate policies; this is not MirrorReady.
class OfflineScheduleGate
{
    mutable std::mutex mutex_;
    const void* mirror_ = nullptr;
    bool pending_ = false;
public:
    bool prepare()
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (pending_ || mirror_) return false;
        pending_ = true; return true;
    }
    bool attach(const void* registry)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!registry || !pending_ || mirror_) return false;
        mirror_ = registry; pending_ = false; return true;
    }
    void cancel_pending()
    {
        std::lock_guard<std::mutex> lock(mutex_); pending_ = false;
    }
    bool allowed(const void* registry) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return !registry || registry != mirror_;
    }
    bool active() const
    {
        std::lock_guard<std::mutex> lock(mutex_); return mirror_!=nullptr;
    }
    // Called only after the world's callbacks and objects have been destroyed.
    // Peer loss cancels pending bootstrap, never releases an attached world.
    bool unload(const void* registry)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!registry || registry != mirror_) return false;
        mirror_ = nullptr; return true;
    }
};
}
