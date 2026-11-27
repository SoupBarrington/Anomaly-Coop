#include "coop_window_replay.h"
#include <cstdio>
#include <cstdlib>
using namespace coop_world;
using namespace coop_world_wire;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL replay window %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
int main(){
 SelectedBaseline baseline;baseline.checkpoint={{1,2,3},4,10};
 SelectedState kit;kit.life=1;kit.section=2;kit.uses=kit.max_uses=3;kit.condition=1;kit.pose[0]=kit.pose[4]=kit.pose[8]=1;
 baseline.rows={kit};const auto cp=baseline.checkpoint;
 JournalWindow first{cp,10,11,{{11,JournalKind::State,1,0,{1,1,2}}}};
 std::vector<uint8_t> bytes;CHECK(encode_journal_window(first,bytes));
 JournalWindowReceiver rx;JournalWindow decoded;
 CHECK(rx.begin(cp,10,bytes.size(),checksum(bytes.data(),bytes.size())));
 for(size_t n=0;n<bytes.size();++n){CHECK(rx.append(n,bytes.data()+n,1));CHECK(rx.append(n,bytes.data()+n,1));}
 CHECK(rx.finish(decoded)&&rx.complete()&&decoded.after==10&&decoded.head==11);
 CHECK(!rx.finish(decoded)&&rx.failed()&&!rx.complete());rx.clear();
 for(size_t n=0;n<bytes.size();++n){
     CHECK(rx.begin(cp,10,bytes.size(),checksum(bytes.data(),bytes.size())));
     if(n)CHECK(rx.append(0,bytes.data(),n));
     decoded.head=999;CHECK(!rx.finish(decoded)&&decoded.head==999&&rx.failed());
     CHECK(!rx.append(n,bytes.data()+n,1));CHECK(!rx.begin(cp,10,bytes.size(),0));rx.clear();
 }
 CHECK(!rx.begin(cp,9,bytes.size(),0));rx.clear();CHECK(!rx.begin(cp,10,journal_window_limit+1,0));rx.clear();
 CHECK(!rx.begin(cp,10,55,0));rx.clear();CHECK(!rx.append(0,bytes.data(),1));rx.clear();
 CHECK(rx.begin(cp,10,bytes.size(),0));CHECK(!rx.append(1,bytes.data(),1));rx.clear();
 CHECK(rx.begin(cp,10,bytes.size(),0));CHECK(!rx.append(0,nullptr,1));rx.clear();
 CHECK(rx.begin(cp,10,bytes.size(),0));CHECK(!rx.append(0,bytes.data(),4097));rx.clear();
 CHECK(rx.begin(cp,10,bytes.size(),0));CHECK(!rx.append(0,bytes.data(),0));rx.clear();
 CHECK(rx.begin(cp,10,bytes.size(),0));CHECK(rx.append(0,bytes.data(),10));CHECK(!rx.append(5,bytes.data()+5,10));rx.clear();
 auto bad=bytes;bad[0]^=1;
 CHECK(rx.begin(cp,10,bytes.size(),0));CHECK(rx.append(0,bytes.data(),10));CHECK(!rx.append(0,bad.data(),10));rx.clear();
 CHECK(rx.begin(cp,10,bytes.size(),0));CHECK(rx.append(0,bytes.data(),bytes.size()));CHECK(!rx.finish(decoded));rx.clear();
 CHECK(rx.begin(cp,11,bytes.size(),checksum(bytes.data(),bytes.size())));CHECK(rx.append(0,bytes.data(),bytes.size()));CHECK(!rx.finish(decoded));rx.clear();
 // A valid later window may not reset previously changed values to the CSB2 baseline.
 SelectedWindowReplay state;CHECK(state.begin(baseline));CHECK(!state.begin(baseline));
 unsigned writes=0;SelectedReplayPlan target;SelectedReplayFailure failure;
 auto write=[&](const SelectedReplayPlan& plan){++writes;target=plan;return true;};
 CHECK(state.apply(first,write,failure));CHECK(writes==1&&state.applied()==11&&state.state().rows[0].uses==2&&state.state().checkpoint==cp);
 std::vector<uint8_t> condition{1,4,0,0,0,0};float value=.5f;std::memcpy(condition.data()+2,&value,4);
 JournalWindow second{cp,11,12,{{12,JournalKind::State,1,0,condition}}};
 CHECK(state.apply(second,write,failure));CHECK(target.rows[0].uses==2&&target.rows[0].condition==.5f&&target.changed==1&&target.head==12);
 CHECK(state.state().checkpoint==cp&&state.applied()==12&&baseline.rows[0].uses==3);
 // Stale window rejected before writer, terminal until explicit reset.
 CHECK(!state.apply(first,write,failure));CHECK(writes==2&&state.failed()&&state.applied()==12&&state.state().rows[0].condition==.5f);
 JournalWindow third{cp,12,13,{{13,JournalKind::State,1,0,{1,1,1}}}};
 CHECK(!state.apply(third,write,failure)&&writes==2);state.clear();CHECK(!state.active()&&!state.failed()&&state.applied()==0&&state.state().rows.empty());
 CHECK(state.begin(baseline));CHECK(!state.apply(second,write,failure)&&writes==2); // gap
 state.clear();CHECK(state.begin(baseline));auto wrong=first;++wrong.checkpoint.snapshot_id;
 CHECK(!state.apply(wrong,write,failure)&&failure.error==SelectedReplayError::WrongCheckpoint&&writes==2);
 // Failure after engine writes cannot advance the confirmed target or permit retry.
 state.clear();CHECK(state.begin(baseline));CHECK(!state.apply(first,[&](const SelectedReplayPlan&){++writes;return false;},failure));
 CHECK(failure.error==SelectedReplayError::WriterFailed&&state.failed()&&state.applied()==10&&state.state().rows[0].uses==3);
 CHECK(!state.apply(first,write,failure)&&writes==3);
 state.clear();auto invalid=baseline;invalid.rows[0].uses=4;CHECK(!state.begin(invalid)&&state.failed());
 state.clear();CHECK(state.begin(baseline));wrong=first;wrong.records[0].kind=JournalKind::Destroy;
 CHECK(!state.apply(wrong,write,failure)&&failure.error==SelectedReplayError::UnsupportedKind&&writes==3);
 // End-to-end multiple windows: actual Journal -> cursor -> wire chunks -> replay -> applied ACK.
 Journal journal;CHECK(journal.begin(cp.scope));for(unsigned n=0;n<10;++n)CHECK(journal.append(cp.scope,JournalKind::State,1,0,{1,1,3})==JournalResult::Ok);
 JournalWindowCursor cursor;CHECK(cursor.begin(journal,cp));state.clear();CHECK(state.begin(baseline));
 for(unsigned n=0;n<12;++n){
     CHECK(journal.append(cp.scope,JournalKind::State,1,0,{1,1,uint8_t(n%4)})==JournalResult::Ok);
     JournalWindow window;CHECK(cursor.capture(journal,window));CHECK(encode_journal_window(window,bytes));rx.clear();
     CHECK(rx.begin(cp,state.applied(),bytes.size(),checksum(bytes.data(),bytes.size())));
     for(size_t offset=0;offset<bytes.size();offset+=7){const auto size=(std::min)(size_t(7),bytes.size()-offset);CHECK(rx.append(offset,bytes.data()+offset,size));}
     CHECK(rx.finish(decoded));CHECK(cursor.sent(journal,cp,window.after,window.head));
     const auto before=state.applied();CHECK(cursor.applied()==before);CHECK(state.apply(decoded,write,failure));
     CHECK(cursor.applied()==before);CHECK(cursor.acknowledge(journal,cp,window.after,window.head));
     CHECK(cursor.applied()==state.applied()&&state.state().rows[0].uses==n%4&&state.state().checkpoint==cp);
 }
 cursor.release(journal);
 // Classified registrations cross window boundaries, but an engine failure
 // must leave both lifetime metadata and the ACK head at the previous window.
 SelectedBaseline newborn;newborn.checkpoint=cp;
 ClassifiedWindowReplay classified;CHECK(classified.begin(newborn,{}));
 JournalWindow registration{cp,10,11,{{11,JournalKind::RegistryAdd,1,0,{1,2}}}};
 unsigned created=0;
 auto importer=[&](const RootSpawnReplayPlan& plan){created+=unsigned(plan.spawns.size());return true;};
 CHECK(classified.apply(registration,importer,failure)&&classified.pending()==1&&classified.applied()==11&&created==0);
 SelectedSpawnBundle spawn;spawn.descriptor.host_id=50;spawn.descriptor.domain=ObjectDomain::CommonItem;spawn.descriptor.state=kit;spawn.native={1,0};
 ClassifiedReady ready;ready.domain=spawn.descriptor.domain;ready.state=kit;CHECK(encode_spawn_bundle(spawn,ready.spawn_bundle));
 std::vector<uint8_t> completion;CHECK(encode_classified_ready(ready,completion));
 JournalWindow birth{cp,11,12,{{12,JournalKind::SelectedReady,1,0,completion}}};
 auto failed_import=classified;
 CHECK(!failed_import.apply(birth,[](const RootSpawnReplayPlan&){return false;},failure));
 CHECK(failed_import.failed()&&failure.error==SelectedReplayError::WriterFailed&&failed_import.applied()==11&&failed_import.pending()==1&&failed_import.state().rows.empty());
 CHECK(!failed_import.apply(birth,importer,failure)&&created==0);
 CHECK(classified.apply(birth,importer,failure)&&created==1&&classified.applied()==12&&classified.pending()==0&&classified.state().rows.size()==1);
 CHECK(!classified.apply(birth,importer,failure)&&created==1);
 classified.clear();CHECK(!classified.active()&&classified.pending()==0&&classified.applied()==0);
 CHECK(!classified.begin(baseline,{})&&classified.failed());classified.clear();
 CHECK(classified.begin(baseline,{{50,65535,1,ObjectDomain::CommonItem,"medkit",true}}));
 CHECK(classified.apply(first,importer,failure)&&classified.state().rows[0].uses==2&&created==1);
 ClassifiedWindowReplay collision;
 CHECK(collision.begin(newborn,{{50,65535,200,ObjectDomain::CommonCreature,"stalker",true}}));
 CHECK(collision.apply(registration,importer,failure));
 CHECK(!collision.apply(birth,importer,failure)&&created==1&&collision.applied()==11&&collision.pending()==1);
 CHECK(failure.error==SelectedReplayError::LifecycleChange);
 ClassifiedWindowReplay wrong_parent;
 CHECK(!wrong_parent.begin(baseline,{{50,60,1,ObjectDomain::CommonItem,"medkit",true},{60,65535,200,ObjectDomain::CommonCreature,"stalker",true}}));
 ClassifiedWindowReplay removal;CHECK(removal.begin(baseline,{{50,65535,1,ObjectDomain::CommonItem,"medkit",true}}));
 JournalWindow erase{cp,10,11,{{11,JournalKind::RegistryRemove,1,0,{1,2}}}};
 CHECK(removal.prepare(erase,[](const RootSpawnReplayPlan& plan){return plan.removed_roots.size()==1&&plan.selected.rows.empty();},failure));
 CHECK(removal.applying()&&removal.applied()==10&&removal.state().rows.size()==1);
 CHECK(removal.commit()&&removal.applied()==11&&removal.state().rows.empty()&&!removal.applying());
 CHECK(!removal.commit());
 removal.clear();CHECK(removal.begin(baseline,{{50,65535,1,ObjectDomain::CommonItem,"medkit",true}}));
 CHECK(!removal.apply(erase,[](const RootSpawnReplayPlan&){return true;},failure)&&removal.applied()==10&&removal.failed());
 // The same numeric target ID can identify a different life after reuse.
 // Verify the catalog before invoking the native writer or advancing the ACK.
 auto dog_spawn=spawn;dog_spawn.descriptor.domain=ObjectDomain::CommonCreature;
 auto& dog_state=dog_spawn.descriptor.state;dog_state.section=1;dog_state.health=1;
 dog_state.uses=dog_state.max_uses=0;dog_state.condition=0;dog_spawn.navigation_lives={{uint16_t(42),900u}};
 ClassifiedReady dog_ready;dog_ready.domain=dog_spawn.descriptor.domain;dog_ready.state=dog_state;
 CHECK(encode_spawn_bundle(dog_spawn,dog_ready.spawn_bundle));
 auto dog_birth=birth;CHECK(encode_classified_ready(dog_ready,dog_birth.records[0].payload));
 auto dog_add=registration;dog_add.records[0].payload={1,1};
 for(unsigned variant=0;variant<3;++variant){
     SnapshotID terrain{42,65535,variant==1?901u:900u,variant==2?ObjectDomain::OtherMap:ObjectDomain::CommonOther,"smart_terrain",false};
     ClassifiedWindowReplay replica;CHECK(replica.begin(newborn,{terrain}));
     CHECK(replica.apply(dog_add,importer,failure));
     const unsigned before=created;
     CHECK(replica.apply(dog_birth,importer,failure)==(variant==0));
     CHECK(created==before+(variant==0) && replica.applied()==(variant==0?12:11));
     if(variant==0) {
         auto repeat=dog_birth;repeat.after=12;repeat.head=13;repeat.records[0].sequence=13;
         CHECK(replica.apply(repeat,[](const RootSpawnReplayPlan& plan){return plan.repeated.size()==1&&plan.repeated[0].navigation_lives.at(42)==900;},failure));
     }
 }
 auto attached=spawn;attached.descriptor.state.parent_life=200;attached.descriptor.state.pose={};
 auto attached_ready=ready;attached_ready.state=attached.descriptor.state;
 CHECK(encode_spawn_bundle(attached,attached_ready.spawn_bundle));
 auto attached_birth=birth;CHECK(encode_classified_ready(attached_ready,attached_birth.records[0].payload));
 for(unsigned variant=0;variant<6;++variant){
     SnapshotID owner{60,65535,200,variant==1?ObjectDomain::Actor:(variant==2 || variant==5)?ObjectDomain::CommonOther:ObjectDomain::CommonCreature,"stalker",variant!=3};
     if(variant==4)owner.life=201;
     bool supported=variant==0 || variant==5;
     ResolveStorageBox resolver=variant==5 ? +[](const Scope&,uint32_t life){return life==200;} : nullptr;
     ClassifiedWindowReplay replica;CHECK(replica.begin(newborn,{owner},resolver));
     CHECK(replica.apply(registration,importer,failure));
     unsigned calls=0;
     CHECK(replica.apply(attached_birth,[&](const RootSpawnReplayPlan& p){
         ++calls;return p.spawns.size()==1 && p.spawn_owners.at(200)==60 && p.selected.rows.at(0).parent_life==200;
     },failure)==supported);
     CHECK(calls==(supported?1u:0u) && replica.applied()==(supported?12:11));
     if(supported) {
         auto repeat=attached_birth;
         repeat.after=12;repeat.head=13;repeat.records[0].sequence=13;
         CHECK(replica.apply(repeat,[](const RootSpawnReplayPlan& p){
             return p.spawns.empty() && p.repeated.size()==1 && p.selected.rows.size()==1 &&
                 p.selected.rows[0].parent_life==200;
         },failure));
     }
 }
 // One wire window can contain a whole lifetime and reuse the host ID.
 // No intermediate native phase is an applied journal head.
 SnapshotID npc{60,65535,200,ObjectDomain::CommonCreature,"stalker",true};
 ParentEvent drop;drop.previous=npc.life;drop.state=kit;
 std::vector<uint8_t> drop_bytes;CHECK(encode_parent_event(drop,drop_bytes));
 const JournalRecord dropped{13,JournalKind::Parent,kit.life,0,drop_bytes};
 auto next_ready=ready;next_ready.state.life=2;
 auto next_bundle=spawn;next_bundle.descriptor.state=next_ready.state;
 CHECK(encode_spawn_bundle(next_bundle,next_ready.spawn_bundle));
 std::vector<uint8_t> next_bytes;CHECK(encode_classified_ready(next_ready,next_bytes));
 JournalWindow chain{cp,10,16,{registration.records[0],attached_birth.records[0],dropped,
     {14,JournalKind::RegistryRemove,1,0,{1,2}},
     {15,JournalKind::RegistryAdd,2,0,{1,2}},{16,JournalKind::SelectedReady,2,0,next_bytes}}};
 int completion_status=1;
 auto poll=[&](){return completion_status;};
 for(int outcome:{-1,0,1}) {
     OrderedWindowReplay ordered;CHECK(ordered.begin(newborn,{npc}));
     std::string trace;bool pending_removal=false;
     auto native=[&](const RootSpawnReplayPlan& plan) {
         if(!plan.spawns.empty())trace+=plan.spawns[0].descriptor.state.life==1?'A':'B';
         if(!plan.selected.parents.empty())trace+='P';
         if(!plan.removed_roots.empty()){trace+='D';pending_removal=true;}
         return true;
     };
     CHECK(ordered.prepare(chain,native,failure)&&ordered.phase_count()==4&&trace=="A");
     CHECK(ordered.advance(native,[&]{return pending_removal?0:1;},failure)==0);
     CHECK(trace=="APD"&&ordered.applied()==10&&ordered.state().rows.empty()&&ordered.applying());
     completion_status=0;
     CHECK(ordered.advance(native,poll,failure)==0&&trace=="APD");
     if(outcome==0){
         ordered.clear();CHECK(!ordered.active()&&!ordered.applying()&&ordered.begin(newborn,{npc}));
     } else if(outcome<0) {
         completion_status=-1;
         CHECK(ordered.advance(native,poll,failure)==-1&&trace=="APD"&&ordered.applied()==10);
         CHECK(failure.sequence==15&&!ordered.prepare(chain,native,failure));
     } else {
         completion_status=1;
         CHECK(ordered.advance(native,poll,failure)==1&&trace=="APDB");
         CHECK(ordered.applied()==16&&ordered.state().rows.size()==1&&ordered.state().rows[0].life==2);
         CHECK(!ordered.applying()&&!ordered.prepare(chain,native,failure)&&trace=="APDB");
     }
 }
 OrderedWindowReplay malformed;CHECK(malformed.begin(newborn,{npc}));
 auto wrong_owner=chain;drop.previous=201;CHECK(encode_parent_event(drop,wrong_owner.records[2].payload));
 unsigned attempts=0;auto writer=[&](const RootSpawnReplayPlan&){++attempts;return true;};
 CHECK(!malformed.prepare(wrong_owner,writer,failure)&&attempts==0&&failure.sequence==13&&malformed.applied()==10);
 malformed.clear();CHECK(malformed.begin(newborn,{npc}));
 CHECK(malformed.prepare(chain,writer,failure)&&attempts==1);
 CHECK(malformed.advance([](const RootSpawnReplayPlan&){return false;},poll,failure)<0);
 CHECK(failure.error==SelectedReplayError::WriterFailed&&failure.sequence==13&&malformed.applied()==10&&malformed.state().rows.empty());
 ParentEvent pickup;pickup.state=attached.descriptor.state;
 std::vector<uint8_t> pickup_bytes;CHECK(encode_parent_event(pickup,pickup_bytes));
 JournalWindow ground_pickup{cp,10,13,{registration.records[0],birth.records[0],{13,JournalKind::Parent,1,200,pickup_bytes}}};
 OrderedWindowReplay pickup_replay;CHECK(pickup_replay.begin(newborn,{npc}));
 CHECK(pickup_replay.prepare(ground_pickup,writer,failure)&&pickup_replay.phase_count()==2);
 CHECK(pickup_replay.advance(writer,poll,failure)==1&&pickup_replay.state().rows.at(0).parent_life==200);
 OrderedWindowReplay ground_erase;CHECK(ground_erase.begin(newborn,{}));
 auto short_life=ground_pickup;short_life.records.back()={13,JournalKind::RegistryRemove,1,0,{1,2}};
 CHECK(ground_erase.prepare(short_life,writer,failure)&&ground_erase.phase_count()==2);
 CHECK(ground_erase.advance(writer,poll,failure)==1&&ground_erase.applied()==13&&ground_erase.state().rows.empty());
 auto owned_erase=short_life;owned_erase.records[1]=attached_birth.records[0];owned_erase.records[2].parent_life=200;
 CHECK(encode_journal_window(owned_erase,bytes)&&decode_journal_window(bytes.data(),bytes.size(),cp,10,decoded));
 for(const uint32_t owner:{0u,201u,200u}){
     OrderedWindowReplay owned;CHECK(owned.begin(newborn,{npc}));auto event=decoded;event.records[2].parent_life=owner;
     unsigned native_count=0;bool queued=false;
     auto remove=[&](const RootSpawnReplayPlan& plan){++native_count;
         if(!plan.removed_roots.empty()){queued=true;CHECK(plan.removed_roots.at(0).parent_life==200);}
         return true;};
     CHECK(owned.prepare(event,remove,failure)==(owner==200));
     if(owner!=200){CHECK(!native_count&&owned.applied()==10&&failure.sequence==13);continue;}
     CHECK(owned.advance(remove,[&]{return queued?0:1;},failure)==0&&queued&&owned.applied()==10);
     CHECK(owned.advance(remove,poll,failure)==1&&owned.applied()==13&&owned.state().rows.empty()&&native_count==2);
 }
 // The host actor owns a private life between two materializations.
 const SnapshotID host_actor{0,65535,300,ObjectDomain::Actor,"actor",true};
 const SnapshotID ground{50,65535,1,ObjectDomain::CommonItem,"medkit",true};
 const SnapshotID personal{50,0,1,ObjectDomain::Personal,"medkit",true};
 JournalRecord hide{11,JournalKind::ActorPickup,1,300,{50,0}};
 JournalRecord show{12,JournalKind::ActorDrop,1,300,ready.spawn_bundle};
 JournalWindow cycle{cp,10,12,{hide,show}};
 CHECK(encode_journal_window(cycle,bytes)&&decode_journal_window(bytes.data(),bytes.size(),cp,10,decoded));
 OrderedWindowReplay actor_cycle;CHECK(actor_cycle.begin(baseline,{host_actor,ground}));
 unsigned hidden=0,shown=0;
 auto apply_cycle=[&](const RootSpawnReplayPlan& p){
     if(p.actor_pickups.size()){++hidden;CHECK(p.removed_roots.size()==1&&p.selected.rows.empty());}
     if(p.actor_drops.size()){++shown;CHECK(p.spawns.size()==1&&p.spawns[0].descriptor.state.life==1);}
     return true;
 };
 CHECK(actor_cycle.prepare(decoded,apply_cycle,failure)&&actor_cycle.phase_count()==2);
 completion_status=0;CHECK(actor_cycle.advance(apply_cycle,poll,failure)==0 && hidden==1 && !shown && actor_cycle.applied()==10);
 completion_status=1;CHECK(actor_cycle.advance(apply_cycle,poll,failure)==1 && shown==1 && actor_cycle.applied()==12);
 for(int variant=0;variant<4;++variant){
     auto invalid_cycle=cycle;
     if(variant==0)invalid_cycle.records[0].payload={51,0};
     if(variant==1)invalid_cycle.records[1].parent_life=200;
     if(variant==2){invalid_cycle.records[1]=hide;invalid_cycle.records[1].sequence=12;}
     if(variant==3){auto wrong_id=spawn;wrong_id.descriptor.host_id=51;CHECK(encode_spawn_bundle(wrong_id,invalid_cycle.records[1].payload));}
     OrderedWindowReplay invalid_actor;CHECK(invalid_actor.begin(baseline,{host_actor,ground,npc}));
     unsigned called=0;CHECK(!invalid_actor.prepare(invalid_cycle,[&](const RootSpawnReplayPlan&){++called;return true;},failure)&&!called);
 }
 OrderedWindowReplay restored;CHECK(restored.begin(newborn,{host_actor,personal}));
 show.sequence=11;JournalWindow late_drop{cp,10,11,{show}};
 CHECK(restored.prepare(late_drop,apply_cycle,failure)&&restored.advance(apply_cycle,poll,failure)==1);
 OrderedWindowReplay consumed;CHECK(consumed.begin(newborn,{host_actor,personal}));
 auto terminal=late_drop;terminal.records[0]={11,JournalKind::RegistryRemove,1,0,{1,2}};
 CHECK(consumed.prepare(terminal,writer,failure)&&consumed.advance(writer,poll,failure)==1);
 late_drop.after=11;late_drop.head=12;late_drop.records[0].sequence=12;
 CHECK(!consumed.prepare(late_drop,writer,failure)&&consumed.applied()==11);
 // Human life and permanent attribution are distinct from model presentation.
 StalkerVitals injured;injured.life=npc.life;injured.health=.5f;
 StalkerVitals corpse=injured;corpse.health=-1;corpse.level_death=89;corpse.game_death=900;
 corpse.skeleton=77;corpse.bones={{1,2,3,0,0,0,1}};
 corpse.position={1,2,3};corpse.killer="0123456789abcdef0123456789abcdef";
 JournalRecord wound{11,JournalKind::StalkerVitals,npc.life,0,{}},death{12,JournalKind::StalkerVitals,npc.life,0,{}};
 CHECK(encode_stalker_vitals(injured,wound.payload)&&encode_stalker_vitals(corpse,death.payload));
 StalkerVitals decoded_body;CHECK(decode_stalker_vitals(npc.life,death.payload,decoded_body) &&
     decoded_body.game_death==900 && decoded_body.killer==corpse.killer && decoded_body.position==corpse.position &&
     decoded_body.skeleton==77 && decoded_body.bones==corpse.bones);
 auto moved=corpse;moved.bones[0][0]+=.05f;CHECK(!same_corpse_pose(moved,corpse));
 moved=corpse;moved.bones[0][6]=-1;CHECK(same_corpse_pose(moved,corpse));
 moved.bones[0][0]+=500;CHECK(!moved.valid());
 moved=corpse;moved.bones[0][6]=2;CHECK(!moved.valid());
 for(unsigned variant=0;variant<5;++variant) {
     auto catalog=npc;auto first_wound=wound;auto last=death;
     if(variant==1)catalog.online=false;
     if(variant==2)catalog.domain=ObjectDomain::Personal;
     if(variant==3)last.payload[0]=255;
     if(variant==4)last.payload.pop_back();
     OrderedWindowReplay mirror;
     if(!mirror.begin(newborn,{catalog})){CHECK(variant==2);continue;}
     JournalWindow events{cp,10,12,{first_wound,last}};
     unsigned calls=0;auto apply=[&](const RootSpawnReplayPlan& p){++calls;return p.stalkers.size()==2;};
     CHECK(mirror.prepare(events,apply,failure)==(variant==0));
     if(variant){CHECK(!calls);continue;}
     CHECK(mirror.advance(apply,poll,failure)==1 && calls==1 && mirror.applied()==12);
     first_wound.sequence=13;
     CHECK(!mirror.prepare({cp,12,13,{first_wound}},apply,failure) && mirror.applied()==12);
 }
 // The root and every persistent child enter and leave the materialized set at once.
 {
     auto traveler=npc;traveler.online=false;
     SnapshotID item{63,traveler.local,190,ObjectDomain::CommonItem,"medkit",false};
     SnapshotID gun{64,traveler.local,191,ObjectDomain::CommonItem,"wpn_pm",false};
     StalkerPresence enter;enter.life=traveler.life;enter.online=true;enter.graph=3;enter.node=7;
     enter.children={190,191};enter.vitals=injured;
     auto medicine=kit;medicine.life=190;medicine.parent_life=traveler.life;medicine.pose={};
     enter.medicine={medicine};
     InventoryState doses;doses.life=190;doses.form=InventoryForm::Consumable;doses.condition=medicine.condition;
     doses.quantity=medicine.uses;doses.capacity=medicine.max_uses;
     InventoryState weapon;weapon.life=191;weapon.form=InventoryForm::Weapon;weapon.condition=.72f;
     weapon.main.rounds={0,1,0};enter.gear={doses,weapon};
     auto leave=enter;leave.online=false;leave.vitals={};leave.medicine.clear();leave.gear.clear();
     JournalRecord up{11,JournalKind::StalkerPresence,enter.life,0,{}},down=up;
     down.sequence=12;
     CHECK(encode_presence(enter,up.payload) && encode_presence(leave,down.payload));
     StalkerPresence check;CHECK(decode_presence(enter.life,up.payload,check) && check.children==enter.children);
     CHECK(check.gear[1].main.rounds==weapon.main.rounds && check.gear[1].condition==weapon.condition);
     auto bad_gear=enter;bad_gear.gear[0].condition=0;CHECK(!valid_presence(bad_gear));
     for(size_t n=0;n<up.payload.size();++n) {
         auto cut=up.payload;cut.resize(n);
         CHECK(!decode_presence(enter.life,cut,check));
     }
     {
         auto storage_owner=traveler;storage_owner.section="inventory_box";storage_owner.domain=ObjectDomain::CommonOther;
         auto open=enter;open.storage_box=true;open.vitals={};
         auto shut=leave;shut.storage_box=true;
         const auto box_class=[](const Scope&,uint32_t life){return life==200;};
         for(unsigned mode=0;mode<6;++mode) {
             JournalRecord show_box=up,hide_box=down;
             CHECK(encode_presence(open,show_box.payload) && encode_presence(shut,hide_box.payload));
             if(mode==1)show_box.payload[0]=2;
             if(mode==2)hide_box.payload[0]=2;
             if(mode==3)show_box.payload[38]=4;
             if(mode==4)show_box.life=gun.life;
             OrderedWindowReplay mirror;CHECK(mirror.begin(newborn,{storage_owner,item,gun},mode==5?nullptr:+box_class));
             unsigned box_writes=0;auto persist=[&](const RootSpawnReplayPlan& p){++box_writes;return p.presence.size()==1 && p.presence[0].storage_box;};
             CHECK(mirror.prepare({cp,10,12,{show_box,hide_box}},persist,failure)==(mode==0));
             if(mode){CHECK(!box_writes);continue;}
             CHECK(mirror.advance(persist,poll,failure)==1 && box_writes==2 && mirror.state().rows.empty());
         }
     }
     StalkerBirth seed;seed.life=traveler.life;seed.host_id=traveler.local;seed.graph=enter.graph;seed.node=enter.node;
     seed.section=traveler.section;seed.profile="sim_default";seed.character="stalker_novice";seed.name="name:12";
     seed.translated="\\xC8\\xE2\\xE0\\xED";seed.visual="actors\\\\stalker";
     InventorySeed med;med.life=item.life;med.host_id=item.local;med.section=item.section;med.visual="items\\\\medkit";
     InventorySeed weapon_seed=med;weapon_seed.life=gun.life;weapon_seed.host_id=gun.local;weapon_seed.section=gun.section;
     weapon_seed.upgrades={"up_a"};seed.items={med,weapon_seed};
     JournalRecord born{12,JournalKind::StalkerBirth,seed.life,0,{}};
     CHECK(encode_stalker_birth(seed,born.payload));
     StalkerBirth decoded_birth;CHECK(decode_stalker_birth(seed.life,born.payload,decoded_birth) && decoded_birth.translated==seed.translated &&
         decoded_birth.items[1].upgrades==weapon_seed.upgrades);
     for(size_t n=0;n<born.payload.size();++n) {
         StalkerBirth untouched;untouched.life=987;
         CHECK(!decode_stalker_birth(seed.life,{born.payload.begin(),born.payload.begin()+n},untouched) && untouched.life==987);
     }
     auto bad_seed=seed;bad_seed.items[0].life=seed.life;CHECK(!valid_stalker_birth(bad_seed));
     bad_seed=seed;bad_seed.items[1].host_id=med.host_id;CHECK(!valid_stalker_birth(bad_seed));
     for(unsigned mode=0;mode<9;++mode) {
         auto departure=traveler,belonging=item,carried=gun;
         departure.domain=belonging.domain=carried.domain=ObjectDomain::OtherMap;
         departure.online=belonging.online=carried.online=false;
         if(mode==2)departure.section="some_other_stalker";
         if(mode==3)belonging.section="bandage";
         if(mode==4)++carried.life;
         if(mode==5)carried.online=true;
         if(mode==6)carried.parent=65535;
         std::vector<SnapshotID> dormant={departure,belonging,carried};
         if(mode==1)dormant.pop_back(); // stock loadout extended in the meantime
         if(mode==7)dormant.push_back({555,departure.local,9677,ObjectDomain::OtherMap,"device_pda",false});
         if(mode==8){dormant[0].domain=ObjectDomain::CommonCreature;dormant[1].domain=dormant[2].domain=ObjectDomain::CommonItem;}
         OrderedWindowReplay arrived;CHECK(arrived.begin(newborn,dormant));
         auto arrival=born;arrival.sequence=11;auto wake=up;wake.sequence=12;
         unsigned accepted=0;
         const auto arrival_writer=[&](const RootSpawnReplayPlan& p){++accepted;return p.stalker_births.size()+p.presence.size()==1;};
         CHECK(arrived.prepare({cp,10,12,{arrival,wake}},arrival_writer,failure)==(mode<2));
         if(mode>=2){CHECK(accepted==0 && arrived.applied()==10);continue;}
         CHECK(arrived.advance(arrival_writer,poll,failure)==1 && accepted==2 && arrived.applied()==12);
     }
     for(unsigned mistake=0;mistake<8;++mistake) {
         auto dormant_owner=traveler,dormant_gear=gun;
         dormant_owner.domain=dormant_gear.domain=ObjectDomain::OtherMap;
         dormant_owner.online=dormant_gear.online=false;
         if(mistake==1){dormant_owner.domain=ObjectDomain::CommonCreature;dormant_gear.domain=ObjectDomain::CommonItem;}
         if(mistake==2)dormant_gear.online=true;
         JournalRecord child_gone{11,JournalKind::BoundRemove,gun.life,traveler.life,{3,0}};
         JournalRecord owner_gone{12,JournalKind::BoundRemove,traveler.life,0,{3,0}};
         if(mistake==3)child_gone.parent_life=0;
         if(mistake==4)child_gone.payload[1]=1;
         if(mistake==5)child_gone.life=traveler.life;
         if(mistake==6)owner_gone.life=gun.life;
         if(mistake==7)child_gone.payload.push_back(0);
         auto replacement=seed;replacement.life+=10000;
         for(auto& item_seed:replacement.items){item_seed.life+=10000;if(item_seed.original_owner==seed.life)item_seed.original_owner=replacement.life;}
         auto fresh=born;fresh.sequence=13;fresh.life=replacement.life;CHECK(encode_stalker_birth(replacement,fresh.payload));
         OrderedWindowReplay foreign;CHECK(foreign.begin(newborn,{dormant_owner,dormant_gear}));
         unsigned releases=0,newcomers=0;
         const auto replace=[&](const RootSpawnReplayPlan& p){releases+=unsigned(p.offmap_removals.size());newcomers+=unsigned(p.stalker_births.size());return true;};
         CHECK(foreign.prepare({cp,10,13,{child_gone,owner_gone,fresh}},replace,failure)==(mistake==0));
         if(mistake){CHECK(!releases && !newcomers && foreign.applied()==10);continue;}
         CHECK(foreign.advance(replace,poll,failure)==1 && releases==2 && newcomers==1 && foreign.applied()==13);
     }
     auto initial=up;initial.sequence=13;
     for(unsigned variant=0;variant<5;++variant) {
         auto candidate_birth=seed;
         auto enter_record=initial;
         if(variant==1)candidate_birth.squad_life=455;
         if(variant==2)candidate_birth.items[1].original_owner=456;
         if(variant==3){auto incomplete=enter;incomplete.gear.pop_back();incomplete.children.pop_back();CHECK(encode_presence(incomplete,enter_record.payload));}
         auto announce=born;CHECK(encode_stalker_birth(candidate_birth,announce.payload));
         OrderedWindowReplay mirror;
         SnapshotID other{uint16_t(variant==4?seed.host_id:97),65535,4550,ObjectDomain::CommonCreature,"stalker",true};
         CHECK(mirror.begin(newborn,{other}));
         JournalWindow incoming{cp,10,13,{{11,JournalKind::RegistryAdd,med.life,0,{1,2}},announce,enter_record}};
         unsigned written=0;auto birth_writer=[&](const RootSpawnReplayPlan&){++written;return true;};
         CHECK(mirror.prepare(incoming,birth_writer,failure)==(variant==0));
         if(variant){CHECK(!written && mirror.applied()==10);continue;}
         CHECK(mirror.advance(birth_writer,poll,failure)==1 && mirror.applied()==13 && written==3);
     }
     for(unsigned variant=0;variant<5;++variant) {
         OrderedWindowReplay mirror;CHECK(mirror.begin(newborn,{traveler,item,gun}));
         auto proposal=up;
         if(variant==1){auto p=enter;p.children.pop_back();p.gear.pop_back();CHECK(encode_presence(p,proposal.payload));}
         if(variant==2){auto p=enter;p.medicine.clear();CHECK(encode_presence(p,proposal.payload));}
         if(variant==3)proposal.life=item.life;
         if(variant==4)proposal=down,proposal.sequence=11;
         unsigned phases=0;
         auto apply_presence=[&](const RootSpawnReplayPlan& p){
             ++phases;return p.presence.size()==1 && p.selected.rows.size()==(p.presence[0].online?1:0);
         };
         CHECK(mirror.prepare({cp,10,12,{proposal,down}},apply_presence,failure)==(variant==0));
         if(variant) {CHECK(!phases && mirror.applied()==10);continue;}
         unsigned polls=0;
         CHECK(mirror.advance(apply_presence,[&]{return ++polls==1?1:0;},failure)==0 && mirror.applied()==10);
         CHECK(mirror.advance(apply_presence,poll,failure)==1 && mirror.applied()==12 && phases==2);
     }
 }
 // Items can be added by the death manager after its owner is already visible.
 // A later invalid record invalidates the window before the first native spawn.
 {
     InventoryBirth spawned;spawned.owner=npc.life;spawned.graph=3;spawned.node=7;
     spawned.item.life=552;spawned.item.host_id=404;spawned.item.section="wpn_pm";spawned.item.visual="weapons/pistol";
     spawned.state.life=spawned.item.life;spawned.state.form=InventoryForm::Weapon;spawned.state.main.rounds={0,1,1};
     spawned.state.condition=.75f;
     JournalRecord add_gear{11,JournalKind::InventoryBirth,spawned.item.life,spawned.owner,{}};
     CHECK(encode_inventory_birth(spawned,add_gear.payload));
     {
         StorageBox box;box.life=903;box.birth=true;box.host_id=907;box.section="inventory_box";
         box.visual="dynamics/equipment_cache/case";box.graph=3;box.node=7;box.tip="inventory_box_use";
         JournalRecord box_birth{11,JournalKind::StorageBox,box.life,0,{}};
         CHECK(encode_box(box,box_birth.payload));
         auto access=box;access.birth=false;access.closed=true;access.can_take=false;
         JournalRecord lock{12,JournalKind::StorageBox,box.life,0,{}};
         CHECK(encode_box(access,lock.payload));
         auto child=spawned;child.owner=box.life;
         JournalRecord fill{13,JournalKind::InventoryBirth,child.item.life,box.life,{}};
         CHECK(encode_inventory_birth(child,fill.payload));
         JournalRecord take_out{14,JournalKind::BoundRemove,child.item.life,box.life,{1,1}};
         JournalRecord remove_box{15,JournalKind::BoundRemove,box.life,0,{1,1}};
         for(unsigned mode=0;mode<5;++mode) {
             auto records=std::vector<JournalRecord>{box_birth,lock,fill,take_out,remove_box};
             if(mode==1)records[0].payload.back()=0;
             if(mode==2)records[1].life=npc.life;
             if(mode==3){records[3]=remove_box;records[3].sequence=14;}
             if(mode==4){records[4]=box_birth;records[4].sequence=15;}
             OrderedWindowReplay mirror;CHECK(mirror.begin(newborn,{npc}));
             unsigned applied=0;
             auto persist_box=[&](const RootSpawnReplayPlan& plan){
                 ++applied;return plan.boxes.size()+plan.inventory_births.size()+plan.retirements.size()==1;
             };
             CHECK(mirror.prepare({cp,10,15,records},persist_box,failure)==(mode==0));
             if(mode)CHECK(!applied && mirror.applied()==10);
             else CHECK(mirror.advance(persist_box,poll,failure)==1 && applied==5 && mirror.applied()==15);
         }
     }
     {
         auto floor_item=spawned;floor_item.owner=0;
         SnapshotID identity{floor_item.item.host_id,65535,floor_item.item.life,ObjectDomain::CommonItem,floor_item.item.section,true};
         // A root that was in the save on another map may become visible exactly once.
         for(unsigned mode=0;mode<7;++mode) {
             auto remote=identity;
             remote.domain=ObjectDomain::OtherMap;remote.online=false;
             auto entering=floor_item;
             if(mode==1)remote.domain=ObjectDomain::CommonItem;
             if(mode==2)remote.parent=npc.local;
             if(mode==3)entering.owner=npc.life;
             if(mode==5)remote.section="wpn_bm16";
             if(mode==6)remote.local+=1;
             JournalRecord event{11,JournalKind::InventoryBirth,identity.life,entering.owner,{}};
             CHECK(encode_inventory_birth(entering,event.payload));
             std::vector<JournalRecord> records{event};
             if(mode==4){event.sequence=12;records.push_back(event);}
             OrderedWindowReplay replay;
             if(mode==2){CHECK(!replay.begin(newborn,{npc,remote}));continue;}
             CHECK(replay.begin(newborn,{npc,remote}));
             int count=0;
             auto write_item=[&](const RootSpawnReplayPlan& plan){++count;return plan.inventory_births.size()==1;};
             CHECK(replay.prepare({cp,10,records.back().sequence,records},write_item,failure)==(mode==0));
             CHECK(count==(mode==0?1:0));
         }
         JournalRecord park{11,JournalKind::GroundPresence,identity.life,0,{0,uint8_t(identity.local),uint8_t(identity.local>>8)}};
         JournalRecord wake{12,JournalKind::GroundPresence,identity.life,0,{}};
         CHECK(encode_inventory_birth(floor_item,wake.payload));
         for(unsigned mode=0;mode<9;++mode) {
             auto row=identity;auto records=std::vector<JournalRecord>{park,wake};
             if(mode==1)row.parent=npc.local;
             if(mode==2)row.domain=ObjectDomain::CommonOther;
             if(mode==3)records[0].payload[1]^=1;
             if(mode==4)records[0].parent_life=npc.life;
             if(mode==5)records[1].life=npc.life;
             if(mode==6)row.section="wpn_bm16";
             if(mode==7)records[1].payload=park.payload;
             if(mode==8)records[0].payload.push_back(0);
             OrderedWindowReplay mirror;CHECK(mirror.begin(newborn,{npc,row}));
             unsigned ground_writes=0;int completed=0;
             auto persist=[&](const RootSpawnReplayPlan& p){++ground_writes;return p.ground_presence.size()==1;};
             CHECK(mirror.prepare({cp,10,12,records},persist,failure)==(mode==0));
             if(mode){CHECK(!ground_writes && mirror.applied()==10);continue;}
             auto parked=[&]{return completed;};
             CHECK(mirror.advance(persist,parked,failure)==0 && mirror.applied()==10 && ground_writes==1);
             completed=1;CHECK(mirror.advance(persist,parked,failure)==1 && mirror.applied()==12 && ground_writes==2);
         }
     }
     InventoryBirth reconstructed;
     CHECK(decode_inventory_birth(spawned.item.life,spawned.owner,add_gear.payload,reconstructed) &&
         reconstructed.item.section==spawned.item.section && reconstructed.state.main.rounds==spawned.state.main.rounds);
     for(size_t n=0;n<add_gear.payload.size();++n) {
         CHECK(!decode_inventory_birth(spawned.item.life,spawned.owner,{add_gear.payload.begin(),add_gear.payload.begin()+n},reconstructed));
     }
     InventoryMove ground_move;ground_move.life=spawned.item.life;ground_move.from=npc.life;ground_move.graph=3;ground_move.node=7;
     ground_move.contents=spawned.state;ground_move.pose[0]=ground_move.pose[4]=ground_move.pose[8]=1;ground_move.pose[10]=2.f;
     JournalRecord detach_gear{12,JournalKind::InventoryMove,ground_move.life,0,{}};
     CHECK(encode_inventory_move(ground_move,detach_gear.payload));
     for(bool bad_last : {false,true}) {
         auto detach=detach_gear;
         if(bad_last)detach.payload.pop_back();
         OrderedWindowReplay paced;
         CHECK(paced.begin(newborn,{npc}));
         unsigned paced_writes=0;
         const auto persist=[&](const RootSpawnReplayPlan& p) {
             ++paced_writes;
             return p.inventory_births.size()+p.inventory_moves.size()==1;
         };
         CHECK(paced.prepare({cp,10,12,{add_gear,detach}},persist,failure,true));
         auto step=[&](int allowance) {
             return paced.advance(persist,poll,failure,[&]{return allowance-- > 0;});
         };
         CHECK(paced.applying() && !paced_writes && !step(0));
         CHECK(step(1)==0 && !paced_writes && paced.applied()==10);
         if(bad_last) {
             CHECK(step(1)==-1 && !paced_writes && paced.applied()==10);
         } else {
             CHECK(step(1)==0 && !paced_writes && paced.applied()==10);
             CHECK(step(1)==0 && paced_writes==1 && paced.applied()==10);
             CHECK(step(0)==0 && paced_writes==1 && paced.applied()==10);
             CHECK(step(1)==1 && paced_writes==2 && paced.applied()==12 && !paced.applying());
         }
         // Leave between frames must discard both partial preflight and native bookkeeping.
         paced.clear();
         CHECK(paced.begin(newborn,{npc}));
         CHECK(paced.prepare({cp,10,12,{add_gear,detach_gear}},persist,failure,true));
         CHECK(step(bad_last ? 1 : 3)==0 && paced.applied()==10);
         paced.clear();
         CHECK(!paced.active() && !paced.applying() && paced.begin(newborn,{npc}));
         CHECK(paced.prepare({cp,10,11,{add_gear}},persist,failure));
         CHECK(paced.advance(persist,poll,failure)==1 && paced.applied()==11);
     }
     for(unsigned mode=0;mode<8;++mode) {
         InventoryGroundPose pose;pose.life=ground_move.life;pose.graph=3;pose.node=7;pose.pose=ground_move.pose;
         JournalRecord moving{13,JournalKind::InventoryGroundPose,pose.life,0,{}};
         CHECK(encode_ground_pose(pose,moving.payload));
         if(mode==1)moving.parent_life=npc.life;
         if(mode==2)moving.life=npc.life;
         if(mode==3)moving.payload.pop_back();
         if(mode==4)selected_put_float(moving.payload.data()+7,-1.f);
         if(mode==5)selected_put_float(moving.payload.data()+43,std::numeric_limits<float>::infinity());
         if(mode==6)coop_world_wire::put(moving.payload.data()+3,UINT32_MAX,4);
         std::vector<JournalRecord> records={add_gear,detach_gear,moving};
         if(mode==7){records.erase(records.begin()+1);records.back().sequence=12;}
         OrderedWindowReplay mirror;CHECK(mirror.begin(newborn,{npc}));unsigned applied=0;
         const auto ground_writer=[&](const RootSpawnReplayPlan& p){++applied;
             return p.inventory_births.size()+p.inventory_moves.size()+p.ground_poses.size()==1;};
         CHECK(mirror.prepare({cp,10,records.back().sequence,records},ground_writer,failure)==(mode==0));
         if(mode){CHECK(!applied && mirror.applied()==10);continue;}
         CHECK(mirror.advance(ground_writer,poll,failure)==1 && applied==3 && mirror.applied()==13);
         CHECK(!mirror.prepare({cp,12,13,{moving}},ground_writer,failure));
     }
     auto put_back=ground_move;put_back.from=0;put_back.to=npc.life;put_back.pose={};
     JournalRecord restore_gear{13,JournalKind::InventoryMove,ground_move.life,npc.life,{}};
     CHECK(encode_inventory_move(put_back,restore_gear.payload));
     for(unsigned mode=0;mode<4;++mode) {
         auto edge=detach_gear;
         if(mode==1)edge.life=5559;
         if(mode==2)edge.payload[1]^=2;
         if(mode==3)edge.payload.pop_back();
         OrderedWindowReplay mirror;CHECK(mirror.begin(newborn,{npc}));
         unsigned phases=0;auto persist_edge=[&](const RootSpawnReplayPlan& plan){++phases;return plan.inventory_moves.size()+plan.inventory_births.size()==1;};
         CHECK(mirror.prepare({cp,10,13,{add_gear,edge,restore_gear}},persist_edge,failure)==(mode==0));
         if(mode){CHECK(!phases && mirror.applied()==10);continue;}
         CHECK(mirror.advance(persist_edge,poll,failure)==1 && mirror.applied()==13 && phases==3);
     }
     for(unsigned mode=0;mode<5;++mode) {
         JournalRecord contents{12,JournalKind::InventoryContents,spawned.item.life,npc.life,{}};
         CHECK(write_inventory_state(spawned.state,contents.payload));
         if(mode==1)contents.parent_life=0;
         if(mode==2)++contents.life;
         if(mode==3)contents.payload.push_back(0);
         if(mode==4)contents.payload.pop_back();
         OrderedWindowReplay mirror;CHECK(mirror.begin(newborn,{npc}));
         unsigned content_writes=0;
         auto record=[&](const RootSpawnReplayPlan& plan){++content_writes;return plan.inventory_contents.size()+plan.inventory_births.size()==1;};
         CHECK(mirror.prepare({cp,10,12,{add_gear,contents}},record,failure)==(mode==0));
         if(mode){CHECK(!content_writes && mirror.applied()==10);continue;}
         CHECK(mirror.advance(record,poll,failure)==1 && content_writes==2 && mirror.applied()==12);
     }
     for(unsigned mode=0;mode<6;++mode) {
         SnapshotID actor_row{0,65535,770,ObjectDomain::Actor,"actor",true};
         auto to_private=ground_move;to_private.to=actor_row.life;to_private.pose={};
         JournalRecord conceal{12,JournalKind::InventoryMove,to_private.life,to_private.to,{}};
         CHECK(encode_inventory_move(to_private,conceal.payload));
         auto returned=spawned;returned.owner=0;returned.private_actor=actor_row.life;
         if(mode==1)returned.private_actor=npc.life;
         if(mode==2)returned.item.host_id++;
         if(mode==3)returned.item.section="wpn_bm16";
         if(mode==4)returned.private_actor=0;
         JournalRecord reveal{13,JournalKind::InventoryBirth,returned.item.life,0,{}};
         CHECK(encode_inventory_birth(returned,reveal.payload));
         if(mode==5)reveal={13,JournalKind::BoundRemove,returned.item.life,actor_row.life,{2,1}};
         OrderedWindowReplay mirror;CHECK(mirror.begin(newborn,{actor_row,npc}));
         unsigned changes=0;
         auto change=[&](const RootSpawnReplayPlan& plan){
             ++changes;return plan.inventory_births.size()+plan.retirements.size()+plan.private_removals.size()==1;
         };
         bool accepted=mode==0 || mode==5;
         CHECK(mirror.prepare({cp,10,13,{add_gear,conceal,reveal}},change,failure)==accepted);
         if(!accepted){CHECK(!changes && mirror.applied()==10);continue;}
         CHECK(mirror.advance(change,poll,failure)==1 && changes==3 && mirror.applied()==13);
         // Replaying a birth with the same authority life can never allocate a second item.
         auto again=add_gear;again.sequence=14;
         CHECK(!mirror.prepare({cp,13,14,{again}},change,failure) && changes==3);
     }
     for(unsigned mode=0;mode<6;++mode) {
         auto addition=add_gear;
         JournalRecord retire_gear{12,JournalKind::BoundRemove,spawned.item.life,npc.life,{1,1}};
         if(mode==1)addition.parent_life=999;
         if(mode==2){auto collide=spawned;collide.item.host_id=npc.local;CHECK(encode_inventory_birth(collide,addition.payload));}
         if(mode==3)retire_gear.parent_life=999;
         if(mode==4){retire_gear=addition;retire_gear.sequence=12;}
         if(mode==5){auto missing=spawned;missing.item.original_owner=999;CHECK(encode_inventory_birth(missing,addition.payload));}
         OrderedWindowReplay mirror;CHECK(mirror.begin(newborn,{npc}));
         unsigned applied_phases=0;auto persist=[&](const RootSpawnReplayPlan& plan){
             ++applied_phases;return plan.inventory_births.size()+plan.retirements.size()==1;
         };
         CHECK(mirror.prepare({cp,10,12,{addition,retire_gear}},persist,failure)==(mode==0));
         if(mode){CHECK(!applied_phases && mirror.applied()==10);continue;}
         CHECK(mirror.advance(persist,poll,failure)==1 && applied_phases==2 && mirror.applied()==12);
     }
 }
 // ALife releases children before their owner. A bad later release must
 // reject the window before any native inventory mutation.
 for(bool online:{false,true}) {
     SnapshotID removed_npc{50,65535,1,ObjectDomain::CommonCreature,"sim_default_stalker_1",online};
     SnapshotID gun{51,50,2,ObjectDomain::CommonItem,"wpn_pm",online};
     SnapshotID other{53,65535,4,ObjectDomain::CommonCreature,"sim_default_stalker_1",online};
     JournalRecord item{11,JournalKind::BoundRemove,2,1,{1,uint8_t(online)}};
     JournalRecord owner{12,JournalKind::BoundRemove,1,0,{1,uint8_t(online)}};
     for(unsigned variant=0;variant<6;++variant) {
         JournalWindow window{cp,10,12,{item,owner}};
         if(variant==1)window.records[0].parent_life=4;
         if(variant==2)window.records[0].payload[1]=uint8_t(!online);
         if(variant==3){window.records[0]=owner;window.records[0].sequence=11;}
         if(variant==4){window.records[1]=item;window.records[1].sequence=12;}
         if(variant==5)window.records[1].life=99;
         OrderedWindowReplay mirror;CHECK(mirror.begin(newborn,{removed_npc,gun,other}));
         unsigned phases=0;
         auto apply_retirement=[&](const RootSpawnReplayPlan& p){++phases;return p.retirements.size()==1;};
         CHECK(mirror.prepare(window,apply_retirement,failure)==(variant==0));
         if(variant){CHECK(!phases && mirror.applied()==10);continue;}
         int released=0;auto poll_release=[&]{return released;};
         CHECK(mirror.advance(apply_retirement,poll_release,failure)==0 && mirror.applied()==10);
         released=1;
         CHECK(mirror.advance(apply_retirement,poll_release,failure)==1 && mirror.applied()==12 && phases==2);
     }
 }
 // Known offline life has no runtime row. Only its exact classified spawn
 // can reactivate it; offline and permanent retirement remain distinct.
 SnapshotID sleeping{50,65535,1,ObjectDomain::CommonCreature,"dog_weak",false};
 SnapshotID terrain{42,65535,900,ObjectDomain::CommonOther,"smart_terrain",true};
 JournalRecord wake=dog_birth.records[0];wake.sequence=11;
 JournalRecord sleep{12,JournalKind::CreatureOffline,1,0,{1,1}};
 JournalRecord retire{13,JournalKind::RegistryRemove,1,0,{1,1}};
 JournalWindow sleep_cycle{cp,10,13,{wake,sleep,retire}};
 for(unsigned variant=0;variant<5;++variant){
     auto messages=sleep_cycle;auto identity=sleeping;
     if(variant==1)identity.section="boar_normal";
     if(variant==2)messages.records[2].kind=JournalKind::CreatureOffline;
     if(variant==3)messages.records[1].parent_life=900;
     if(variant==4)messages.records[1].payload={1,2};
     OrderedWindowReplay replica;CHECK(replica.begin(newborn,{terrain,identity}));
     unsigned wakes=0,sleeps=0,retirements=0;
     auto apply=[&](const RootSpawnReplayPlan& plan){
         wakes+=unsigned(plan.activations.size());sleeps+=unsigned(plan.offline.size());
         retirements+=unsigned(plan.removed_offline.size());return true;
     };
     CHECK(replica.prepare(messages,apply,failure)==(variant==0));
     if(variant){CHECK(!wakes && !sleeps && !retirements && replica.applied()==10);continue;}
     CHECK(replica.advance(apply,poll,failure)==1 && wakes==1 && sleeps==1 &&
         retirements==1 && replica.applied()==13 && replica.state().rows.empty());
     wake.sequence=14;
     CHECK(!replica.prepare({cp,13,14,{wake}},apply,failure)&&wakes==1);
     wake.sequence=11;
 }
 // Park and restore the same medical item, or retire it without first waking it.
 {
     SnapshotID drug{50,65535,kit.life,ObjectDomain::CommonItem,"medkit",true};
     JournalRecord park{11,JournalKind::CreatureOffline,kit.life,0,{1,2}};
     JournalRecord finish{12,JournalKind::SelectedReady,kit.life,0,completion};
     for(unsigned mode=0;mode<6;++mode) {
         auto records=std::vector<JournalRecord>{park,finish};
         if(mode==1)records[1]={12,JournalKind::RegistryRemove,kit.life,0,{1,2}};
         if(mode==2)records[0].payload[1]=1;
         if(mode==3)records[1].life=41;
         if(mode==4)records[1].parent_life=44;
         if(mode==5)records[1].payload=records[0].payload;
         OrderedWindowReplay mirror;CHECK(mirror.begin(baseline,{drug}));
         unsigned count=0;auto persist=[&](const RootSpawnReplayPlan& p){++count;return p.offline.size()+p.activations.size()+p.removed_offline.size()==1;};
         CHECK(mirror.prepare({cp,10,12,records},persist,failure)==(mode<2));
         if(mode>=2){CHECK(!count);continue;}
         CHECK(mirror.advance(persist,poll,failure)==1 && count==2 && mirror.state().rows.size()==(mode==0?1u:0u));
     }
 }
 // A squad is a server-only common object. Its members keep their own lifetime keys.
 {
     SquadChange group;group.host_id=552;group.life=901;group.section="simulation_dog";group.node=23;group.graph=1;
     SquadChange awake=group;awake.op=SquadOp::Presence;awake.online=true;
     SquadChange enlist;enlist.op=SquadOp::Member;enlist.life=1;enlist.to=901;
     SquadChange retire_group;retire_group.op=SquadOp::Retire;retire_group.life=901;
     const auto frame=[](uint64_t number,const SquadChange& event) {
         JournalRecord record{number,JournalKind::Squad,event.life,0,{}};
         CHECK(encode_squad(event,record.payload));return record;
     };
     {
         auto depart=group;depart.op=SquadOp::Depart;depart.graph=7;
         auto back=awake;back.op=SquadOp::Return;
         for(unsigned mode=0;mode<5;++mode) {
             auto messages=std::vector<JournalRecord>{frame(11,group),frame(12,depart),frame(13,back)};
             if(mode==1)messages[1]=frame(12,back);
             if(mode==2)messages[2]=frame(13,depart);
             if(mode==3)messages[1].payload[2]=1;
             if(mode==4)messages[2].payload.back()='z';
             OrderedWindowReplay replica;CHECK(replica.begin(newborn,{}));
             unsigned locations=0;auto persist=[&](const RootSpawnReplayPlan& p){++locations;return p.squads.size()==1;};
             CHECK(replica.prepare({cp,10,13,messages},persist,failure)==(mode==0));
             if(mode){CHECK(!locations);continue;}
             CHECK(replica.advance(persist,poll,failure)==1 && locations==3);
         }
     }
     for(unsigned mistake=0;mistake<8;++mistake) {
         JournalWindow squad_window{cp,10,14,{frame(11,group),frame(12,awake),frame(13,enlist),frame(14,retire_group)}};
         if(mistake==1)squad_window.records[1].payload=frame(12,group).payload;
         if(mistake==2)squad_window.records[2].life=900;
         if(mistake==3)squad_window.records[2].payload.back()=1;
         if(mistake==4)squad_window.records[3].life=900;
         if(mistake==5)squad_window.records[1].payload.back()='x';
         if(mistake==6)squad_window.records[0].payload.resize(20);
         if(mistake==7)squad_window.records[3].payload.push_back(1);
         OrderedWindowReplay squads;CHECK(squads.begin(newborn,{terrain,sleeping}));
         unsigned squad_writes=0;
         auto apply_group=[&](const RootSpawnReplayPlan& p){++squad_writes;return p.squads.size()==1;};
         CHECK(squads.prepare(squad_window,apply_group,failure)==(mistake==0));
         if(mistake){CHECK(!squad_writes && squads.applied()==10);continue;}
         CHECK(squads.advance(apply_group,poll,failure)==1 && squad_writes==4 && squads.applied()==14);
         CHECK(!squads.prepare({cp,14,15,{frame(15,group)}},apply_group,failure));
     }
 }
 std::printf("PASS window receive and accumulated replay: %u checks\n",checks);
}
