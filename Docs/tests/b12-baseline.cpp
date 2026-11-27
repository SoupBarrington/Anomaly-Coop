#include "coop_loaded_compare.h"
#include "coop_capture_fields.h"
#include "coop_initial_scalars.h"
#include "coop_initial_pose.h"
#include "coop_selected_baseline.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace coop_world;
unsigned checks=0;
#define CHECK(x) do { ++checks;if(!(x)){std::printf("FAIL baseline %d: %s\n",__LINE__,#x);std::exit(1);} }while(0)
int main()
{
    const coop_world_wire::SnapshotCheckpoint checkpoint{{1,1,1},7,15};
    std::vector<SnapshotID> ids={
        {10,65535,9,ObjectDomain::CommonCreature,"dog_weak",true},
        {11,65535,4,ObjectDomain::CommonCreature,"stalker",true},
        {12,11,20,ObjectDomain::CommonItem,"medkit",true},
        {13,65535,21,ObjectDomain::Actor,"actor",true},
        {14,13,22,ObjectDomain::Personal,"medkit",true},
        {15,65535,23,ObjectDomain::CommonCreature,"dog_weak",false}};
    unsigned reads=0;
    auto reader=[&](const SnapshotID&,SelectedState& row) {
        ++reads;row.graph=1;row.node=10;
        if(row.section==1) {row.health=-1;row.dead=1;row.level_death=123;row.game_death=0x123456789abcdef0ull;row.pose[0]=row.pose[4]=row.pose[8]=1;row.pose[9]=12;}
        else {row.condition=.5f;row.uses=2;row.max_uses=3;}
        return true;
    };
    SelectedBaseline baseline;
    CHECK(build_selected_baseline(checkpoint,ids,reader,baseline));
    CHECK(reads==2 && baseline.rows.size()==2 && baseline.rows[0].life==9 && baseline.rows[1].parent_life==4);
    CHECK(baseline.rows[0].health==-1 && baseline.rows[1].uses==2);
    std::vector<uint8_t> bytes;CHECK(encode_selected_baseline(baseline,bytes));
    CHECK(bytes.size()==40+2*89);
    std::vector<CapturedFields> frozen(3);
    frozen[0].identity=ids[2]; frozen[1].identity=ids[0]; frozen[2].identity=ids[4];
    CHECK(write_selected_state(baseline.rows[1], frozen[0].bytes.data()));
    CHECK(write_selected_state(baseline.rows[0], frozen[1].bytes.data()));
    SelectedBaseline from_cut;
    CHECK(build_captured_baseline(checkpoint,ids,frozen,from_cut));
    std::vector<uint8_t> frozen_bytes;
    CHECK(encode_selected_baseline(from_cut,frozen_bytes) && frozen_bytes==bytes);
    auto refused=[&](std::vector<SnapshotID> saved,std::vector<CapturedFields> sampled) {
        CHECK(!build_captured_baseline(checkpoint,saved,sampled,from_cut));
        CHECK(encode_selected_baseline(from_cut,frozen_bytes) && frozen_bytes==bytes);
    };
    auto missing=frozen;missing.erase(missing.begin());refused(ids,missing);
    auto changed_ids=ids;changed_ids[0].online=false;refused(changed_ids,frozen);
    changed_ids=ids;changed_ids[0].local=71;refused(changed_ids,frozen);
    changed_ids=ids;changed_ids[0].life=71;refused(changed_ids,frozen);
    changed_ids=ids;changed_ids[2].parent=65535;refused(changed_ids,frozen);
    changed_ids=ids;changed_ids[1].life=71;refused(changed_ids,frozen);
    changed_ids=ids;changed_ids[0].section="dog_strong";refused(changed_ids,frozen);
    missing=frozen;missing.push_back(frozen[1]);refused(ids,missing);
    missing=frozen;missing[0].bytes[16]=1;refused(ids,missing);
    CHECK(build_captured_baseline(checkpoint,{}, {},from_cut) && from_cut.rows.empty());
    SelectedBaseline decoded;CHECK(decode_selected_baseline(bytes.data(),bytes.size(),decoded));
    CHECK(decoded.checkpoint==checkpoint && decoded.rows[1].parent_life==4);
    CHECK(decoded.rows[0].dead==1 && decoded.rows[0].level_death==123 && decoded.rows[0].game_death==0x123456789abcdef0ull);
    std::vector<uint8_t> again;CHECK(encode_selected_baseline(decoded,again) && again==bytes);
    for(size_t n=0;n<bytes.size();++n) {
        SelectedBaseline unchanged=baseline;
        CHECK(!decode_selected_baseline(bytes.data(),n,unchanged) && unchanged.rows.size()==2);
    }
    auto bad=bytes;bad[0]=0;CHECK(!decode_selected_baseline(bad.data(),bad.size(),decoded));
    bad=bytes;coop_world_wire::write32(bad.data()+36,65536);CHECK(!decode_selected_baseline(bad.data(),bad.size(),decoded));
    bad=bytes;bad[40+17]=0;CHECK(!decode_selected_baseline(bad.data(),bad.size(),decoded));
    bad=bytes;selected_put_float(bad.data()+40+20,std::numeric_limits<float>::infinity());CHECK(!decode_selected_baseline(bad.data(),bad.size(),decoded));
    bad=bytes;coop_world_wire::write32(bad.data()+40+89,9);CHECK(!decode_selected_baseline(bad.data(),bad.size(),decoded));
    bad=bytes;bad[3]='1';CHECK(!decode_selected_baseline(bad.data(),bad.size(),decoded));
    bad=bytes;bad[40+76]=2;CHECK(!decode_selected_baseline(bad.data(),bad.size(),decoded));
    bad=bytes;bad[40+76]=0;CHECK(!decode_selected_baseline(bad.data(),bad.size(),decoded));
    bad=bytes;coop_world_wire::write32(bad.data()+40+77,0);CHECK(!decode_selected_baseline(bad.data(),bad.size(),decoded));
    bad=bytes;selected_put_float(bad.data()+40+20,.5f);CHECK(!decode_selected_baseline(bad.data(),bad.size(),decoded));
    bad=bytes;bad[40+89+76]=1;coop_world_wire::write32(bad.data()+40+89+77,1);CHECK(!decode_selected_baseline(bad.data(),bad.size(),decoded));
    SelectedState transition;transition.life=1;transition.section=1;transition.health=-.1f;
    CHECK(transition.valid()); // health alone must not fabricate completed death
    transition.game_death=1;CHECK(!transition.valid());
    auto broken=ids;broken[2].parent=99;CHECK(!build_selected_baseline(checkpoint,broken,reader,decoded));
    broken=ids;broken[1].online=false;CHECK(!build_selected_baseline(checkpoint,broken,reader,decoded));
    CHECK(!build_selected_baseline(checkpoint,ids,[](const SnapshotID&,SelectedState&){return false;},decoded));
    CHECK(!build_selected_baseline(checkpoint,ids,[](const SnapshotID&,SelectedState& r){++r.life;return true;},decoded));
    CHECK(!build_selected_baseline({},ids,reader,decoded));
    SelectedBaseline empty;CHECK(build_selected_baseline(checkpoint,{},reader,empty));
    CHECK(encode_selected_baseline(empty,again) && again.size()==40);
    CHECK(decode_selected_baseline(again.data(),again.size(),decoded) && decoded.rows.empty());
    SelectedState original;original.life=7;original.section=1;original.health=1;
    CHECK(compare_loaded_state(original,original)==0);
    auto changed=original;changed.health=.5f;CHECK(compare_loaded_state(original,changed)==LoadedHealth);
    changed=original;changed.node=9;CHECK(compare_loaded_state(original,changed)==LoadedNavigation);
    changed=original;changed.pose[9]=.001f;CHECK(compare_loaded_state(original,changed)==LoadedPose);
    changed=original;changed.life=8;CHECK(compare_loaded_state(original,changed)==LoadedIdentity);
    original.health=0;original.dead=1;original.level_death=20;original.game_death=30;
    changed=original;changed.level_death=40;CHECK(compare_loaded_state(original,changed)==LoadedLocalClock);
    changed=original;changed.game_death=40;CHECK(compare_loaded_state(original,changed)==LoadedGameClock);
    changed=original;changed.dead=0;changed.level_death=0;changed.game_death=0;
    CHECK(compare_loaded_state(original,changed)==(LoadedDeath|LoadedLocalClock|LoadedGameClock));
    original={};original.life=8;original.section=2;original.uses=2;original.max_uses=3;original.condition=1;
    changed=original;changed.uses=1;CHECK(compare_loaded_state(original,changed)==LoadedUses);
    changed=original;changed.max_uses=4;CHECK(compare_loaded_state(original,changed)==LoadedUses);
    changed=original;changed.condition=.5f;CHECK(compare_loaded_state(original,changed)==LoadedCondition);
    changed=original;changed.condition=std::numeric_limits<float>::quiet_NaN();
    CHECK(compare_loaded_state(original,changed)==(LoadedCondition|LoadedInvalid));
    SelectedBaseline initial;initial.checkpoint=checkpoint;
    SelectedState dog;dog.life=1;dog.section=1;dog.health=-1;dog.dead=1;dog.level_death=50;dog.game_death=100;
    SelectedState kit;kit.life=2;kit.section=2;kit.max_uses=3;kit.uses=1;kit.condition=.5f;
    initial.rows={dog,kit};
    InitialScalarPlan plan;
    auto restored=[&](const SelectedState& e,SelectedState& a){a=e;if(e.section==1){a.pose[9]=9;a.level_death=500;a.game_death=200;}else{a.uses=3;a.condition=1;}return true;};
    CHECK(prepare_initial_scalars(initial,checkpoint.scope,restored,plan) && plan.expected.size()==2);
    auto reject=[&](auto mutate){
        const auto saved=plan.expected;
        CHECK(!prepare_initial_scalars(initial,checkpoint.scope,[&](const SelectedState& e,SelectedState& a){a=e;return mutate(e,a);},plan));
        CHECK(plan.expected.size()==saved.size() && plan.expected[0].game_death==100 && plan.expected[1].uses==1);
    };
    reject([](const SelectedState& e,SelectedState&){return e.life!=2;});
    reject([](const SelectedState&,SelectedState& a){++a.life;return true;});
    reject([](const SelectedState&,SelectedState& a){++a.node;return true;});
    reject([](const SelectedState& e,SelectedState& a){if(e.section==1)a.health=std::numeric_limits<float>::quiet_NaN();return true;});
    reject([](const SelectedState& e,SelectedState& a){if(e.section==1){a.dead=0;a.level_death=0;a.game_death=0;}return true;});
    reject([](const SelectedState& e,SelectedState& a){if(e.section==2)a.max_uses=4;return true;});
    CHECK(!prepare_initial_scalars(initial,Scope{2,1,1},restored,plan));
    initial.rows[1].uses=4;CHECK(!prepare_initial_scalars(initial,checkpoint.scope,restored,plan));initial.rows[1]=kit;
    initial.rows[1].condition=-.1f;CHECK(!prepare_initial_scalars(initial,checkpoint.scope,restored,plan));initial.rows[1]=kit;
    initial.rows[1].condition=1.1f;CHECK(!prepare_initial_scalars(initial,checkpoint.scope,restored,plan));initial.rows[1]=kit;
    initial.rows[1].life=1;CHECK(!prepare_initial_scalars(initial,checkpoint.scope,restored,plan));initial.rows[1]=kit;
    auto local=dog;local.level_death=999;local.pose[9]=12;CHECK(initial_scalars_match(dog,local));
    local.game_death++;CHECK(!initial_scalars_match(dog,local));
    CHECK(!initial_scalars_match(kit,original));
    initial.rows.clear();CHECK(prepare_initial_scalars(initial,checkpoint.scope,restored,plan) && plan.expected.empty());
    std::array<float,12> rigid{{1,0,0,0,1,0,0,0,1,10,20,30}};
    CHECK(initial_pose_rigid(rigid));CHECK(initial_pose_matches(rigid,rigid));
    auto pose_bad=rigid;pose_bad[0]=0;CHECK(!initial_pose_rigid(pose_bad));
    pose_bad=rigid;pose_bad[0]=-1;CHECK(!initial_pose_rigid(pose_bad));
    pose_bad=rigid;pose_bad[1]=.1f;CHECK(!initial_pose_rigid(pose_bad));
    pose_bad=rigid;pose_bad[0]=2;CHECK(!initial_pose_rigid(pose_bad));
    pose_bad=rigid;pose_bad[10]=std::numeric_limits<float>::infinity();CHECK(!initial_pose_rigid(pose_bad));
    pose_bad=rigid;pose_bad[2]=std::numeric_limits<float>::max();CHECK(!initial_pose_rigid(pose_bad));
    pose_bad=rigid;pose_bad[9]+=.001f;CHECK(initial_pose_matches(rigid,pose_bad));
    pose_bad[9]+=.01f;CHECK(!initial_pose_matches(rigid,pose_bad));
    pose_bad=rigid;pose_bad[0]=0;pose_bad[2]=-1;pose_bad[6]=1;pose_bad[8]=0;
    CHECK(initial_pose_rigid(pose_bad));CHECK(!initial_pose_matches(rigid,pose_bad));
    initial.rows={dog,kit};
    CHECK(prepare_initial_scalars(initial,checkpoint.scope,[](const SelectedState& e,SelectedState& a){a=e;if(e.section==1)a.health=-.2f;return true;},plan));
    initial.rows[0].dead=0;initial.rows[0].health=.25f;initial.rows[0].level_death=0;initial.rows[0].game_death=0;
    auto live_read=[](const SelectedState& e,SelectedState& a){a=e;if(e.section==1)a.health=.8f;return true;};
    CHECK(prepare_initial_scalars(initial,checkpoint.scope,live_read,plan));
    initial.rows[0].health=0;CHECK(!prepare_initial_scalars(initial,checkpoint.scope,live_read,plan));
    initial.rows[0].health=-.1f;CHECK(!prepare_initial_scalars(initial,checkpoint.scope,live_read,plan));
    initial.rows[0].health=.25f;
    CHECK(!prepare_initial_scalars(initial,checkpoint.scope,[](const SelectedState& e,SelectedState& a){a=e;if(e.section==1)a.health=0;return true;},plan));
    CHECK(!prepare_initial_scalars(initial,checkpoint.scope,[](const SelectedState& e,SelectedState& a){a=e;if(e.section==1){a.health=-1;a.dead=1;a.level_death=20;}return true;},plan));
    std::printf("PASS selected baseline: %u checks\n",checks);
}
