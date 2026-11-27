#pragma once
#include <array>
#include <cstdint>
namespace coop_world
{
constexpr uint32_t pose_interval_ms=70;
struct PoseSample
{
    std::array<float,12> pose;
    uint32_t written_at=0;
    // Compare with the last JOURNALED value, never a throttled observation.
    bool due(const std::array<float,12>& current,uint32_t now,bool force) const
    {
        return pose!=current && (force || uint32_t(now-written_at)>=pose_interval_ms);
    }
};
}
