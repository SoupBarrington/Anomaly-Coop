#include "coop_parent_plan.h"
#include <cstdio>
#include <cstdlib>
using namespace coop_world;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL parent plan %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
int main(){
 std::vector<SnapshotID> catalog={{5,65535,100,ObjectDomain::CommonItem,"medkit",true},
 {6,65535,200,ObjectDomain::CommonCreature,"sim_default_stalker",true},
 {7,65535,300,ObjectDomain::Actor,"actor",true},
 {8,7,400,ObjectDomain::Personal,"medkit",true}};
 SelectedState kit;kit.life=100;kit.section=2;kit.uses=2;kit.max_uses=3;kit.condition=.7f;kit.pose[0]=kit.pose[4]=kit.pose[8]=1;kit.pose[9]=10;
 JournalRecord event{10,JournalKind::RegistryParent,100,200,{1,2}};ParentTransitionPlan plan;ParentPlanError error;
 bool ready=true;auto owner=[&](uint32_t life){return ready&&life==200;};
 auto run=[&](const std::vector<SnapshotID>& ids,const SelectedState& state,const JournalRecord& record,const std::array<float,12>* pose=nullptr){return plan_common_medkit_parent(ids,state,record,pose,owner,plan,error);};
 CHECK(run(catalog,kit,event));CHECK(plan.before_parent==0&&plan.after_parent==200&&plan.state.pose==decltype(kit.pose){});
 CHECK(plan.state.uses==2&&plan.state.condition==.7f&&plan.catalog[0].parent==6&&catalog[0].parent==65535);
 auto attached=plan;auto rootpose=kit.pose;rootpose[9]=20;event.sequence=11;event.parent_life=0;
 CHECK(!run(attached.catalog,attached.state,event)&&error==ParentPlanError::MissingRootPose);
 CHECK(run(attached.catalog,attached.state,event,&rootpose));CHECK(plan.state.pose[9]==20&&plan.catalog[0].parent==65535&&plan.before_parent==200&&plan.after_parent==0);
 auto sentinel=plan;sentinel.sequence=999;plan=sentinel;event={12,JournalKind::RegistryParent,100,200,{1,2}};
 auto reject=[&](const std::vector<SnapshotID>& ids,const SelectedState& state,const JournalRecord& record,ParentPlanError expected){CHECK(!run(ids,state,record));CHECK(error==expected&&plan.sequence==999&&plan.state.pose[9]==20);};
 ready=false;reject(catalog,kit,event,ParentPlanError::OwnerUnavailable);ready=true;
 auto bad=event;bad.parent_life=300;reject(catalog,kit,bad,ParentPlanError::UnsupportedDomain);
 bad.parent_life=400;reject(catalog,kit,bad,ParentPlanError::UnsupportedDomain);
 bad.parent_life=900;reject(catalog,kit,bad,ParentPlanError::UnknownLife);
 bad.parent_life=100;reject(catalog,kit,bad,ParentPlanError::InvalidInput);
 bad.parent_life=0;reject(catalog,kit,bad,ParentPlanError::NoChange);
 for(auto payload:{std::vector<uint8_t>{},std::vector<uint8_t>{1},std::vector<uint8_t>{1,1},std::vector<uint8_t>{2,2},std::vector<uint8_t>{1,2,0}}){bad=event;bad.payload=payload;reject(catalog,kit,bad,ParentPlanError::BadPayload);}
 bad=event;bad.sequence=0;reject(catalog,kit,bad,ParentPlanError::InvalidInput);
 bad=event;bad.kind=JournalKind::Parent;reject(catalog,kit,bad,ParentPlanError::InvalidInput);
 auto ids=catalog;ids[1].online=false;reject(ids,kit,event,ParentPlanError::UnsupportedDomain);
 ids=catalog;ids[0].online=false;reject(ids,kit,event,ParentPlanError::UnsupportedDomain);
 ids=catalog;ids[0].section="device_pda";reject(ids,kit,event,ParentPlanError::UnsupportedDomain);
 ids=catalog;ids[1].parent=5;reject(ids,kit,event,ParentPlanError::InvalidTree); // new owner is a descendant
 auto mismatch=kit;mismatch.parent_life=200;mismatch.pose={};reject(catalog,mismatch,event,ParentPlanError::InvalidInput);
 mismatch=kit;mismatch.life=999;bad=event;bad.life=999;reject(catalog,mismatch,bad,ParentPlanError::UnknownLife);
 // Changed local IDs do not affect host-life references in the plan.
 ids=catalog;ids[0].local=50;ids[1].local=60;CHECK(run(ids,kit,event));CHECK(plan.after_parent==200&&plan.catalog[0].parent==60);
 auto invalidpose=rootpose;invalidpose[0]=0;event.parent_life=0;CHECK(!run(attached.catalog,attached.state,event,&invalidpose)&&error==ParentPlanError::MissingRootPose);
 CHECK(run(attached.catalog,attached.state,event,&rootpose));CHECK(plan.state.graph==kit.graph&&plan.state.node==kit.node);
 std::printf("PASS common medkit parent plan: %u checks\n",checks);
}
