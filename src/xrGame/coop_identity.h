#pragma once
#include <cstdint>

inline bool coop_valid_identity(const char* value, unsigned length)
{
    if (length != 32) return false;
    bool nonzero = false;
    for (unsigned i = 0; i < length; ++i)
    {
        char c = value[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
        if (c != '0') nonzero = true;
    }
    return nonzero;
}

bool coop_read_identity(char (&identity)[33]);
bool coop_new_world_session(uint64_t& session);
