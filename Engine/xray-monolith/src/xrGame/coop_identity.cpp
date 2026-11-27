#include "stdafx.h"
#include "coop_identity.h"
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")

bool coop_new_world_session(uint64_t& session)
{
    uint64_t value = 0;
    if (BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(&value), sizeof(value),
        BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0 || !value) return false;
    session = value;
    return true;
}

bool coop_read_identity(char (&identity)[33])
{
    identity[0] = 0;
    string_path path;
    FS.update_path(path, "$app_data_root$", "coop_player.txt");
    // Use the same filesystem for both operations. The engine index may not
    // contain the profile just created by CreateFileA earlier in this process.
    HANDLE input = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (input != INVALID_HANDLE_VALUE)
    {
        char data[65];
        DWORD count=0;
        const bool read=ReadFile(input,data,sizeof(data),&count,nullptr)!=FALSE;
        CloseHandle(input);
        bool valid=read && count>=32 && count<=64 && coop_valid_identity(data,32);
        for (DWORD i=32;valid && i<count;++i)
            valid=data[i]==0 || data[i]=='\r' || data[i]=='\n' || data[i]==' ' || data[i]=='\t';
        if (!valid) { Msg("! coop invalid or unreadable coop_player.txt"); return false; }
        memcpy(identity,data,32);identity[32]=0;
        xr_strlwr(identity);
        return true;
    }
    const DWORD error=GetLastError();
    if(error!=ERROR_FILE_NOT_FOUND){Msg("! coop identity open failed %u",unsigned(error));return false;}
    u8 bytes[16];
    if (BCryptGenRandom(nullptr, bytes, sizeof(bytes), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return false;
    const char hex[] = "0123456789abcdef";
    for (unsigned i = 0; i < 16; ++i) { identity[i * 2] = hex[bytes[i] >> 4]; identity[i * 2 + 1] = hex[bytes[i] & 15]; }
    identity[32] = 0;
    // Never overwrite an existing identity, including a concurrent creator.
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) { identity[0] = 0; Msg("! coop identity create failed %u",unsigned(GetLastError())); return false; }
    DWORD written = 0;
    bool ok = WriteFile(file, identity, 32, &written, nullptr) && written == 32 && FlushFileBuffers(file);
    CloseHandle(file);
    if (!ok) { identity[0] = 0; Msg("! coop identity write failed; inspect coop_player.txt"); }
    return ok;
}
