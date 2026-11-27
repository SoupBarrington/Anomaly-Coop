#include "coop_selected_replay.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace coop_world;using namespace coop_world_wire;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL replay %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
std::vector<uint8_t> number(uint8_t tag,float value){std::vector<uint8_t> p(6);p[0]=1;p[1]=tag;selected_put_float(p.data()+2,value);return p;}
std::vector<uint8_t> pose(uint8_t section,float x){std::vector<uint8_t> p(51);p[0]=1;p[1]=3;p[2]=section;for(unsigned i=0;i<12;++i)selected_put_float(p.data()+3+i*4,i==0||i==4||i==8?1.f:(i==9?x:0.f));return p;}
int main(){
 SelectedBaseline base;base.checkpoint={{1,2,3},7,100};
 SelectedState dog;dog.life=10;dog.section=1;dog.health=1;dog.pose[0]=dog.pose[4]=dog.pose[8]=1;
 SelectedState kit;kit.life=20;kit.parent_life=99;kit.section=2;kit.uses=3;kit.max_uses=3;kit.condition=1;
 auto dead=dog;dead.life=30;dead.health=-1;dead.dead=1;dead.level_death=50;dead.game_death=60;
 auto rootkit=kit;rootkit.life=40;rootkit.parent_life=0;rootkit.pose=dog.pose;
 base.rows={dog,kit,dead,rootkit};
 std::vector<uint8_t> death(18);death[0]=1;death[1]=5;selected_put_float(death.data()+2,-.5f);write32(death.data()+6,70);put(death.data()+10,80,8);
 JournalRange range{base.checkpoint,106,{{101,JournalKind::State,10,0,pose(1,12)},{102,JournalKind::State,10,0,number(2,.25f)},
 {103,JournalKind::State,20,0,{1,1,1}},{104,JournalKind::State,20,0,number(4,.2f)},{105,JournalKind::State,30,0,death},{106,JournalKind::State,40,0,pose(2,33)}}};
 SelectedReplayPlan plan;SelectedReplayFailure failure;
 CHECK(plan_selected_replay(base,range,plan,failure));CHECK(failure.error==SelectedReplayError::None && plan.head==106 && plan.checkpoint==base.checkpoint);
 CHECK(plan.processed==6&&plan.changed==4&&plan.poses==2&&plan.health==1&&plan.uses==1&&plan.condition==1&&plan.death==1);
 CHECK(plan.rows[0].pose[9]==12&&plan.rows[0].health==.25f&&plan.rows[1].uses==1&&plan.rows[1].condition==.2f&&plan.rows[2].game_death==80&&plan.rows[3].pose[9]==33);
 CHECK(base.rows[0].health==1&&base.rows[0].pose[9]==0&&base.rows[1].uses==3); // source unchanged
 const auto saved=plan;
 auto reject=[&](const SelectedBaseline& b,const JournalRange& r,SelectedReplayError expected){
   CHECK(!plan_selected_replay(b,r,plan,failure));CHECK(failure.error==expected);
   CHECK(plan.head==saved.head&&plan.processed==saved.processed&&plan.rows[0].health==saved.rows[0].health&&plan.rows[3].pose==saved.rows[3].pose);
 };
 for(size_t row=0;row<range.records.size();++row){
   for(size_t size=0;size<range.records[row].payload.size();++size){auto bad=range;bad.records[row].payload.resize(size);reject(base,bad,SelectedReplayError::InvalidPayload);}
   auto bad=range;bad.records[row].payload.push_back(0);reject(base,bad,SelectedReplayError::InvalidPayload);
   bad=range;bad.records[row].payload[0]=2;reject(base,bad,SelectedReplayError::InvalidPayload);
   bad=range;bad.records[row].payload[1]=99;reject(base,bad,SelectedReplayError::InvalidPayload);
 }
 auto bad=range;bad.records.back().life=999;reject(base,bad,SelectedReplayError::UnknownLife);CHECK(failure.sequence==106&&failure.life==999);
 for(auto kind:{JournalKind::Spawn,JournalKind::Destroy,JournalKind::Parent,JournalKind::RegistryAdd,JournalKind::RegistryRemove,JournalKind::RegistryParent,JournalKind::SelectedReady}){bad=range;bad.records.back().kind=kind;reject(base,bad,SelectedReplayError::UnsupportedKind);}
 bad=range;bad.records[2].payload[2]=4;reject(base,bad,SelectedReplayError::InvalidPayload);
 bad=range;bad.records[3].payload=number(4,1.1f);reject(base,bad,SelectedReplayError::InvalidPayload);
 bad=range;bad.records[3].payload=number(4,std::numeric_limits<float>::quiet_NaN());reject(base,bad,SelectedReplayError::InvalidPayload);
 bad=range;bad.records[1].payload=number(2,std::numeric_limits<float>::infinity());reject(base,bad,SelectedReplayError::InvalidPayload);
 bad=range;bad.records[0].payload[2]=2;reject(base,bad,SelectedReplayError::InvalidPayload);
 bad=range;selected_put_float(bad.records[0].payload.data()+3,-1);reject(base,bad,SelectedReplayError::InvalidPayload);
 bad=range;bad.records[0].life=20;bad.records[0].payload=pose(2,0);reject(base,bad,SelectedReplayError::InvalidPayload);
 bad=range;bad.records[1].life=20;reject(base,bad,SelectedReplayError::InvalidPayload);
 bad=range;write32(bad.records[4].payload.data()+6,0);reject(base,bad,SelectedReplayError::InvalidPayload);
 bad=range;bad.records[1].payload=number(2,0);reject(base,bad,SelectedReplayError::UnstableLife);
 bad=range;bad.records[4].life=10;reject(base,bad,SelectedReplayError::LifecycleChange);
 bad=range;bad.records[1].payload=number(2,-.1f);bad.records[4].life=10;reject(base,bad,SelectedReplayError::LifecycleChange);
 bad=range;bad.records[1].life=30;reject(base,bad,SelectedReplayError::InvalidPayload); // positive health on completed corpse
 bad=range;++bad.checkpoint.snapshot_id;reject(base,bad,SelectedReplayError::WrongCheckpoint);
 bad=range;++bad.checkpoint.scope.authority_epoch;reject(base,bad,SelectedReplayError::WrongCheckpoint);
 bad=range;++bad.records.back().sequence;reject(base,bad,SelectedReplayError::InvalidRange);
 bad=range;--bad.records.back().sequence;reject(base,bad,SelectedReplayError::InvalidRange);
 bad=range;bad.head=99;reject(base,bad,SelectedReplayError::InvalidRange);
 bad=range;bad.records.pop_back();reject(base,bad,SelectedReplayError::InvalidRange);
 auto badbase=base;badbase.rows[0].health=0;reject(badbase,range,SelectedReplayError::InvalidBaseline);
 badbase=base;badbase.rows[0].pose[0]=0;reject(badbase,range,SelectedReplayError::InvalidBaseline);
 badbase=base;badbase.rows[1].life=10;reject(badbase,range,SelectedReplayError::InvalidBaseline);
 badbase=base;badbase.rows[1].condition=-1;reject(badbase,range,SelectedReplayError::InvalidBaseline);
 bad=range;bad.records[0].payload.resize(journal_single_limit+1);reject(base,bad,SelectedReplayError::InvalidRange);
 // An earlier valid NEW value must not leak when a later operation is unsupported.
 bad=range;bad.records[1].payload=number(2,.9f);bad.records.back().kind=JournalKind::Destroy;
 reject(base,bad,SelectedReplayError::UnsupportedKind);CHECK(plan.rows[0].health==.25f);
 CHECK(plan_selected_replay(base,range,plan,failure));CHECK(plan.rows[1].uses==1 && plan.processed==6); // replaying produces a plan, no duplicated effects
 JournalRange empty{base.checkpoint,100,{}};CHECK(plan_selected_replay(base,empty,plan,failure)&&plan.changed==0&&plan.processed==0);
 JournalRange repeat{base.checkpoint,100+4096,{}};
 for(uint64_t i=0;i<4096;++i)repeat.records.push_back({101+i,JournalKind::State,10,0,number(2,1)});
 CHECK(plan_selected_replay(base,repeat,plan,failure)&&plan.changed==0&&plan.processed==4096);
 auto edge=base;edge.checkpoint.base_sequence=UINT64_MAX-1;
 JournalRange last{edge.checkpoint,UINT64_MAX,{{UINT64_MAX,JournalKind::State,10,0,number(2,.5f)}}};
 CHECK(plan_selected_replay(edge,last,plan,failure)&&plan.head==UINT64_MAX&&plan.rows[0].health==.5f);
 // Whole wire-to-plan path, not only manually constructed records.
 std::vector<uint8_t> encoded;CHECK(encode_journal_range(range,encoded));JournalRange decoded;
 CHECK(decode_journal_range(encoded.data(),encoded.size(),base.checkpoint,decoded));
 CHECK(plan_selected_replay(base,decoded,plan,failure)&&plan.rows[3].pose[9]==33);
 auto no_objects=base;no_objects.rows.clear();
 CHECK(plan_selected_replay(no_objects,empty,plan,failure)&&plan.rows.empty()&&plan.processed==0);
 std::printf("PASS selected replay planner: %u checks\n",checks);
}
