#include "coop_bootstrap_tail.h"
#include "coop_journal_transfer.h"
#include <cstdio>
#include <cstdlib>
using namespace coop_world;
using u32=uint32_t;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL tail %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
template<class... Args>void Msg(const char*,Args...){}
Journal authority_journal(JournalLimits{3,9,8,1});
BootstrapTail bootstrap_tail;
bool selected_bundle_valid=true,journal_failed=false;
void* journal_registry=(void*)1;
struct Bundle {coop_world_wire::SnapshotCheckpoint value;const coop_world_wire::SnapshotCheckpoint& checkpoint()const{return value;}} selected_bundle;
#include "b12-bootstrap-tail-native.h"
int main(){
 const Scope scope{1,1,1};CHECK(authority_journal.begin(scope));
 selected_bundle.value={scope,1,0};
 CHECK(coop_world_bootstrap_tail_ok());CHECK(coop_world_bootstrap_tail_begin(scope));
 CHECK(!coop_world_bootstrap_tail_begin(scope));CHECK(bootstrap_tail.valid(authority_journal));
 auto append=[&](){CHECK(authority_journal.append(scope,JournalKind::State,42,0,{1})==JournalResult::Ok);};
 append();
 std::vector<uint8_t> exported;uint64_t exported_head=999;
 CHECK(coop_world_export_tail(selected_bundle.value,exported,exported_head) && exported_head==1);
 coop_world_wire::JournalRange decoded;CHECK(coop_world_wire::decode_journal_range(exported.data(),exported.size(),selected_bundle.value,decoded) && decoded.records.size()==1);
 auto wrong=selected_bundle.value;++wrong.snapshot_id;CHECK(!coop_world_export_tail(wrong,exported,exported_head) && exported_head==1);
 append();append();CHECK(coop_world_bootstrap_tail_ok());
 append();CHECK(!coop_world_bootstrap_tail_ok());
 coop_world_bootstrap_tail_release();CHECK(!bootstrap_tail.active() && authority_journal.sequence()==4);
 CHECK(!coop_world_bootstrap_tail_begin(scope)); // old base must not silently rebase
 selected_bundle.value={scope,2,4};CHECK(coop_world_bootstrap_tail_begin(scope));
 journal_failed=true;CHECK(!coop_world_bootstrap_tail_ok());coop_world_bootstrap_tail_release();CHECK(!coop_world_bootstrap_tail_begin(scope));journal_failed=false;
 selected_bundle_valid=false;CHECK(!coop_world_bootstrap_tail_begin(scope));selected_bundle_valid=true;
 journal_registry=nullptr;CHECK(!coop_world_bootstrap_tail_begin(scope));journal_registry=(void*)1;
 CHECK(!coop_world_bootstrap_tail_begin({2,1,1}));
 CHECK(coop_world_bootstrap_tail_begin(scope));coop_world_bootstrap_tail_release();coop_world_bootstrap_tail_release();
 CHECK(coop_world_bootstrap_tail_begin(scope));
 CHECK(authority_journal.append(scope,JournalKind::State,42,0,std::vector<uint8_t>(9))==JournalResult::Resnapshot);
 CHECK(!coop_world_bootstrap_tail_ok());coop_world_bootstrap_tail_release();
 selected_bundle.value={scope,3,5};CHECK(coop_world_bootstrap_tail_begin(scope));
 authority_journal.end();CHECK(!bootstrap_tail.valid(authority_journal));CHECK(authority_journal.begin(scope));
 // Late release of old token must not cancel the next journal generation's pin.
 BootstrapTail newer;CHECK(newer.begin(authority_journal,{scope,4,0}));bootstrap_tail.release(authority_journal);CHECK(newer.valid(authority_journal));newer.release(authority_journal);
 CHECK(!newer.begin(authority_journal,{scope,5,1}));CHECK(!newer.begin(authority_journal,{scope,0,0}));
 Journal small(JournalLimits{10,3,3,1});CHECK(small.begin(scope));BootstrapTail limited;CHECK(limited.begin(small,{scope,1,0}));
 for(unsigned n=0;n<4;++n)CHECK(small.append(scope,JournalKind::State,1,0,{1})==JournalResult::Ok);
 CHECK(!limited.valid(small));limited.release(small);
 // A pin reserves a cursor slot, not an unbounded allocation of history.
 CHECK(limited.begin(small,{scope,2,4}));BootstrapTail full;CHECK(!full.begin(small,{scope,2,4}));
 limited.release(small);CHECK(full.begin(small,{scope,3,4}));full.release(small);
 Journal tracked(JournalLimits{3,9,8,1});CHECK(tracked.begin(scope));BootstrapTail ack;CHECK(ack.begin(tracked,{scope,9,0}));
 CHECK(!ack.acknowledge(tracked,1));CHECK(!ack.sent(tracked,1));
 CHECK(tracked.append(scope,JournalKind::State,1,0,{1})==JournalResult::Ok);
 CHECK(ack.sent(tracked,1));CHECK(ack.valid(tracked));CHECK(ack.applied()==0);
 CHECK(!ack.acknowledge(tracked,0));CHECK(!ack.acknowledge(tracked,2));CHECK(ack.acknowledge(tracked,1));
 CHECK(ack.applied()==1 && ack.valid(tracked));CHECK(ack.acknowledge(tracked,1));
 uint64_t head=99;std::vector<JournalRecord> rows;CHECK(!ack.copy(tracked,head,rows) && head==99);
 for(unsigned n=0;n<3;++n)CHECK(tracked.append(scope,JournalKind::State,1,0,{1})==JournalResult::Ok);
 CHECK(ack.valid(tracked)); // evicting acknowledged record does not invalidate retained suffix
 CHECK(tracked.append(scope,JournalKind::State,1,0,{1})==JournalResult::Ok);CHECK(!ack.valid(tracked));ack.release(tracked);
 CHECK(ack.begin(tracked,{scope,10,5}));CHECK(ack.sent(tracked,5));CHECK(ack.acknowledge(tracked,5));CHECK(ack.applied()==5);ack.release(tracked);
 std::printf("PASS bootstrap journal tail: %u checks\n",checks);
}
