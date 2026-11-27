// Engine boundary only. Socket calls below remain real Winsock calls.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock.h>
#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdarg>
#include <string>
#include <vector>
#include <stdexcept>
#include <algorithm>
#include <mutex>
#include <thread>
#include <atomic>
using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
static const int SD_SEND = 1; // Winsock 1 header used by the engine.
static std::vector<std::string> test_logs;
static void Msg(const char* format, ...) {
    char text[1024]; va_list args; va_start(args, format);
    vsnprintf(text, sizeof(text), format, args); va_end(args);
    test_logs.push_back(text);
}
#define IC inline
#define VERIFY(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (0)
#define R_ASSERT2(condition, message) do { if (!(condition)) throw std::runtime_error(message); } while (0)
class xrCriticalSection { public: std::recursive_mutex mutex; };
class xrCriticalSectionGuard {
    std::lock_guard<std::recursive_mutex> guard;
public: xrCriticalSectionGuard(xrCriticalSection& lock) : guard(lock.mutex) {}
};
#include "coop_id_pool.h"
struct xrServer { CCoopIDPool pool; CCoopIDPool& CoopIDs() { return pool; } };
static xrServer test_server;
static std::string test_level = "l01_escape";
static void* g_pGameLevel = (void*)1;
struct TestLevel { xrServer* Server = &test_server; const std::string& name() { return test_level; } };
static TestLevel& Level() { static TestLevel level; return level; }
#define xr_strlen strlen
#define xr_strcmp strcmp
#define xr_sprintf sprintf_s
template<size_t N> static void xr_strcpy(char (&dest)[N], const char* src) { strcpy_s(dest, N, src); }
class IConsole_Command {
public:
    using TInfo = char[256];
    bool bEmptyArgsHandled = false;
    IConsole_Command(LPCSTR) {}
    virtual void Execute(LPCSTR) {}
    virtual void Info(TInfo&) {}
    void InvalidSyntax() {}
};
struct TestConsole { void AddCommand(IConsole_Command*) {} };
static TestConsole test_console;
static TestConsole* Console = &test_console;
void coop_shutdown();
static DWORD test_clock_offset = 0;
static DWORD test_tick() { return ::GetTickCount() + test_clock_offset; }
// Fault injection for otherwise rare partial-send / would-block conditions.
static bool test_block_send = false;
static int test_send_limit = 0;
static int test_send(SOCKET s, const char* data, int size, int flags) {
    if (test_block_send) { WSASetLastError(WSAEWOULDBLOCK); return SOCKET_ERROR; }
    int result = ::send(s, data, test_send_limit ? (std::min)(size, test_send_limit) : size, flags);
    if (test_send_limit && result > 0) test_block_send = true;
    return result;
}
#define GetTickCount test_tick
#define send test_send

#include "coop_replica_protocol.h"
static bool test_body = false, test_visual_valid = true, test_send_pose = false;
static u16 test_body_id = 65535;
static u32 test_body_epoch = 0;
static int test_pose_count = 0;
static coop_wire::Pose test_last_pose;
static bool coop_capture_pose(coop_wire::Pose& p) { p = coop_wire::Pose(); return test_send_pose; }
static bool coop_capture_appearance(coop_wire::Appearance& a) {
    strcpy_s(a.section,"actor"); strcpy_s(a.visual,"actors/test"); strcpy_s(a.name,"test player"); return true;
}
static bool coop_validate_appearance(const coop_wire::Appearance&) { return test_visual_valid; }
static bool coop_create_replica(xrServer* s, u32 epoch, u16 id, const coop_wire::Appearance&) {
    if(test_body || !s->pool.Attach(id,epoch)) return false;
    test_body=true; test_body_id=id; test_body_epoch=epoch; return true;
}
static void coop_destroy_replica() {
    if(test_body) test_server.pool.Detach(test_body_id,test_body_epoch);
    test_body=false;
}
static void coop_apply_pose(const coop_wire::Pose& p) { test_last_pose=p; ++test_pose_count; }
static void coop_update_replica() {}
static bool coop_has_replica() { return test_body; }
static const char* coop_replica_name() { return test_body ? "test player" : "none"; }

static bool test_alive = true, test_frozen = false;
static int test_freezes = 0;
static bool coop_local_alive() { return test_alive; }
static void coop_freeze_replica() { test_frozen = true; ++test_freezes; }
