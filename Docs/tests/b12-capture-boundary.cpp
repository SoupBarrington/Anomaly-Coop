#include "coop_capture_boundary.h"
#include "../xrPhysics/PhysicsStepRevision.h"
#include <cstdio>
#include <cstdlib>
unsigned checks=0;
#define CHECK(x) do { ++checks;if(!(x)){std::printf("FAIL boundary %d: %s\n",__LINE__,#x);std::exit(1);} }while(0)
int main()
{
    PhysicsStepRevision history;
    uint64_t sample = 77;
    CHECK(history.read(sample) && sample == 0);
    {
        PhysicsStepRevision::Pass step(history);
        CHECK(!history.read(sample) && sample == 0);
        { PhysicsStepRevision::Pass contact(history); CHECK(!history.read(sample)); }
        CHECK(!history.read(sample));
    }
    CHECK(history.read(sample) && sample == 2);
    try { PhysicsStepRevision::Pass contact(history); throw 1; } catch (int) {}
    CHECK(history.read(sample) && sample == 3);
    int registry=0,level=0,other=0;
    coop_world::CaptureBoundary boundary{{10,1,1},7,&registry,&level,100};
    auto check=[&](coop_world::Scope scope,uint64_t seq,const void* r,const void* l,uint32_t frame,bool failed,size_t pending) {
        return boundary.unchanged(scope,seq,r,l,frame,failed,pending);
    };
    CHECK(boundary.valid());
    CHECK(check({10,1,1},7,&registry,&level,100,false,0));
    CHECK(!check({11,1,1},7,&registry,&level,100,false,0)); // same sequence in new session
    CHECK(!check({10,2,1},7,&registry,&level,100,false,0));
    CHECK(!check({10,1,2},7,&registry,&level,100,false,0));
    CHECK(!check({},7,&registry,&level,100,false,0));
    CHECK(!check({10,1,1},8,&registry,&level,100,false,0));
    CHECK(!check({10,1,1},0,&registry,&level,100,false,0));
    CHECK(!check({10,1,1},7,&other,&level,100,false,0));
    CHECK(!check({10,1,1},7,&registry,&other,100,false,0));
    CHECK(!check({10,1,1},7,nullptr,&level,100,false,0));
    CHECK(!check({10,1,1},7,&registry,nullptr,100,false,0));
    CHECK(!check({10,1,1},7,&registry,&level,101,false,0));
    CHECK(!check({10,1,1},7,&registry,&level,100,true,0));
    CHECK(!check({10,1,1},7,&registry,&level,100,false,1));
    CHECK(!check({10,1,1},7,&registry,&level,100,false,65535));
    boundary.sequence=0;CHECK(check({10,1,1},0,&registry,&level,100,false,0)); // empty journal valid
    boundary.level=nullptr;CHECK(!boundary.valid());
    CHECK(!check({10,1,1},0,&registry,nullptr,100,false,0));
    boundary.level=&level;boundary.scope={};CHECK(!boundary.valid());
    std::printf("PASS capture boundary: %u checks\n",checks);
}
