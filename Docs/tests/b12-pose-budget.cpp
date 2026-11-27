#include "coop_pose_sample.h"
#include "coop_world_journal.h"
#include <cstdio>
#include <cstdlib>
static void require(bool ok) { if(!ok) { std::puts("FAIL pose history budget");std::exit(1); } }
int main()
{
    const coop_world::Scope scope{1,1,1};
    for(unsigned objects : {1u,10u}) {
        coop_world::Journal journal;require(journal.begin(scope));
        uint64_t token=0,base=0;require(journal.pin(scope,token,base)==coop_world::JournalResult::Ok);
        std::vector<coop_world::PoseSample> samples(objects);
        const std::vector<uint8_t> payload(51);
        // High FPS never produces more than one ordinary write per 70 ms/life.
        for(uint32_t now=0;now<=60000;++now) for(unsigned i=0;i<objects;++i) {
            std::array<float,12> pose{};pose[9]=float(now+1);
            if(now && !samples[i].due(pose,now,false)) continue;
            require(journal.append(scope,coop_world::JournalKind::State,i+1,0,payload)==coop_world::JournalResult::Ok);
            samples[i]={pose,now};
        }
        require(journal.sequence()==858u*objects);
        coop_world::JournalCursor cursor;
        require(journal.cursor(scope,token,cursor)==(objects==1?coop_world::JournalResult::Ok:coop_world::JournalResult::Resnapshot));
        require(journal.size()==(objects==1?858u:4096u));
        std::printf("PASS pose budget: objects=%u duration_ms=60000 sequence=%llu retained=%zu cursor=%s\n",
            objects,static_cast<unsigned long long>(journal.sequence()),journal.size(),objects==1?"valid":"resnapshot");
    }
}
