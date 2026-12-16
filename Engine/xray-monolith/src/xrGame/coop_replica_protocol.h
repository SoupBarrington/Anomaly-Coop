#pragma once

#include <cmath>
#include <cstring>
#include <cstdint>

// Protocol 3. Explicit little-endian fields, never native struct serialization.
namespace coop_wire
{
struct Pose
{
    float x = 0, y = 0, z = 0, yaw = 0, pitch = 0;
    uint8_t movement = 0; // bit 0 crouch, bit 1 moving
    char clips[3][96] = {}; // legs, torso, head; names, never local MotionID
};

struct Appearance
{
    char section[128] = {};
    char visual[192] = {};
    char outfit[128] = {};
    char item[128] = {};
    uint8_t addons = 0; // scope 0x01, grenade launcher 0x02, silencer 0x04
    char name[65] = {};
    Pose pose;
};

class Writer
{
    uint8_t* data;
    unsigned capacity;
public:
    unsigned size = 0;
    bool ok = true;
    Writer(uint8_t* p, unsigned n) : data(p), capacity(n) {}
    void byte(uint8_t b) { if (size < capacity) data[size++] = b; else ok = false; }
    void number(float f)
    {
        uint32_t n; memcpy(&n, &f, 4);
        for (unsigned i = 0; i < 4; ++i) byte(uint8_t(n >> (8 * i)));
    }
    template<unsigned N> void string(const char (&s)[N])
    {
        unsigned n = 0; while (n < N && s[n]) ++n;
        if (n == N || n > 255) { ok = false; return; }
        byte(uint8_t(n)); for (unsigned i = 0; i < n; ++i) byte(uint8_t(s[i]));
    }
    void pose(const Pose& p)
    {
        number(p.x); number(p.y); number(p.z); number(p.yaw); number(p.pitch);
        byte(p.movement); for (const auto& c : p.clips) string(c);
    }
    void appearance(const Appearance& a)
    {
        string(a.section); string(a.visual); string(a.outfit); string(a.item); byte(a.addons); string(a.name); pose(a.pose);
    }
};

class Reader
{
    const uint8_t* data;
    unsigned length, offset = 0;
public:
    bool ok = true;
    Reader(const uint8_t* p, unsigned n) : data(p), length(n) {}
    uint8_t byte() { if (offset < length) return data[offset++]; ok = false; return 0; }
    float number()
    {
        uint32_t n = 0; for (unsigned i = 0; i < 4; ++i) n |= uint32_t(byte()) << (8 * i);
        float f; memcpy(&f, &n, 4); if (!std::isfinite(f)) ok = false; return f;
    }
    template<unsigned N> void string(char (&s)[N])
    {
        const unsigned n = byte();
        if (!ok || n >= N || n > length - offset) { ok = false; return; }
        for (unsigned i = 0; i < n; ++i) { s[i] = char(byte()); if (!s[i]) ok = false; }
        s[n] = 0;
    }
    void pose(Pose& p)
    {
        p.x = number(); p.y = number(); p.z = number(); p.yaw = number(); p.pitch = number();
        p.movement = byte(); for (auto& c : p.clips) string(c);
        // Reject corrupt transforms before they reach the spatial database.
        if (std::fabs(p.x) > 100000 || std::fabs(p.y) > 100000 || std::fabs(p.z) > 100000 ||
            std::fabs(p.yaw) > 100 || std::fabs(p.pitch) > 100 || (p.movement & ~3)) ok = false;
    }
    void appearance(Appearance& a)
    {
        string(a.section); string(a.visual); string(a.outfit); string(a.item); a.addons = byte(); string(a.name); pose(a.pose);
        if (!a.section[0] || !a.visual[0] || !a.name[0] || (a.addons & ~7)) ok = false;
    }
    bool done() const { return ok && offset == length; }
};
}
