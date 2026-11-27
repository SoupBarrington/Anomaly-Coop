#pragma once
#include <vector>
#include <cstdint>
#include <cstring>
#include <array>

namespace coop_world_wire
{
using byte = uint8_t;
using word = uint32_t;
constexpr word max_file = 64 * 1024 * 1024;
constexpr word chunk_size = 4096;
constexpr unsigned file_count = 3;
constexpr word identity_limit = 8 * 1024 * 1024;
constexpr unsigned manifest_prefix = file_count * 8;
inline bool valid_basename(const char* name, size_t length)
{
    if (length != 42 || std::memcmp(name, "coop_boot_", 10)) return false;
    for (size_t i = 10; i < length; ++i)
        if (!((name[i] >= '0' && name[i] <= '9') || (name[i] >= 'a' && name[i] <= 'f'))) return false;
    return true;
}
inline word read32(const byte* p)
{ return word(p[0]) | (word(p[1]) << 8) | (word(p[2]) << 16) | (word(p[3]) << 24); }
inline void write32(byte* p, word n)
{ for (unsigned i = 0; i != 4; ++i) p[i] = byte(n >> (8 * i)); }
inline word checksum(const byte* p, size_t n)
{
    static const std::array<word, 256> table = [] {
        std::array<word, 256> result = {};
        for (word i = 0; i != 256; ++i) {
            word c = i;
            for (unsigned j = 0; j != 8; ++j) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1)));
            result[i] = c;
        }
        return result;
    }();
    word crc = ~word(0);
    for (size_t i = 0; i < n; ++i) crc = (crc >> 8) ^ table[(crc ^ p[i]) & 255];
    return ~crc;
}
struct Pair
{
    std::vector<byte> files[file_count];
    word sizes[file_count] = {}, hashes[file_count] = {};
    char basename[64] = {};
    unsigned index = 0;
    bool begun = false, complete = false;
    void clear() { *this = Pair(); }
    bool begin(const byte* data, size_t size)
    {
        if (begun || !data || size < manifest_prefix || size > manifest_prefix + 64) return false;
        for (unsigned i = 0; i != file_count; ++i) {
            sizes[i] = read32(data + i * 8); hashes[i] = read32(data + i * 8 + 4);
            if (!sizes[i] || sizes[i] > (i == 2 ? identity_limit : max_file) || (!i && sizes[i] < 13)) return false;
        }
        const size_t name_len = size - manifest_prefix;
        if (!valid_basename((const char*)data + manifest_prefix, name_len)) return false;
        std::memcpy(basename, data + manifest_prefix, name_len);
        basename[name_len] = 0;
        begun = true;
        return true;
    }
    bool append(const byte* data, size_t size)
    {
        if (!begun || complete || index == file_count || size <= 5 || size > chunk_size + 5 || data[0] != index) return false;
        const word offset = read32(data + 1);
        if (offset != files[index].size() || size - 5 > sizes[index] - offset) return false;
        files[index].insert(files[index].end(), data + 5, data + size);
        if (files[index].size() == sizes[index]) {
            if (checksum(files[index].data(), files[index].size()) != hashes[index]) return false;
            ++index;
        }
        return true;
    }
    bool finish(size_t size)
    { if (!begun || complete || index != file_count || size) return false; complete = true; return true; }
    bool manifest(byte* data, size_t& size) const
    {
        for (unsigned i = 0; i != file_count; ++i) {
            if (files[i].empty() || files[i].size() > (i == 2 ? identity_limit : max_file) || (!i && files[i].size() < 13)) return false;
            write32(data + i * 8, word(files[i].size()));
            write32(data + i * 8 + 4, checksum(files[i].data(), files[i].size()));
        }
        const size_t name_len = std::strlen(basename);
        if (!valid_basename(basename, name_len)) return false;
        std::memcpy(data + manifest_prefix, basename, name_len);
        size = manifest_prefix + name_len;
        return true;
    }
};
}

