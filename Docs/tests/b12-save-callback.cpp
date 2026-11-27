#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <string>
using BOOL=int;
constexpr BOOL FALSE=0;
struct NET_Packet { int bytes=0; };
struct Binder {
    bool fail_save=false,fail_relevant=false;
    void save(NET_Packet* p) { ++p->bytes;if(fail_save)throw std::runtime_error("save fault"); }
    BOOL net_SaveRelevant() { if(fail_relevant)throw std::runtime_error("relevant fault");return 1; }
};
struct CScriptBinder {
    Binder* m_object=nullptr;unsigned clears=0;
    void clear() { ++clears;m_object=nullptr; }
    void save(NET_Packet&);
    BOOL net_SaveRelevant();
};
const void* capture_registry=nullptr;
bool capture_failed=false;
uint32_t capture_callback_failures=0;
std::string last_phase;
unsigned field_checks=0;
void coop_world_check_capture_fields(const char*) { ++field_checks; }
void Msg(const char*,const char* phase) { last_phase=phase; }
#include "b12-save-callback-native.h"
unsigned checks=0;
#define CHECK(x) do { ++checks;if(!(x)){std::printf("FAIL callback %d: %s\n",__LINE__,#x);std::exit(1);} }while(0)
int main()
{
    NET_Packet packet;Binder object;CScriptBinder binder;
    binder.save(packet);CHECK(packet.bytes==0 && !capture_failed);
    CHECK(!binder.net_SaveRelevant() && !capture_failed);
    binder.m_object=&object;binder.save(packet);CHECK(packet.bytes==1 && !capture_failed && !binder.clears);
    CHECK(binder.net_SaveRelevant()==1);
    CHECK(field_checks==2);
    object.fail_save=true;binder.save(packet);
    CHECK(packet.bytes==2 && binder.clears==1 && !binder.m_object && !capture_failed && !capture_callback_failures); // solo
    CHECK(field_checks==2); // no success check after throwing
    capture_registry=&object;binder.m_object=&object;binder.save(packet);
    CHECK(packet.bytes==3 && binder.clears==2 && capture_failed && capture_callback_failures==1 && last_phase=="binder_save");
    capture_failed=false;object.fail_save=false;binder.m_object=&object;object.fail_relevant=true;
    CHECK(!binder.net_SaveRelevant() && capture_failed && capture_callback_failures==2 && last_phase=="binder_save_relevant");
    CHECK(!binder.m_object && binder.clears==3);
    capture_failed=false;capture_callback_failures=0;object.fail_relevant=false;binder.m_object=&object;
    CHECK(binder.net_SaveRelevant()==1);binder.save(packet);
    CHECK(!capture_failed && !capture_callback_failures && binder.clears==3); // new attempt
    coop_world_capture_callback_failed("alife_save");CHECK(capture_failed && capture_callback_failures==1 && last_phase=="alife_save");
    capture_callback_failures=(std::numeric_limits<uint32_t>::max)();coop_world_capture_callback_failed(nullptr);
    CHECK(capture_callback_failures==(std::numeric_limits<uint32_t>::max)() && last_phase=="unknown");
    capture_registry=nullptr;capture_failed=false;coop_world_capture_callback_failed("outside");CHECK(!capture_failed && last_phase=="unknown");
    binder.m_object=&object;object.fail_relevant=true;CHECK(!binder.net_SaveRelevant() && !capture_failed && binder.clears==4);
    std::printf("PASS native save callback faults: %u checks\n",checks);
}
