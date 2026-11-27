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
int main(){CCoopIDPool pool;u16 id=65535;VERIFY(pool.TryGenerate(id)&&id==1);pool.Free(id,0);u8 bits[8192];auto epoch=pool.Snapshot(bits,sizeof(bits));VERIFY(pool.Reserve(1,epoch));VERIFY(pool.TryGenerate(id)&&id==2);VERIFY(pool.ReservedCount()==1);pool.Free(id,0);pool.Release(epoch);for(u32 n=1;n<65535;++n)pool.Generate(u16(n));id=123;VERIFY(!pool.TryGenerate(id)&&id==123);pool.Free(500,0);VERIFY(pool.TryGenerate(id)&&id==500);VERIFY(!pool.TryGenerate(id));pool.Clear();VERIFY(pool.TryGenerate(id)&&id==1);pool.Clear();id=123;VERIFY(!pool.TryGenerateWhere(id,[](u16){return false;})&&id==123);VERIFY(pool.TryGenerateWhere(id,[](u16 candidate){return candidate>74;})&&id==75);VERIFY(pool.TryGenerate(id)&&id==1);puts("PASS native ID pool: allocation, reservation, exhaustion, reuse, reset");}