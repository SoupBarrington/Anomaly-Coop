#pragma once
#include "coop_replica_protocol.h"

// Display-only interpolation toward received samples. No extrapolation, no
// writes to the authoritative pose or the local actor. Clock wrap is unsigned.
class CCoopPoseInterpolator
{
    coop_wire::Pose from, target;
    uint32_t started = 0;
    bool initialized = false;
    static float angle_delta(float from, float to)
    {
        const float pi = 3.14159265358979323846f;
        float delta = std::fmod(to - from, 2 * pi);
        if (delta > pi) delta -= 2 * pi;
        if (delta < -pi) delta += 2 * pi;
        return delta;
    }
public:
    coop_wire::Pose sample(uint32_t now) const
    {
        coop_wire::Pose result = target;
        float t = float(uint32_t(now - started)) / 100.f;
        if (t > 1) t = 1;
        result.x = from.x + (target.x - from.x) * t;
        result.y = from.y + (target.y - from.y) * t;
        result.z = from.z + (target.z - from.z) * t;
        result.yaw = from.yaw + angle_delta(from.yaw, target.yaw) * t;
        result.pitch = from.pitch + angle_delta(from.pitch, target.pitch) * t;
        return result;
    }
    void receive(const coop_wire::Pose& pose, uint32_t now)
    {
        from = initialized ? sample(now) : pose;
        float dx = from.x - pose.x, dy = from.y - pose.y, dz = from.z - pose.z;
        // A teleport is not a long slide through geometry.
        if (dx * dx + dy * dy + dz * dz > 100.f) from = pose;
        target = pose;
        started = now;
        initialized = true;
    }
};
