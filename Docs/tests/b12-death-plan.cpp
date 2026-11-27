#include "coop_selected_replay.h"
#include "coop_journal_window.h"
#include <cstdio>
#include <cstdlib>
using namespace coop_world;
using namespace coop_world_wire;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL death plan %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
std::vector<uint8_t> death(float health=-1,uint32_t local=50,uint64_t game=60){
 std::vector<uint8_t> p(18);p[0]=1;p[1]=5;selected_put_float(p.data()+2,health);write32(p.data()+6,local);put(p.data()+10,game,8);return p;
}
std::vector<uint8_t> health(float value){std::vector<uint8_t> p(6);p[0]=1;p[1]=2;selected_put_float(p.data()+2,value);return p;}
std::vector<uint8_t> pose(float x){std::vector<uint8_t> p(51);p[0]=1;p[1]=3;p[2]=1;for(unsigned i=0;i<12;++i)selected_put_float(p.data()+3+i*4,(i==0||i==4||i==8)?1.f:i==9?x:0.f);return p;}
int main(){
 SelectedBaseline base;base.checkpoint={{1,2,3},4,100};SelectedState dog;dog.life=10;dog.section=1;dog.health=1;dog.pose[0]=dog.pose[4]=dog.pose[8]=1;
 auto other=dog;other.life=20;base.rows={dog,other};
 JournalWindow window{base.checkpoint,100,105,{{101,JournalKind::State,10,0,health(-.3f)},
 {102,JournalKind::State,10,0,pose(7)},{103,JournalKind::State,20,0,death(-2,51,61)},
 {104,JournalKind::State,10,0,death()},{105,JournalKind::State,10,0,pose(9)}}};
 SelectedReplayPlan plan;SelectedReplayFailure failure;
 auto run=[&](const SelectedBaseline& b,const JournalWindow& w){return plan_selected_records(b,w,w.after,plan,failure,SelectedReplayPolicy::PlanDogDeath);};
 CHECK(!plan_selected_records(base,window,100,plan,failure));CHECK(failure.error==SelectedReplayError::LifecycleChange);
 CHECK(run(base,window));CHECK(plan.deaths.size()==2&&plan.death==2&&plan.processed==5&&plan.changed==2);
 {
     auto credited=window;
     const std::string killer(32,'b');
     auto& payload=credited.records[2].payload;
     payload.insert(payload.end(),killer.begin(),killer.end());
     CHECK(run(base,credited) && plan.deaths.front().killer==killer);
     payload.back()='z'; CHECK(!run(base,credited));
     payload.pop_back(); CHECK(!run(base,credited));
     CHECK(run(base,window) && plan.deaths.front().killer.empty());
 }
 CHECK(plan.deaths[0].life==20&&plan.deaths[0].sequence==103&&plan.deaths[1].life==10&&plan.deaths[1].sequence==104);
 CHECK(plan.deaths[1].at_death.pose[9]==7&&plan.rows[0].pose[9]==9&&plan.rows[0].dead==1);
 CHECK(plan.deaths[1].at_death.health==-1&&plan.deaths[1].at_death.level_death==50&&plan.deaths[1].at_death.game_death==60);
 CHECK(base.rows[0].dead==0&&base.rows[0].health==1&&plan.checkpoint==base.checkpoint);
 // Publish no transition list or final state if a later event is unsupported.
 auto sentinel=plan;sentinel.head=999;plan=sentinel;
 auto reject=[&](JournalWindow w,SelectedReplayError error){CHECK(!run(base,w));CHECK(failure.error==error);CHECK(plan.head==999&&plan.deaths.size()==2&&plan.deaths[1].sequence==104);};
 auto bad=window;bad.records.back().kind=JournalKind::Destroy;reject(bad,SelectedReplayError::UnsupportedKind);
 bad=window;bad.records.back().life=99;reject(bad,SelectedReplayError::UnknownLife);
 for(size_t size=0;size<18;++size){bad=window;bad.records[3].payload.resize(size);reject(bad,SelectedReplayError::InvalidPayload);}
 bad=window;bad.records[3].payload.push_back(0);reject(bad,SelectedReplayError::InvalidPayload);
 for(float value:{1.f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){bad=window;bad.records[3].payload=death(value);reject(bad,SelectedReplayError::InvalidPayload);}
 bad=window;bad.records[3].payload=death(-1,0);reject(bad,SelectedReplayError::InvalidPayload);
 bad=window;bad.records.back().payload=health(.5f);reject(bad,SelectedReplayError::InvalidPayload); // no resurrection
 bad=window;bad.records[3].payload=health(-1);reject(bad,SelectedReplayError::UnstableLife); // unfinished death
 // Repeated completed-death identity yields only one action, including across windows.
 bad=window;bad.records.back().payload=death();CHECK(run(base,bad));CHECK(plan.deaths.size()==2);
 bad.records.back().payload=death(-1,52,60);plan=sentinel;reject(bad,SelectedReplayError::ConflictingDeath);
 bad.records.back().payload=death(-1,50,62);reject(bad,SelectedReplayError::ConflictingDeath);
 CHECK(run(base,window));SelectedBaseline accumulated;accumulated.checkpoint=plan.checkpoint;accumulated.rows=plan.rows;
 JournalWindow next{base.checkpoint,105,106,{{106,JournalKind::State,10,0,death()}}};
 CHECK(run(accumulated,next));CHECK(plan.deaths.empty()&&plan.rows[0].dead==1&&plan.head==106);
 next.records[0].payload=death(-1,51,60);plan=sentinel;CHECK(!run(accumulated,next)&&failure.error==SelectedReplayError::ConflictingDeath&&plan.head==999);
 next.records[0].payload=health(-2);CHECK(run(accumulated,next)&&plan.deaths.empty()&&plan.rows[0].health==-2);
 // CJR2 roundtrip keeps event order and death action identity.
 std::vector<uint8_t> bytes;JournalWindow decoded;CHECK(encode_journal_window(window,bytes));CHECK(decode_journal_window(bytes.data(),bytes.size(),base.checkpoint,100,decoded));
 CHECK(run(base,decoded)&&plan.deaths.size()==2&&plan.deaths[0].sequence==103&&plan.deaths[1].sequence==104);
 // Default entry point remains stable-only even with the same valid death payload.
 JournalRange first{base.checkpoint,window.head,window.records};plan=sentinel;
 CHECK(!plan_selected_replay(base,first,plan,failure)&&failure.error==SelectedReplayError::LifecycleChange&&plan.head==999);
 std::printf("PASS opt-in dog death transition plan: %u checks\n",checks);
}
