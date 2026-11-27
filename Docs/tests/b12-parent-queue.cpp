#include "coop_parent_queue.h"
#include "coop_window_replay.h"
#include <cstdio>
#include <cstdlib>
using namespace coop_world;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL parent queue %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
int main(){
 const Scope scope{1,2,3};SelectedState a;a.life=100;a.section=2;a.parent_life=200;a.uses=2;a.max_uses=3;a.condition=.8f;
 auto b=a;b.life=101;b.parent_life=201;
 auto root=a;root.parent_life=0;root.pose[0]=root.pose[4]=root.pose[8]=1;root.pose[9]=12;
 auto attached=a;attached.parent_life=300;
 ParentCommitQueue queue;CHECK(queue.begin(scope,{a,b}));uint64_t sell=0,buy=0,other=0;
 CHECK(queue.commit(scope,100,200,0,10,sell));CHECK(queue.commit(scope,100,0,300,10,buy));CHECK(sell!=buy);
 uint32_t committed=0;uint64_t receipt=999;CHECK(queue.committed_parent(100,committed)&&committed==300);
 CHECK(!queue.receipt(scope,100,0,300,receipt)&&receipt==999);
 CHECK(queue.receipt(scope,100,200,0,receipt)&&receipt==sell);
 CHECK(queue.commit(scope,101,201,301,11,other));auto b_after=b;b_after.parent_life=301;
 CHECK(queue.complete(scope,other,b_after));std::vector<ParentEvent> events;std::vector<uint64_t> tickets;
 auto append=[&](uint64_t ticket,const ParentEvent& event){tickets.push_back(ticket);events.push_back(event);return true;};
 CHECK(queue.drain(scope,append)&&events.empty());
 CHECK(queue.complete(scope,sell,root));CHECK(queue.drain(scope,append)&&events.size()==1&&queue.pending()==2);
 CHECK(queue.complete(scope,buy,attached));CHECK(queue.drain(scope,append)&&queue.pending()==0);
 CHECK(tickets==std::vector<uint64_t>({sell,buy,other}));CHECK(events[0].previous==200&&events[0].state.pose[9]==12&&events[1].previous==0&&events[1].state.parent_life==300);
 // Feed the actual queued payloads through CJR2 replay, split at every boundary.
 for(size_t split=1;split<=events.size();++split) {
     SelectedBaseline baseline;baseline.checkpoint={scope,1,0};baseline.rows={a,b};SelectedWindowReplay replay;CHECK(replay.begin(baseline));
     size_t after=0;while(after<events.size()) {
         const auto head=(std::min)(events.size(),after+split);coop_world_wire::JournalWindow w{baseline.checkpoint,after,head,{}};
         for(size_t i=after;i<head;++i){std::vector<uint8_t> payload;CHECK(encode_parent_event(events[i],payload));w.records.push_back({i+1,JournalKind::Parent,events[i].state.life,events[i].state.parent_life,payload});}
         SelectedReplayFailure failure;CHECK(replay.apply(w,[](const SelectedReplayPlan& p){return !p.parents.empty();},failure));after=head;
     }
     CHECK(replay.applied()==3&&replay.state().rows[0].parent_life==300&&replay.state().rows[1].parent_life==301);
 }
 // ABA does not disappear; even the intermediate root pose is retained.
 queue.clear();CHECK(queue.begin(scope,{a}));CHECK(queue.commit(scope,100,200,0,0,sell));CHECK(queue.commit(scope,100,0,200,0,buy));
 CHECK(queue.complete(scope,sell,root));CHECK(queue.complete(scope,buy,a));events.clear();CHECK(queue.drain(scope,append)&&events.size()==2&&events[0].state.pose[9]==12);
 // Reject out-of-order runtime completion and do not publish a guessed final state.
 queue.clear();CHECK(queue.begin(scope,{a}));CHECK(queue.commit(scope,100,200,0,0,sell));CHECK(queue.commit(scope,100,0,300,0,buy));
 CHECK(!queue.complete(scope,buy,attached)&&queue.failed());events.clear();CHECK(!queue.drain(scope,append)&&events.empty());
 // Late malformed completion blocks all queued publication.
 for(unsigned bad=0;bad<7;++bad){
     queue.clear();CHECK(queue.begin(scope,{a}));CHECK(queue.commit(scope,100,200,0,0,sell));auto value=root;auto current=scope;auto ticket=sell;
     switch(bad){case 0:value.pose[0]=0;break;case 1:value.life=999;break;case 2:value.max_uses=4;break;case 3:value.condition=2;break;case 4:current.authority_epoch++;break;case 5:ticket++;break;case 6:value.parent_life=300;value.pose={};break;}
     CHECK(!queue.complete(current,ticket,value)&&queue.failed());
 }
 queue.clear();CHECK(queue.begin(scope,{a}));uint64_t unchanged=999;
 CHECK(!queue.commit(scope,100,201,0,0,unchanged)&&unchanged==999&&queue.pending()==0);
 queue.clear();CHECK(queue.begin(scope,{a}));CHECK(!queue.commit(scope,100,200,100,0,unchanged));
 queue.clear();CHECK(queue.begin(scope,{a}));CHECK(!queue.commit(scope,100,200,200,0,unchanged));
 queue.clear();CHECK(queue.begin(scope,{a}));CHECK(!queue.commit(scope,999,200,0,0,unchanged));
 ParentCommitQueue bounded(1,5);CHECK(bounded.begin(scope,{a}));CHECK(bounded.commit(scope,100,200,0,0,sell));CHECK(!bounded.commit(scope,100,0,300,0,unchanged)&&unchanged==999);
 bounded.clear();CHECK(bounded.begin(scope,{a}));CHECK(bounded.commit(scope,100,200,0,UINT32_MAX-2,sell));CHECK(bounded.poll(1));CHECK(!bounded.poll(2)&&bounded.failed());
 // Same-scope restart cannot turn a stale ticket into a valid completion.
 queue.clear();CHECK(queue.begin(scope,{a}));CHECK(queue.commit(scope,100,200,0,0,sell));queue.clear();CHECK(queue.begin(scope,{a}));CHECK(queue.commit(scope,100,200,0,0,buy));CHECK(sell!=buy);CHECK(!queue.complete(scope,sell,root));
 // A failing append preserves the uncommitted front and poisons retries.
 queue.clear();CHECK(queue.begin(scope,{a}));CHECK(queue.commit(scope,100,200,0,0,sell));CHECK(queue.commit(scope,100,0,300,0,buy));CHECK(queue.complete(scope,sell,root));CHECK(queue.complete(scope,buy,attached));unsigned writes=0;
 CHECK(!queue.drain(scope,[&](uint64_t,const ParentEvent&){return ++writes==1;})&&writes==2&&queue.pending()==1);
 CHECK(!queue.drain(scope,[&](uint64_t,const ParentEvent&){++writes;return true;})&&writes==2);
 // Invalid configuration/baseline cannot arm capture.
 for(auto limit:{size_t(0),size_t(4097)}){ParentCommitQueue invalid(limit);CHECK(!invalid.begin(scope,{a})&&!invalid.active());}
 for(auto timeout:{uint32_t(0),uint32_t(0x80000000u)}){ParentCommitQueue invalid(1,timeout);CHECK(!invalid.begin(scope,{a})&&!invalid.active());}
 queue.clear();CHECK(!queue.begin(Scope{},{a})&&!queue.active());
 queue.clear();CHECK(!queue.begin(scope,{a,a})&&!queue.active());
 queue.clear();auto invalid=a;invalid.uses=4;CHECK(!queue.begin(scope,{invalid}));
 queue.clear();CHECK(queue.begin(scope,{a}));CHECK(!queue.begin(scope,{a})&&queue.failed());
 queue.clear();CHECK(queue.begin(scope,{a}));CHECK(!queue.complete(scope,1,root));
 queue.clear();CHECK(queue.begin(scope,{a}));CHECK(queue.commit(scope,100,200,0,0,sell));CHECK(queue.complete(scope,sell,root));
 CHECK(queue.poll(10000)); // ready data does not become an unfinished callback
 CHECK(!queue.complete(scope,sell,root)&&queue.failed());
 queue.clear();CHECK(queue.begin(scope,{}));CHECK(queue.add(scope,a));
 uint32_t owner=0;CHECK(queue.committed_parent(a.life,owner)&&owner==a.parent_life);
 CHECK(queue.remove(scope,a.life)&&!queue.committed_parent(a.life,owner));CHECK(queue.add(scope,a));
 CHECK(queue.commit(scope,100,200,0,0,sell));CHECK(!queue.remove(scope,100)&&queue.failed());
 std::printf("PASS ordered parent commit queue: %u checks\n",checks);
}
