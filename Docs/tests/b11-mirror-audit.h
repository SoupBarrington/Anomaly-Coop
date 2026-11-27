#include "coop_mirror_audit.h"
#include <thread>
static void test_mirror_audit()
{
    MirrorAudit a; int client=0, host=0;
    MirrorAudit::Counts counts{};
    check(!a.attach(&client) && !a.snapshot(nullptr,counts),"audit attached without bootstrap");
    check(a.prepare() && !a.prepare(),"audit duplicate prepare");
    a.cancel_pending();
    check(!a.attach(&client) && a.prepare() && a.attach(&client),"audit cancelled bootstrap");
    a.record(&host,MirrorWork::Think); a.record(nullptr,MirrorWork::Think);
    a.record(&client,MirrorWork::Count);
    check(a.snapshot(&client,counts) && counts[2]==0,"audit counts unrelated world");
    check(!a.attach(&host) && !a.prepare() && !a.detach(&host),"audit active world replaced");
    puts("PASS mirror audit bootstrap, cancellation and world isolation");
    a.cancel_pending(); // TCP/reset_world happens before deferred disconnect.
    a.record(&client,MirrorWork::Switch);
    check(a.snapshot(&client,counts) && counts[0]==1,"transport cleanup stopped world observation");
    check(a.detach(&client) && !a.detach(&client),"audit unload");
    a.record(&client,MirrorWork::Switch);
    check(!a.snapshot(&client,counts),"audit stale world after unload");
    check(a.prepare() && a.attach(&client) && a.snapshot(&client,counts) && counts[0]==0,"address reuse retained counts");
    puts("PASS audit deferred unload and registry address reuse");
    auto record = [&]() { for (int i=0;i<10000;++i) a.record(&client,MirrorWork::Scheduled); };
    std::thread first(record), second(record);
    for (int i=0;i<1000;++i) check(a.snapshot(&client,counts),"audit concurrent snapshot");
    first.join(); second.join();
    check(a.snapshot(&client,counts) && counts[1]==20000,"audit parallel updates lost");
    check(a.detach(&client),"audit final detach");
    puts("PASS audit parallel updates and consistent snapshots");
}
