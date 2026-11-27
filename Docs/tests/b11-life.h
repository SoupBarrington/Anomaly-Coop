#include "coop_life_ids.h"
static void test_life_ids()
{
    LifeIDs ids;uint32_t first=0,next=0,other=0;
    check(ids.add(0) && ids.lookup(0,first) && first!=0,"life id zero local");
    check(!ids.add(0) && ids.lookup(0,next) && next==first,"duplicate registration changed life");
    check(ids.add(42) && ids.lookup(42,other) && other!=first,"unique lives");
    // Online/offline representation is deliberately absent: neither changes ALife registration.
    for(unsigned i=0;i<100;++i) check(ids.lookup(0,next) && next==first,"stable life lookup");
    check(ids.remove(0) && !ids.lookup(0,next) && !ids.remove(0),"retired life remains live");
    check(ids.add(0) && ids.lookup(0,next) && next!=first && next!=other,"reused local id reused life");
    puts("PASS ALife life ids remain stable until actual retirement");
    first=next;ids.clear();
    check(ids.size()==0 && ids.add(0) && ids.lookup(0,next) && next>first,"registry reload recycled life");
    check(!ids.add(65535) && ids.size()==1,"invalid local life");
    puts("PASS reload clears bindings without resetting lifetime sequence");
    LifeIDs limit((std::numeric_limits<uint32_t>::max)());
    check(limit.add(1) && limit.lookup(1,next) && next==(std::numeric_limits<uint32_t>::max)(),"last valid life id");
    check(!limit.add(2) && !limit.healthy() && !limit.lookup(1,next),"life counter wrapped or exposed partial catalog");
    limit.clear();check(!limit.add(3),"clear revived exhausted counter");
    puts("PASS lifetime exhaustion fails closed without wrapping");
}
