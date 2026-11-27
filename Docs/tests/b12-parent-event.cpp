#include "coop_window_replay.h"
#include "coop_parent_plan.h"
#include <cstdio>
#include <cstdlib>
using namespace coop_world;using namespace coop_world_wire;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL parent event %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
int main(){
 SelectedBaseline b;b.checkpoint={{1,2,3},4,10};
 SelectedState kit;kit.life=100;kit.section=2;kit.uses=2;kit.max_uses=3;kit.condition=.7f;kit.pose[0]=kit.pose[4]=kit.pose[8]=1;kit.graph=4;kit.node=5;b.rows={kit};
 ParentEvent attach;attach.state=kit;attach.state.parent_life=200;attach.state.pose={};attach.state.graph=9;attach.state.node=10;
 std::vector<uint8_t> p;CHECK(encode_parent_event(attach,p)&&p.size()==94);
 JournalRecord take{11,JournalKind::Parent,100,200,p};ParentEvent decoded;
 CHECK(decode_parent_event(take,decoded)&&decoded.previous==0&&decoded.state.graph==9);
 auto sentinel=decoded;sentinel.previous=999;
 for(size_t n=0;n<p.size();++n){auto bad=take;bad.payload.resize(n);decoded=sentinel;CHECK(!decode_parent_event(bad,decoded)&&decoded.previous==999);}
 for(unsigned k=0;k<8;++k){auto bad=take;switch(k){case 0:bad.payload[0]=2;break;case 1:bad.sequence=0;break;case 2:bad.kind=JournalKind::RegistryParent;break;case 3:bad.life=9;break;case 4:bad.parent_life=300;break;case 5:write32(bad.payload.data()+1,200);break;case 6:write32(bad.payload.data()+1,100);break;case 7:bad.payload.push_back(0);break;}CHECK(!decode_parent_event(bad,decoded));}
 ParentEvent detach;detach.previous=200;detach.state=kit;detach.state.pose[9]=23;detach.state.graph=8;detach.state.node=11;
 CHECK(encode_parent_event(detach,p));JournalRecord drop{12,JournalKind::Parent,100,0,p};
 CHECK(decode_parent_event(drop,decoded)&&decoded.state.pose[9]==23&&decoded.previous==200);
 auto badEvent=detach;badEvent.state.pose[0]=0;CHECK(!encode_parent_event(badEvent,p));
 badEvent=detach;badEvent.state.condition=2;CHECK(!encode_parent_event(badEvent,p));
 badEvent=detach;badEvent.state.uses=4;CHECK(!encode_parent_event(badEvent,p));
 JournalWindow w{b.checkpoint,10,12,{take,drop}};std::vector<uint8_t> wire;CHECK(encode_journal_window(w,wire));
 JournalWindowReceiver rx;CHECK(rx.begin(b.checkpoint,10,wire.size(),checksum(wire.data(),wire.size())));
 for(size_t i=0;i<wire.size();++i)CHECK(rx.append(i,wire.data()+i,1));JournalWindow received;CHECK(rx.finish(received));
 SelectedWindowReplay replay;CHECK(replay.begin(b));SelectedReplayFailure failure;unsigned writes=0;
 CHECK(replay.apply(received,[&](const SelectedReplayPlan& plan){++writes;CHECK(plan.parents.size()==2&&plan.parents[0].before.parent_life==0&&plan.parents[1].before.parent_life==200);CHECK(plan.rows[0].pose[9]==23&&plan.rows[0].node==11);return true;},failure));
 CHECK(writes==1&&replay.applied()==12&&replay.state().rows[0].parent_life==0);
 // Identical sequence over separate windows produces identical accumulated state.
 replay.clear();CHECK(replay.begin(b));w.head=11;w.records={take};
 CHECK(replay.apply(w,[](const SelectedReplayPlan& p){return p.parents.size()==1;},failure));
 w.after=11;w.head=12;w.records={drop};CHECK(replay.apply(w,[](const SelectedReplayPlan& p){return p.parents.size()==1;},failure));CHECK(replay.state().rows[0].pose[9]==23);
 CHECK(!replay.apply(w,[](const SelectedReplayPlan&){return true;},failure)&&replay.applied()==12);
 replay.clear();CHECK(replay.begin(b));w.after=10;w.head=12;w.records={take,drop};
 CHECK(!replay.apply(w,[](const SelectedReplayPlan&){return false;},failure)&&replay.applied()==10&&replay.state().rows[0].parent_life==0);
 // Wrong old owner in a later record prevents ALL writes and advancement.
 replay.clear();CHECK(replay.begin(b));write32(w.records[1].payload.data()+1,201);writes=0;
 CHECK(!replay.apply(w,[&](const SelectedReplayPlan&){++writes;return true;},failure)&&!writes&&replay.applied()==10);
 SnapshotBindings bindings;std::vector<SnapshotID> ids={{5,65535,100,ObjectDomain::CommonItem,"medkit",true},{6,65535,200,ObjectDomain::CommonCreature,"stalker",true},{7,65535,300,ObjectDomain::Actor,"actor",true}};
 CHECK(bindings.begin(b.checkpoint.scope,ids));for(const auto& id:ids)CHECK(bindings.observe(id.local,id.parent,id.section.c_str(),id.life+1000));
 CHECK(bindings.reparent(100,0,200));ObjectDomain domain;bool online=false;CHECK(bindings.switch_target(5,6,1100,domain,online));
 CHECK(!bindings.reparent(100,0,200));CHECK(!bindings.reparent(100,200,300));CHECK(!bindings.reparent(200,0,100));
 CHECK(bindings.reparent(100,200,0));CHECK(bindings.switch_target(5,65535,1100,domain,online));
 std::printf("PASS full parent event/window/bindings: %u checks\n",checks);
}
