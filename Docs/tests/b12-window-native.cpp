#include "coop_journal_window.h"
#include "coop_stalker_vitals.h"
using u8=uint8_t;
#include <cstdio>
#include <cstdlib>
using namespace coop_world;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL native window %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
template<class... Args>void Msg(const char*,Args...){}
Journal authority_journal(JournalLimits{3,128,32,1});
JournalWindowCursor window_cursor;
bool selected_bundle_valid=true,journal_failed=false;
void* journal_registry=(void*)1;
struct Bundle{coop_world_wire::SnapshotCheckpoint cp;const auto& checkpoint()const{return cp;}}selected_bundle;
void coop_world_capture_parents(){}
std::vector<StalkerVitals> snapshot_stalkers;
bool publish_inventory_contents(bool snapshot){return snapshot && window_cursor.active();}
bool publish_ground_poses(bool snapshot){return snapshot && window_cursor.active();}
void mark_journal_failure(const char*,unsigned){journal_failed=true;}
#include "b12-window-native.h"
int main(){
 Scope scope{1,2,3};selected_bundle.cp={scope,1,0};CHECK(authority_journal.begin(scope));
 CHECK(coop_world_window_ok());CHECK(!coop_world_window_changed());CHECK(coop_world_window_begin(scope));CHECK(!coop_world_window_begin(scope));
 auto append=[&](){CHECK(authority_journal.append(scope,JournalKind::State,1,0,{1,1,2})==JournalResult::Ok);};
 append();CHECK(coop_world_window_changed());std::vector<uint8_t> bytes;uint64_t after=999,head=999;
 auto wrong=selected_bundle.cp;wrong.snapshot_id++;CHECK(!coop_world_export_window(wrong,bytes,after,head)&&head==999);
 CHECK(coop_world_export_window(selected_bundle.cp,bytes,after,head)&&after==0&&head==1);
 coop_world_wire::JournalWindow window;CHECK(coop_world_wire::decode_journal_window(bytes.data(),bytes.size(),selected_bundle.cp,0,window));
 CHECK(!coop_world_window_ack(selected_bundle.cp,0,1));CHECK(coop_world_window_sent(selected_bundle.cp,0,1));
 CHECK(!coop_world_window_ack(wrong,0,1));CHECK(coop_world_window_ack(selected_bundle.cp,0,1));CHECK(!coop_world_window_changed());
 append();CHECK(coop_world_export_window(selected_bundle.cp,bytes,after,head)&&after==1&&head==2);
 CHECK(coop_world_window_sent(selected_bundle.cp,1,2));CHECK(coop_world_window_ack(selected_bundle.cp,1,2));
 CHECK(window_cursor.checkpoint().base_sequence==0&&window_cursor.applied()==2);
 journal_failed=true;CHECK(!coop_world_window_ok());CHECK(!coop_world_window_sent(selected_bundle.cp,1,2));CHECK(!coop_world_window_ack(selected_bundle.cp,1,2));
 CHECK(!coop_world_export_window(selected_bundle.cp,bytes,after,head));journal_failed=false;
 append();append();append();append();CHECK(!coop_world_window_ok());CHECK(!coop_world_export_window(selected_bundle.cp,bytes,after,head));
 coop_world_window_release();CHECK(!window_cursor.active()&&coop_world_window_ok());coop_world_window_release();
 selected_bundle.cp={scope,2,authority_journal.sequence()};selected_bundle_valid=false;CHECK(!coop_world_window_begin(scope));selected_bundle_valid=true;
 journal_registry=nullptr;CHECK(!coop_world_window_begin(scope));journal_registry=(void*)1;
 CHECK(!coop_world_window_begin({9,2,3}));CHECK(coop_world_window_begin(scope));coop_world_window_release();
 StalkerVitals cut;cut.life=99;cut.health=.57f;snapshot_stalkers={cut};
 selected_bundle.cp={scope,3,authority_journal.sequence()};
 CHECK(coop_world_window_begin(scope) && snapshot_stalkers.empty());
 CHECK(coop_world_export_window(selected_bundle.cp,bytes,after,head)&&after==selected_bundle.cp.base_sequence&&head==after+1);
 CHECK(coop_world_wire::decode_journal_window(bytes.data(),bytes.size(),selected_bundle.cp,after,window));
 CHECK(window.records[0].kind==JournalKind::StalkerVitals && window.records[0].life==99);
 coop_world_window_release();
 std::printf("PASS native window session bridge: %u checks\n",checks);
}
