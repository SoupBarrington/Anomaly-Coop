#include "coop_selected_spawn.h"
#include "coop_native_spawn.h"
#include "coop_native_item_state.h"
#include "coop_native_dog_state.h"
#include "coop_spawn_replay.h"
#include "coop_birth_tracker.h"
#include "coop_classified_ready.h"
#include <cstdio>
#include <cstdlib>
using namespace coop_world;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL spawn %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
int main(){
 SelectedSpawnDescriptor d;d.host_id=9;d.domain=ObjectDomain::CommonItem;
 d.state.life=100;d.state.section=2;d.state.uses=2;d.state.max_uses=3;d.state.condition=.8f;
 d.state.pose[0]=d.state.pose[4]=d.state.pose[8]=1;
 std::vector<uint8_t> bytes;CHECK(encode_selected_spawn(d,bytes));CHECK(bytes.size()==157);
 SelectedSpawnDescriptor decoded;CHECK(decode_selected_spawn(bytes.data(),bytes.size(),decoded));CHECK(decoded.state.life==100);
 for(size_t n=0;n<bytes.size();++n){decoded.host_id=123;CHECK(!decode_selected_spawn(bytes.data(),n,decoded));CHECK(decoded.host_id==123);}
 CHECK(!decode_selected_spawn(nullptr,bytes.size(),decoded));
 auto extra=bytes;extra.push_back(0);CHECK(!decode_selected_spawn(extra.data(),extra.size(),decoded));
 for(unsigned domain=0;domain<256;++domain){auto b=bytes;b[3]=static_cast<uint8_t>(domain);CHECK(decode_selected_spawn(b.data(),b.size(),decoded)==(domain==static_cast<unsigned>(ObjectDomain::CommonItem)));}
 SelectedSpawnPlan plan;SpawnAdmissionError error;auto owner=[](uint32_t life){return life==200;};
 std::vector<SnapshotID> catalog={{2,65535,200,ObjectDomain::CommonCreature,"stalker",true}};
 CHECK(plan_selected_spawn(catalog,{},d,owner,plan,error));CHECK(plan.catalog.size()==2&&plan.catalog[1].parent==65535);
 auto sentinel=plan;
 CHECK(!plan_selected_spawn(plan.catalog,{},d,owner,plan,error));CHECK(error==SpawnAdmissionError::DuplicateLife);
 CHECK(plan.catalog.size()==sentinel.catalog.size());
 CHECK(!plan_selected_spawn(catalog,{100},d,owner,plan,error));CHECK(error==SpawnAdmissionError::RetiredLife);
 auto attached=d;attached.state.parent_life=200;attached.state.pose={};
 CHECK(plan_selected_spawn(catalog,{},attached,owner,plan,error));CHECK(plan.catalog[1].parent==2);
 CHECK(!plan_selected_spawn(catalog,{},attached,[](uint32_t){return false;},plan,error));
 auto offline=catalog;offline[0].online=false;CHECK(!plan_selected_spawn(offline,{},attached,owner,plan,error));
 auto personal=catalog;personal[0].domain=ObjectDomain::Actor;CHECK(!plan_selected_spawn(personal,{},attached,owner,plan,error));
 CHECK(!plan_selected_spawn({}, {},attached,owner,plan,error));
 auto occupied=d;occupied.host_id=2;CHECK(!plan_selected_spawn(catalog,{},occupied,owner,plan,error));CHECK(error==SpawnAdmissionError::OccupiedHostID);
 for(unsigned k=0;k<8;++k){auto bad=d;switch(k){case 0:bad.host_id=65535;break;case 1:bad.state.life=0;break;case 2:bad.state.uses=4;break;case 3:bad.state.uses=0;break;case 4:bad.state.condition=2;break;case 5:bad.state.pose[0]=0;break;case 6:bad.state.section=3;break;case 7:bad.state.parent_life=100;break;}auto b=bytes;CHECK(!encode_selected_spawn(bad,b));CHECK(b==bytes);}
 auto dog=d;dog.domain=ObjectDomain::CommonCreature;dog.state.section=1;dog.state.uses=dog.state.max_uses=0;dog.state.condition=0;dog.state.health=1;
 CHECK(plan_selected_spawn(catalog,{},dog,owner,plan,error));CHECK(plan.catalog.back().section=="dog_weak");
 for(const char* name:{"dog_normal_white","boar_02a_hard","flesh_03a_normal"}) {
     auto variant=dog;variant.concrete_section=name;
     CHECK(encode_selected_spawn(variant,bytes) && decode_selected_spawn(bytes.data(),bytes.size(),decoded));
     CHECK(decoded.concrete_section==name && plan_selected_spawn(catalog,{},decoded,owner,plan,error) && plan.catalog.back().section==name);
     bytes.back()=1;CHECK(!decode_selected_spawn(bytes.data(),bytes.size(),decoded));
 }
 auto wrong_type=dog;wrong_type.concrete_section="medkit";CHECK(!selected_spawn_valid(wrong_type));
 wrong_type.concrete_section="dog_unregistered";CHECK(!selected_spawn_valid(wrong_type));
 dog.state.health=0;CHECK(!selected_spawn_valid(dog));dog.state.dead=1;dog.state.level_death=5;CHECK(selected_spawn_valid(dog));
 CHECK(encode_selected_spawn(dog,bytes));CHECK(decode_selected_spawn(bytes.data(),bytes.size(),decoded));CHECK(decoded.state.dead==1);
 dog.state.parent_life=200;dog.state.pose={};CHECK(!selected_spawn_valid(dog));
 SelectedSpawnBundle bundle;bundle.descriptor=d;bundle.native={1,0,3,4,5};
 CHECK(encode_spawn_bundle(bundle,bytes));SelectedSpawnBundle received;
 CHECK(decode_spawn_bundle(bytes.data(),bytes.size(),received));CHECK(received.native==bundle.native);
 for(size_t n=0;n<bytes.size();++n){received.descriptor.host_id=123;CHECK(!decode_spawn_bundle(bytes.data(),n,received));CHECK(received.descriptor.host_id==123);}
 for(size_t n=0;n<bytes.size();++n){auto corrupt=bytes;corrupt[n]^=1;CHECK(!decode_spawn_bundle(corrupt.data(),corrupt.size(),received));}
 CHECK(!decode_spawn_bundle(nullptr,bytes.size(),received));
 auto trailing=bytes;trailing.push_back(0);CHECK(!decode_spawn_bundle(trailing.data(),trailing.size(),received));
 bundle.native.resize(spawn_native_limit,42);CHECK(encode_spawn_bundle(bundle,bytes));CHECK(decode_spawn_bundle(bytes.data(),bytes.size(),received));CHECK(received.native==bundle.native);
 auto preserved=bytes;bundle.native.push_back(0);CHECK(!encode_spawn_bundle(bundle,bytes));CHECK(bytes==preserved);
 bundle.native.clear();CHECK(!encode_spawn_bundle(bundle,bytes));bundle.native={1};CHECK(!encode_spawn_bundle(bundle,bytes));
 bundle.descriptor=d;bundle.native={1,0,'m','e','d','k','i','t',0,0};
 bundle.native.resize(38,0); // generic fields
 auto putword=[&](uint16_t value){bundle.native.push_back(static_cast<uint8_t>(value));bundle.native.push_back(static_cast<uint8_t>(value>>8));};
 putword(9);putword(65535);putword(65535);putword(0);putword(128);putword(1);putword(1);putword(0);putword(65535);putword(3);bundle.native.push_back(7);
 NativeSpawnIdentity identity;CHECK(inspect_native_spawn(bundle,1,128,65535,identity));CHECK(identity.id==9&&identity.state_end==bundle.native.size());
 auto full=bundle.native;
 for(size_t n=0;n<full.size();++n){bundle.native.assign(full.begin(),full.begin()+n);identity.id=333;CHECK(!inspect_native_spawn(bundle,1,128,65535,identity));CHECK(identity.id==333);}
 bundle.native=full;CHECK(!inspect_native_spawn(bundle,2,128,65535,identity));CHECK(!inspect_native_spawn(bundle,1,127,65535,identity));CHECK(!inspect_native_spawn(bundle,1,128,5,identity));
 bundle.native[38]=8;CHECK(!inspect_native_spawn(bundle,1,128,65535,identity));bundle.native=full;bundle.native[2]='x';CHECK(!inspect_native_spawn(bundle,1,128,65535,identity));
 bundle.native=full;bundle.native[44]=32;
 std::vector<uint8_t> remapped={99};auto resolve_owner=[](uint32_t key,uint16_t& id){id=77;return key==200;};auto free_id=[](uint16_t id){return id==66;};
 CHECK(remap_native_spawn(bundle,1,128,65535,66,resolve_owner,free_id,remapped));CHECK(coop_world_wire::get(remapped.data()+38,2)==66);CHECK(bundle.native[38]==9);
 CHECK(remapped[11]==0xfe);
 for(size_t i=0;i<remapped.size();++i)if(i!=38&&i!=39&&i!=11)CHECK(remapped[i]==bundle.native[i]);
 auto respawning=bundle;respawning.native[36]=1;auto unchanged=remapped;CHECK(!remap_native_spawn(respawning,1,128,65535,66,resolve_owner,free_id,remapped));CHECK(remapped==unchanged);
 auto phantom=bundle;phantom.native[42]=2;CHECK(!remap_native_spawn(phantom,1,128,65535,66,resolve_owner,free_id,remapped));
 auto stable=remapped;CHECK(!remap_native_spawn(bundle,1,128,65535,67,resolve_owner,free_id,remapped));CHECK(remapped==stable);
 CHECK(!remap_native_spawn(bundle,1,128,65535,65535,resolve_owner,free_id,remapped));
 for(unsigned bit=0;bit<16;++bit){if(bit==5||bit==6)continue;auto bad=bundle;coop_world_wire::put(bad.native.data()+44,32u|(1u<<bit),2);CHECK(!remap_native_spawn(bad,1,128,65535,66,resolve_owner,free_id,remapped));}
 auto child=bundle;child.descriptor.state.parent_life=200;child.descriptor.state.pose={};coop_world_wire::put(child.native.data()+40,2,2);
 CHECK(remap_native_spawn(child,1,128,2,66,resolve_owner,free_id,remapped));CHECK(coop_world_wire::get(remapped.data()+40,2)==77);
 CHECK(!remap_native_spawn(child,1,128,2,66,[](uint32_t,uint16_t&){return false;},free_id,remapped));
 CHECK(!remap_native_spawn(child,1,128,2,66,[](uint32_t,uint16_t& id){id=66;return true;},free_id,remapped));
 auto trailing_native=bundle;trailing_native.native.push_back(0);CHECK(!remap_native_spawn(trailing_native,1,128,65535,66,resolve_owner,free_id,remapped));
 trailing_native.native[44]=96;CHECK(remap_native_spawn(trailing_native,1,128,65535,66,resolve_owner,free_id,remapped));
 bundle.native[44]=96;CHECK(!remap_native_spawn(bundle,1,128,65535,66,resolve_owner,free_id,remapped));
 SnapshotBindings bindings;Scope scope{1,2,3};CHECK(bindings.begin(scope,catalog));CHECK(bindings.observe(2,65535,"stalker",800));
 SnapshotID newrow{55,2,100,ObjectDomain::CommonItem,"medkit",true};
 CHECK(!bindings.append_materialized({9,2,3},newrow,900,200));CHECK(bindings.size()==1&&bindings.complete());
 CHECK(!bindings.append_materialized(scope,newrow,800,200));CHECK(!bindings.append_materialized(scope,newrow,900,201));
 CHECK(bindings.append_materialized(scope,newrow,900,200));CHECK(bindings.size()==2&&bindings.observed()==2&&bindings.complete());
 uint16_t local=0;uint32_t life=0;CHECK(bindings.candidate(scope,100,local,life)&&local==55&&life==900);
 ObjectDomain domain;bool online=false;CHECK(bindings.switch_target(55,2,900,domain,online)&&online);
 CHECK(!bindings.append_materialized(scope,newrow,901,200));
 CHECK(!bindings.retire_materialized(scope,200,800));CHECK(!bindings.retire_materialized(scope,100,901));
 CHECK(!bindings.retire_materialized({9,2,3},100,900));CHECK(bindings.retire_materialized(scope,100,900));
 CHECK(!bindings.candidate(scope,100,local,life));CHECK(bindings.complete()&&bindings.size()==1);
 CHECK(!bindings.append_materialized(scope,newrow,901,200));
 newrow.life=101;CHECK(bindings.append_materialized(scope,newrow,901,200));
 CHECK(bindings.retire_materialized(scope,101,901));CHECK(bindings.retire_materialized(scope,200,800));CHECK(bindings.complete()&&bindings.size()==0);
 bindings.clear();CHECK(bindings.begin({9,2,3},{}));newrow.parent=65535;newrow.life=100;CHECK(bindings.append_materialized({9,2,3},newrow,1,0));
 std::map<uint16_t,DomainNode> tree={{1,{1,65535,ObjectKind::Actor,ObjectLocation::CurrentMap}}, {2,{2,1,ObjectKind::Item,ObjectLocation::OtherMap}}, {3,{3,2,ObjectKind::Item,ObjectLocation::Invalid}}};
 auto lookup=[&](uint16_t id,DomainNode& node){auto it=tree.find(id);if(it==tree.end())return false;node=it->second;return true;};
 CHECK(classify_current_domain(3,lookup,domain)&&domain==ObjectDomain::Personal);
 tree[1].kind=ObjectKind::Creature;CHECK(classify_current_domain(3,lookup,domain)&&domain==ObjectDomain::CommonItem);
 tree[1].location=ObjectLocation::OtherMap;CHECK(classify_current_domain(3,lookup,domain)&&domain==ObjectDomain::OtherMap);
 tree[1].parent=3;domain=ObjectDomain::Personal;CHECK(!classify_current_domain(3,lookup,domain)&&domain==ObjectDomain::Personal);
 tree.erase(1);CHECK(!classify_current_domain(3,lookup,domain));CHECK(!classify_current_domain(65535,lookup,domain));
 tree[2].parent=65535;tree[2].location=ObjectLocation::CurrentMap;CHECK(classify_current_domain(3,lookup,domain)&&domain==ObjectDomain::CommonItem);
 tree[2].kind=ObjectKind::Invalid;CHECK(!classify_current_domain(3,lookup,domain));
 CHECK(!classify_current_domain(3,[](uint16_t,DomainNode& n){n={4,65535,ObjectKind::Item,ObjectLocation::CurrentMap};return true;},domain));
 std::vector<uint8_t> itemstate(37,0); // fixed fields plus empty ini/visual/upgrades
 CHECK(validate_native_item_state(itemstate,0,itemstate.size()));
 for(size_t n=0;n<itemstate.size();++n)CHECK(!validate_native_item_state(itemstate,0,n));
 auto invalidstate=itemstate;invalidstate.push_back(0);CHECK(!validate_native_item_state(invalidstate,0,invalidstate.size()));
 invalidstate=itemstate;coop_world_wire::write32(invalidstate.data()+33,0xffffffff);CHECK(!validate_native_item_state(invalidstate,0,invalidstate.size()));
 invalidstate=itemstate;selected_put_float(invalidstate.data()+29,2);CHECK(!validate_native_item_state(invalidstate,0,invalidstate.size()));
 CHECK(!validate_native_item_state(itemstate,2,1));CHECK(!validate_native_item_state(itemstate,0,38));
 CHECK(validate_native_item_update({0},0));CHECK(!validate_native_item_update({0,0},0));CHECK(!validate_native_item_update({},0));
 for(unsigned mask=0;mask<8;++mask){size_t floats=13+((mask&2)?0:3)+((mask&4)?0:3);std::vector<uint8_t> update(2+floats*4,0);update[0]=static_cast<uint8_t>((mask<<5)|1);update.back()=1;CHECK(validate_native_item_update(update,0));for(size_t n=0;n<update.size();++n){auto short_update=update;short_update.resize(n);CHECK(!validate_native_item_update(short_update,0));}selected_put_float(update.data()+1,std::numeric_limits<float>::infinity());CHECK(!validate_native_item_update(update,0));}
 std::vector<uint8_t> dogstate(67,0);
 CHECK(validate_native_dog_state(dogstate,0,dogstate.size(),11));
 NativeDogLayout doglayout;CHECK(validate_native_dog_state(dogstate,0,dogstate.size(),11,nullptr,&doglayout));
 CHECK(doglayout.native_end==65&&doglayout.references.size()==4);
 CHECK(doglayout.references[0].offset==44&&doglayout.references[1].offset==56&&doglayout.references[2].offset==61&&doglayout.references[3].offset==63);
 auto dogrefs=dogstate;coop_world_wire::write32(dogrefs.data()+36,2);dogrefs.insert(dogrefs.begin()+40,{101,0,102,0});
 coop_world_wire::write32(dogrefs.data()+44,1);dogrefs.insert(dogrefs.begin()+48,{103,0});
 dogrefs.insert(dogrefs.begin(),{201,202,203});const auto dogend=dogrefs.size();dogrefs.insert(dogrefs.end(),{204,205});
 CHECK(validate_native_dog_state(dogrefs,3,dogend,11,nullptr,&doglayout));
 CHECK(doglayout.native_end==74&&doglayout.references.size()==7);
 const size_t reference_offsets[]={43,45,51,53,65,70,72};
 for(size_t i=0;i<7;++i){CHECK(doglayout.references[i].offset==reference_offsets[i]);coop_world_wire::put(dogrefs.data()+reference_offsets[i],100+i,2);}
 std::vector<uint8_t> dogremapped;unsigned resolved=0;
 CHECK(remap_native_dog_references(dogrefs,3,dogend,11,[&](uint16_t host,NativeDogReferenceKind kind,uint16_t& local){
     CHECK(host==100+resolved&&kind==doglayout.references[resolved].kind);++resolved;local=uint16_t(host+1000);return true;},dogremapped));
 CHECK(resolved==7&&dogremapped.size()==dogrefs.size());
 for(size_t i=0;i<dogrefs.size();++i){bool reference=false;for(auto off:reference_offsets)if(i==off||i==off+1)reference=true;if(!reference)CHECK(dogremapped[i]==dogrefs[i]);}
 for(size_t i=0;i<7;++i)CHECK(coop_world_wire::get(dogremapped.data()+reference_offsets[i],2)==1100+i);
 const auto untouched=dogremapped;
 CHECK(!remap_native_dog_references(dogrefs,3,dogend,11,[](uint16_t host,NativeDogReferenceKind,uint16_t& local){local=42;return host!=106;},dogremapped)&&dogremapped==untouched);
 CHECK(!remap_native_dog_references(dogrefs,3,dogend,11,[](uint16_t,NativeDogReferenceKind,uint16_t&){return true;},dogremapped)&&dogremapped==untouched);
 auto nullrefs=dogstate;for(size_t off:{44u,56u,61u,63u})coop_world_wire::put(nullrefs.data()+off,65535,2);
 auto livepacket=nullrefs;livepacket.insert(livepacket.begin(),{69,0});livepacket.insert(livepacket.end(),{7,8,9});
 NativeSpawnIdentity liveid;liveid.state_offset=0;liveid.state_end=69;liveid.script_version=11;size_t liveend=999;
 std::vector<uint8_t> liveout;
 DogNavigation navigation;
 DogRestrictionNames names;CHECK(names.append("")&&names.bytes==0&&names.count==0);
 CHECK(names.append("a,b")&&names.append("c")&&names.bytes==5&&names.count==3);
 auto max_names=names;
 for(int i=3;i<128;++i)CHECK(max_names.append("x"));CHECK(!max_names.append("x"));
 DogRestrictionNames one;CHECK(one.append(std::string(255,'a').c_str()));CHECK(!one.append(std::string(256,'a').c_str()));
 DogRestrictionNames total;for(int i=0;i<16;++i)CHECK(total.append(std::string(255,'a').c_str()));
 CHECK(total.bytes==4095&&!total.append("a"));
 const auto unresolved=[](uint32_t,NativeDogReferenceKind,uint16_t&){return false;};
 CHECK(prepare_native_dog(livepacket,liveid,10,20,{},unresolved,navigation,liveout,liveend)&&liveend==67&&liveout.size()==70);
 CHECK(coop_world_wire::get(liveout.data(),2)==67&&liveout[67]==7&&liveout[69]==9);
 auto sourcepacket=livepacket;coop_world_wire::put(sourcepacket.data()+63,10,2);
 CHECK(prepare_native_dog(sourcepacket,liveid,10,20,{},unresolved,navigation,liveout,liveend)&&coop_world_wire::get(liveout.data()+63,2)==20);
 auto refusedpacket=sourcepacket;coop_world_wire::put(refusedpacket.data()+58,42,2);const auto livepreserved=liveout;
 CHECK(!prepare_native_dog(refusedpacket,liveid,10,20,{},unresolved,navigation,liveout,liveend)&&liveout==livepreserved);
 auto resolve_terrain=[](uint32_t life,NativeDogReferenceKind role,uint16_t& id){
     id=7;return life==900 && role==NativeDogReferenceKind::SmartTerrain;
 };
 CHECK(prepare_native_dog(refusedpacket,liveid,10,20,{{uint16_t(42),900u}},resolve_terrain,navigation,liveout,liveend));
 CHECK(navigation.terrain==7 && navigation.in.empty() && navigation.out.empty() && coop_world_wire::get(liveout.data()+58,2)==7);
 const auto with_terrain=liveout;
 CHECK(!prepare_native_dog(refusedpacket,liveid,10,20,{{uint16_t(42),901u}},resolve_terrain,navigation,liveout,liveend));
 CHECK(!prepare_native_dog(refusedpacket,liveid,10,20,{{uint16_t(42),900u},{uint16_t(43),901u}},resolve_terrain,navigation,liveout,liveend));
 auto split=sourcepacket;split[62]=2;
 CHECK(!prepare_native_dog(split,liveid,10,20,{},unresolved,navigation,liveout,liveend));
 CHECK(navigation.terrain==7 && liveout==with_terrain);
 auto restricted=refusedpacket;coop_world_wire::put(restricted.data()+38,2,4);
 restricted.insert(restricted.begin()+42,{21,0,22,0});coop_world_wire::put(restricted.data()+46,1,4);
 restricted.insert(restricted.begin()+50,{21,0});auto restricted_id=liveid;restricted_id.state_end+=6;
 const auto resolve_navigation=[&](uint32_t life,NativeDogReferenceKind role,uint16_t& id){
     if(role==NativeDogReferenceKind::SmartTerrain)return resolve_terrain(life,role,id);
     id=uint16_t(life-800);return life==901||life==902;
 };
 CHECK(prepare_native_dog(restricted,restricted_id,10,20,{{uint16_t(42),900u},{uint16_t(21),901u},{uint16_t(22),902u}},resolve_navigation,navigation,liveout,liveend));
 CHECK(navigation.terrain==7 && (navigation.out==std::vector<uint16_t>{101,102}) && (navigation.in==std::vector<uint16_t>{101}));
 CHECK(coop_world_wire::get(liveout.data()+42,2)==101 && coop_world_wire::get(liveout.data()+44,2)==102 && coop_world_wire::get(liveout.data()+50,2)==101);
 SelectedSpawnBundle extended;extended.descriptor=d;extended.descriptor.domain=ObjectDomain::CommonCreature;
 extended.descriptor.state.section=1;extended.descriptor.state.uses=extended.descriptor.state.max_uses=0;
 extended.descriptor.state.condition=0;extended.descriptor.state.health=1;
 extended.native=restricted;extended.navigation_lives={{uint16_t(42),900u},{uint16_t(21),901u},{uint16_t(22),902u}};
 std::vector<uint8_t> encoded;CHECK(encode_spawn_bundle(extended,encoded)&&encoded[3]=='2');
 CHECK(decode_spawn_bundle(encoded.data(),encoded.size(),received)&&received.navigation_lives==extended.navigation_lives&&received.native==restricted);
 for(unsigned k=0;k<5;++k){
     auto bad=encoded;auto table=bad.data()+spawn_bundle_header;
     if(k==0)coop_world_wire::put(table,0,2);
     if(k==1)coop_world_wire::put(table+8,21,2);
     if(k==2)coop_world_wire::put(table+10,901,4);
     if(k==3)coop_world_wire::put(table+2,d.host_id,2);
     if(k==4)coop_world_wire::put(table+4,d.state.life,4);
     coop_world_wire::put(bad.data()+8,coop_world_wire::checksum(bad.data()+12,bad.size()-12),4);
     CHECK(!decode_spawn_bundle(bad.data(),bad.size(),received)&&received.navigation_lives==extended.navigation_lives);
 }
 CHECK(remap_native_dog_references(nullrefs,0,nullrefs.size(),11,[](uint16_t,NativeDogReferenceKind,uint16_t&){return false;},dogremapped)&&dogremapped==nullrefs);
 auto invalidrefs=dogrefs;coop_world_wire::put(invalidrefs.data()+43,65535,2);
 CHECK(!remap_native_dog_references(invalidrefs,3,dogend,11,[](uint16_t,NativeDogReferenceKind,uint16_t& local){local=42;return true;},dogremapped)&&dogremapped==nullrefs);
 for(size_t n=3;n<dogend;++n){NativeDogLayout preserved_layout=doglayout;CHECK(!validate_native_dog_state(dogrefs,3,n,11,nullptr,&preserved_layout)&&preserved_layout.native_end==74&&preserved_layout.references.size()==7);}
 for(size_t n=0;n<dogstate.size();++n)CHECK(!validate_native_dog_state(dogstate,0,n,11));
 auto olddog=dogstate;olddog.resize(65);CHECK(validate_native_dog_state(olddog,0,olddog.size(),10));CHECK(!validate_native_dog_state(dogstate,0,dogstate.size(),10));
 auto bad_dog=dogstate;bad_dog[60]=4;CHECK(!validate_native_dog_state(bad_dog,0,bad_dog.size(),11));
 bad_dog=dogstate;coop_world_wire::write32(bad_dog.data()+36,0xffffffff);CHECK(!validate_native_dog_state(bad_dog,0,bad_dog.size(),11));
 std::vector<uint8_t> dogupdate(52,0);CHECK(validate_native_dog_update(dogupdate,0));for(size_t n=0;n<52;++n){auto short_dog=dogupdate;short_dog.resize(n);CHECK(!validate_native_dog_update(short_dog,0));}
 for(unsigned off:{0u,9u,13u,17u,21u,25u,29u,33u,44u,48u}){auto bad=dogupdate;selected_put_float(bad.data()+off,std::numeric_limits<float>::infinity());CHECK(!validate_native_dog_update(bad,0));}
 std::vector<uint8_t> bones(44,0);selected_put_float(bones.data()+22,1);coop_world_wire::put(bones.data()+34,1,2);bones[43]=1;
 size_t next=999;CHECK(inspect_native_bones(bones,0,bones.size(),next)&&next==44);
 for(size_t n=0;n<44;++n){next=999;CHECK(!inspect_native_bones(bones,0,n,next)&&next==999);}
 for(unsigned k=0;k<5;++k){auto bad=bones;switch(k){case 0:bad[43]=2;break;case 1:coop_world_wire::put(bad.data()+34,65535,2);break;case 2:selected_put_float(bad.data()+22,0);break;case 3:selected_put_float(bad.data()+10,2);break;case 4:selected_put_float(bad.data()+22,std::numeric_limits<float>::infinity());break;}CHECK(!inspect_native_bones(bad,0,bad.size(),next));}
 auto corpse=dogstate;corpse[60]=4;corpse.insert(corpse.begin()+63,bones.begin(),bones.end());CHECK(validate_native_dog_state(corpse,0,corpse.size(),11));
 CHECK(validate_native_dog_state(corpse,0,corpse.size(),11,nullptr,&doglayout)&&doglayout.native_end==109&&doglayout.references.back().offset==107);
 CHECK(remap_native_dog_references(corpse,0,corpse.size(),11,[](uint16_t,NativeDogReferenceKind,uint16_t& local){local=123;return true;},dogremapped));
 for(size_t i=63;i<107;++i)CHECK(dogremapped[i]==corpse[i]);
 corpse.pop_back();CHECK(!validate_native_dog_state(corpse,0,corpse.size(),11));
 bones[39]=bones[40]=bones[41]=128;bones[42]=255;
 auto dead_bundle=extended;dead_bundle.descriptor.state.health=-1;dead_bundle.descriptor.state.dead=1;
 dead_bundle.descriptor.state.level_death=20;dead_bundle.skeleton_layout=123;dead_bundle.corpse_bones=bones;
 CHECK(encode_spawn_bundle(dead_bundle,encoded)&&encoded[3]=='3');
 CHECK(decode_spawn_bundle(encoded.data(),encoded.size(),received)&&received.corpse_bones==bones&&received.skeleton_layout==123&&received.navigation_lives==extended.navigation_lives);
 for(size_t len=0;len<encoded.size();++len)CHECK(!decode_spawn_bundle(encoded.data(),len,received)&&received.skeleton_layout==123);
 auto bad_dead=dead_bundle;bad_dead.corpse_bones.clear();CHECK(!encode_spawn_bundle(bad_dead,encoded));
 bad_dead=dead_bundle;bad_dead.descriptor=extended.descriptor;CHECK(!encode_spawn_bundle(bad_dead,encoded));
 dead_bundle.navigation_lives.clear();CHECK(encode_spawn_bundle(dead_bundle,encoded)&&decode_spawn_bundle(encoded.data(),encoded.size(),received));
 auto wrong_version=encoded;wrong_version[3]='1';CHECK(!decode_spawn_bundle(wrong_version.data(),wrong_version.size(),received));
 auto saved_packet=livepacket;saved_packet[62]|=4;coop_world_wire::put(saved_packet.data()+46,42,2);
 saved_packet.insert(saved_packet.begin()+65,bones.begin(),bones.end());
 auto saved_id=liveid;saved_id.state_end+=bones.size();
 coop_world_wire::put(saved_packet.data(),saved_id.state_end,2);
 CHECK(!prepare_native_dog(saved_packet,saved_id,10,20,{},unresolved,navigation,liveout,liveend));
 CHECK(prepare_native_dog(saved_packet,saved_id,10,20,{},unresolved,navigation,liveout,liveend,true));
 CHECK(liveout.size()==70&&liveend==67&&liveout[62]==0&&coop_world_wire::get(liveout.data()+46,2)==65535&&liveout[67]==7);
 CHECK(validate_native_bone_model(bones,0,bones.size(),24,1));
 CHECK(!validate_native_bone_model(bones,0,bones.size(),0,1));CHECK(!validate_native_bone_model(bones,0,bones.size(),65,1));CHECK(!validate_native_bone_model(bones,0,bones.size(),24,2));
 auto badmodel=bones;coop_world_wire::put(badmodel.data()+8,24,2);CHECK(!validate_native_bone_model(badmodel,0,badmodel.size(),24,1));
 for(unsigned i=0;i<8;++i)bones[i]=255;CHECK(validate_native_bone_model(bones,0,bones.size(),24,1));
 badmodel=bones;for(unsigned i=39;i<43;++i)badmodel[i]=128;CHECK(!validate_native_bone_model(badmodel,0,badmodel.size(),24,1));
 badmodel=bones;for(unsigned i=39;i<43;++i)badmodel[i]=255;CHECK(!validate_native_bone_model(badmodel,0,badmodel.size(),24,1));
 SelectedBaseline initial;initial.checkpoint={{1,2,3},4,10};SelectedSpawnBundle fresh;fresh.descriptor=d;fresh.native={1,0};std::vector<uint8_t> spawnbytes;CHECK(encode_spawn_bundle(fresh,spawnbytes));
 coop_world_wire::JournalRange spawnrange{initial.checkpoint,12,{{11,JournalKind::Spawn,100,0,spawnbytes},{12,JournalKind::State,100,0,{1,1,1}}}};
 RootSpawnReplayPlan spawnplan;SelectedReplayFailure failure;CHECK(plan_root_spawn_records(initial,spawnrange,10,spawnplan,failure));
 CHECK(spawnplan.spawns.size()==1&&spawnplan.selected.rows.size()==1&&spawnplan.selected.rows[0].uses==1&&spawnplan.spawns[0].descriptor.state.uses==2);
 CHECK(spawnplan.selected.head==12&&spawnplan.selected.processed==2&&spawnplan.selected.uses==1&&spawnplan.selected.changed==1);
 auto badrange=spawnrange;badrange.records[1].payload={1,1,255};spawnplan.selected.head=999;CHECK(!plan_root_spawn_records(initial,badrange,10,spawnplan,failure)&&spawnplan.selected.head==999);
 badrange=spawnrange;badrange.records[1]=badrange.records[0];badrange.records[1].sequence=12;CHECK(!plan_root_spawn_records(initial,badrange,10,spawnplan,failure));
 badrange=spawnrange;badrange.records[0].kind=JournalKind::RegistryAdd;CHECK(!plan_root_spawn_records(initial,badrange,10,spawnplan,failure)&&failure.error==SelectedReplayError::UnsupportedKind);
 auto occupied_baseline=initial;occupied_baseline.rows={d.state};CHECK(!plan_root_spawn_records(occupied_baseline,spawnrange,10,spawnplan,failure));
 badrange=spawnrange;badrange.records[0].life=200;CHECK(!plan_root_spawn_records(initial,badrange,10,spawnplan,failure));
 BirthTracker births;auto birth_catalog=catalog;birth_catalog.push_back({3,65535,300,ObjectDomain::Actor,"actor",true});CHECK(births.begin(scope,birth_catalog,10));bool common=false;
 CHECK(births.observe(scope,{11,JournalKind::RegistryAdd,100,0,{1,2}}));CHECK(births.pending()==1);
 CHECK(!births.observe(scope,{12,JournalKind::RegistryAdd,100,0,{1,2}})&&births.last()==11);
 CHECK(births.observe(scope,{12,JournalKind::RegistryParent,100,200,{1,2}}));
 CHECK(!births.finish(scope,13,d.state,ObjectDomain::CommonItem,common)&&births.pending()==1);
 auto owned=d.state;owned.parent_life=200;owned.pose={};CHECK(births.finish(scope,13,owned,ObjectDomain::CommonItem,common)&&common&&births.pending()==0);
 CHECK(!births.observe(scope,{14,JournalKind::RegistryAdd,100,0,{1,2}}));
 CHECK(births.observe(scope,{14,JournalKind::RegistryAdd,101,0,{1,2}}));CHECK(births.observe(scope,{15,JournalKind::RegistryRemove,101,0,{1,2}}));CHECK(!births.observe(scope,{16,JournalKind::RegistryAdd,101,0,{1,2}}));
 CHECK(!births.observe({9,2,3},{16,JournalKind::RegistryAdd,102,0,{1,2}}));CHECK(births.observe(scope,{16,JournalKind::RegistryAdd,102,0,{1,2}}));
 owned.life=102;CHECK(!births.finish(scope,17,owned,ObjectDomain::Personal,common));owned.parent_life=300;CHECK(births.finish(scope,17,owned,ObjectDomain::Personal,common)&&!common); // initial parent unknown in RegistryAdd
 CHECK(births.observe(scope,{18,JournalKind::RegistryAdd,103,0,{1,2}}));CHECK(births.observe(scope,{19,JournalKind::RegistryAdd,104,0,{1,2}}));
 CHECK(births.observe(scope,{20,JournalKind::RegistryParent,103,104,{1,2}}));CHECK(!births.observe(scope,{21,JournalKind::RegistryParent,104,103,{1,2}}));CHECK(!births.observe(scope,{21,JournalKind::RegistryRemove,104,0,{1,2}}));
 CHECK(births.observe(scope,{21,JournalKind::RegistryParent,103,0,{1,2}}));CHECK(births.observe(scope,{22,JournalKind::RegistryRemove,104,0,{1,2}}));
 auto root=d.state;root.life=103;common=true;CHECK(!births.finish(scope,23,root,ObjectDomain::Personal,common)&&common);CHECK(births.finish(scope,23,root,ObjectDomain::OtherMap,common)&&!common);
 births.clear();CHECK(births.begin({9,2,3},{},0));CHECK(births.observe({9,2,3},{1,JournalKind::RegistryAdd,100,0,{1,2}}));
 ClassifiedReady ready;ready.domain=fresh.descriptor.domain;ready.state=fresh.descriptor.state;ready.spawn_bundle=spawnbytes;
 std::vector<uint8_t> readybytes;CHECK(encode_classified_ready(ready,readybytes));
 JournalRecord completed{2,JournalKind::SelectedReady,100,0,readybytes};ClassifiedReady result;
 CHECK(decode_classified_ready(completed,result)&&result.spawn_bundle==spawnbytes);
 for(size_t n=0;n<readybytes.size();++n){auto bad=completed;bad.payload.resize(n);result.state.life=999;CHECK(!decode_classified_ready(bad,result)&&result.state.life==999);}
 auto badready=completed;badready.payload.push_back(0);CHECK(!decode_classified_ready(badready,result));
 badready=completed;badready.life=101;CHECK(!decode_classified_ready(badready,result));
 badready=completed;badready.kind=JournalKind::RegistryAdd;CHECK(!decode_classified_ready(badready,result));
 badready=completed;badready.payload[4]=static_cast<uint8_t>(ObjectDomain::Personal);CHECK(!decode_classified_ready(badready,result));
 badready=completed;badready.payload.resize(selected_row_bytes);CHECK(write_selected_state(ready.state,badready.payload.data()));CHECK(!decode_classified_ready(badready,result));
 auto inconsistent=ready;inconsistent.state.uses=1;auto retainedbytes=readybytes;CHECK(!encode_classified_ready(inconsistent,readybytes)&&readybytes==retainedbytes);
 common=false;CHECK(admit_classified_ready({9,2,3},completed,births,result,common)&&common&&births.pending()==0);
 CHECK(!admit_classified_ready({9,2,3},completed,births,result,common)&&common&&births.last()==2);
 BirthTracker personal_births;CHECK(personal_births.begin(scope,birth_catalog,0));CHECK(personal_births.observe(scope,{1,JournalKind::RegistryAdd,100,0,{1,2}}));
 ready.domain=ObjectDomain::Personal;ready.state.parent_life=300;ready.state.pose={};ready.spawn_bundle.clear();CHECK(encode_classified_ready(ready,readybytes));completed.payload=readybytes;
 result.state.life=999;CHECK(!admit_classified_ready({9,2,3},completed,personal_births,result,common)&&result.state.life==999&&personal_births.pending()==1&&common);
 CHECK(admit_classified_ready(scope,completed,personal_births,result,common)&&!common&&result.spawn_bundle.empty());
 BirthTracker streamed;CHECK(streamed.begin(scope,birth_catalog,10));
 coop_world_wire::JournalRange registration{initial.checkpoint,11,{{11,JournalKind::RegistryAdd,100,0,{1,2}}}};
 CHECK(plan_root_spawn_records(initial,registration,10,spawnplan,failure,&streamed));
 CHECK(streamed.pending()==1&&streamed.last()==11&&spawnplan.spawns.empty()&&spawnplan.selected.processed==1);
 ready.domain=fresh.descriptor.domain;ready.state=fresh.descriptor.state;ready.spawn_bundle=spawnbytes;CHECK(encode_classified_ready(ready,readybytes));
 coop_world_wire::JournalRange completion{initial.checkpoint,13,{{12,JournalKind::SelectedReady,100,0,readybytes},{13,JournalKind::State,100,0,{1,1,1}}}};
 auto brokencompletion=completion;brokencompletion.records[1].payload={1,1,255};spawnplan.selected.head=999;
 CHECK(!plan_root_spawn_records(initial,brokencompletion,11,spawnplan,failure,&streamed));
 CHECK(streamed.pending()==1&&streamed.last()==11&&spawnplan.selected.head==999);
 CHECK(plan_root_spawn_records(initial,completion,11,spawnplan,failure,&streamed));
 CHECK(streamed.pending()==0&&streamed.last()==12&&spawnplan.spawns.size()==1&&spawnplan.selected.rows[0].uses==1&&spawnplan.selected.head==13);
 CHECK(!plan_root_spawn_records(initial,completion,11,spawnplan,failure,&streamed));
 BirthTracker bypass;CHECK(bypass.begin(scope,birth_catalog,10));CHECK(!plan_root_spawn_records(initial,spawnrange,10,spawnplan,failure,&bypass));
 BirthTracker excluded;CHECK(excluded.begin(scope,birth_catalog,10));ready.domain=ObjectDomain::Personal;ready.state.parent_life=300;ready.state.pose={};ready.spawn_bundle.clear();CHECK(encode_classified_ready(ready,readybytes));
 auto excludedrange=completion;excludedrange.records={{11,JournalKind::RegistryAdd,100,0,{1,2}},{12,JournalKind::SelectedReady,100,0,readybytes}};excludedrange.head=12;
 CHECK(plan_root_spawn_records(initial,excludedrange,10,spawnplan,failure,&excluded));CHECK(excluded.pending()==0&&spawnplan.spawns.empty()&&spawnplan.selected.rows.empty()&&spawnplan.selected.processed==2);
 // Known excluded removals retire metadata, never common runtime objects.
 auto known_catalog=birth_catalog;known_catalog.push_back({40,3,400,ObjectDomain::Personal,"medkit",true});
 known_catalog.push_back({41,65535,401,ObjectDomain::OtherMap,"medkit",false});
 BirthTracker known_lives;CHECK(known_lives.begin(scope,known_catalog,10));
 CHECK(!known_lives.observe(scope,{11,JournalKind::RegistryAdd,400,0,{1,2}}));
 auto personal_state=d.state;personal_state.life=400;personal_state.parent_life=300;personal_state.pose={};
 CHECK(known_lives.repeat(scope,11,personal_state,ObjectDomain::Personal));
 CHECK(!known_lives.repeat(scope,12,personal_state,ObjectDomain::CommonItem));
 CHECK(!known_lives.observe(scope,{12,JournalKind::RegistryRemove,400,0,{1,1}}));
 CHECK(known_lives.observe(scope,{12,JournalKind::RegistryRemove,400,0,{1,2}})&&known_lives.retired(400)&&!known_lives.known(400));
 CHECK(!known_lives.repeat(scope,13,personal_state,ObjectDomain::Personal));
 CHECK(!known_lives.observe(scope,{13,JournalKind::RegistryAdd,400,0,{1,2}}));
 CHECK(known_lives.observe(scope,{13,JournalKind::RegistryRemove,401,0,{1,2}}));
 BirthTracker repeated;auto common_catalog=birth_catalog;common_catalog.push_back({9,65535,100,ObjectDomain::CommonItem,"medkit",true});
 CHECK(repeated.begin(scope,common_catalog,10));auto repeated_baseline=initial;repeated_baseline.rows={d.state};
 ready.domain=ObjectDomain::CommonItem;ready.state=d.state;ready.spawn_bundle=spawnbytes;CHECK(encode_classified_ready(ready,readybytes));
 coop_world_wire::JournalRange repeat_range{initial.checkpoint,11,{{11,JournalKind::SelectedReady,100,0,readybytes}}};
 CHECK(plan_root_spawn_records(repeated_baseline,repeat_range,10,spawnplan,failure,&repeated));CHECK(spawnplan.spawns.empty()&&spawnplan.repeated.size()==1&&spawnplan.selected.processed==1);
 CHECK(!repeated.observe(scope,{12,JournalKind::RegistryRemove,100,0,{1,2}})&&repeated.known(100));
 CHECK(repeated.parent(scope,12,100,0,200));auto moved=d.state;moved.parent_life=200;moved.pose={};
 CHECK(repeated.repeat(scope,13,moved,ObjectDomain::CommonItem));CHECK(!repeated.repeat(scope,14,d.state,ObjectDomain::CommonItem));
 // Removal followed by a bad record must not retire the externally held tracker.
 BirthTracker retire_batch;CHECK(retire_batch.begin(scope,known_catalog,10));
 coop_world_wire::JournalRange removal_range{initial.checkpoint,12,{{11,JournalKind::RegistryRemove,400,0,{1,2}},{12,JournalKind::RegistryRemove,401,0,{1,1}}}};
 CHECK(!plan_root_spawn_records(initial,removal_range,10,spawnplan,failure,&retire_batch)&&retire_batch.known(400)&&retire_batch.last()==10);
 removal_range.records[1].payload={1,2};CHECK(plan_root_spawn_records(initial,removal_range,10,spawnplan,failure,&retire_batch));CHECK(spawnplan.retired_excluded.size()==2&&retire_batch.retired(400)&&retire_batch.retired(401));
 // The client removes inherited actor inventory, but snapshot bindings retain
 // those identities. Neither their ID nor their old local life is free here.
 SnapshotBindings stale;CHECK(stale.begin(scope,{{0,65535,10,ObjectDomain::Actor,"actor",true},{74,0,11,ObjectDomain::Personal,"medkit",true}}));
 CHECK(stale.observe(0,65535,"actor",1));CHECK(stale.observe(74,0,"medkit",2));
 SnapshotID imported{75,65535,500,ObjectDomain::CommonItem,"medkit",true};
 CHECK(stale.contains_local(74)&&!stale.contains_local(75));CHECK(stale.preflight_materialized(scope,imported,0));
 CHECK(!stale.append_materialized(scope,imported,2,0)); // the former fabricated stand-in collides
 CHECK(stale.append_materialized(scope,imported,900,0)); // real monotonic registry life
 imported.local=74;imported.life=501;CHECK(!stale.preflight_materialized(scope,imported,0));
 CHECK(!stale.preflight_materialized({9,2,3},imported,0));
 CHECK(!stale.release_private_medkit(scope,500,10)&&!stale.release_private_medkit(scope,11,500));
 CHECK(stale.release_private_medkit(scope,11,10)&&!stale.contains_local(74)&&stale.complete());
 CHECK(stale.retire_materialized(scope,500,900,true)&&stale.complete());
 imported.local=76;imported.life=500;CHECK(stale.append_materialized(scope,imported,901,0));
 CHECK(stale.retire_materialized(scope,500,901)&&!stale.release_private_medkit(scope,500,10));
 CHECK(!stale.append_materialized(scope,imported,902,0));
 auto live_spawn=fresh;live_spawn.descriptor.domain=ObjectDomain::CommonCreature;
 auto& live_state=live_spawn.descriptor.state;live_state.section=1;live_state.health=1;live_state.uses=live_state.max_uses=0;live_state.condition=0;
 std::vector<uint8_t> live_bytes;CHECK(encode_spawn_bundle(live_spawn,live_bytes));
 coop_world_wire::JournalRange live_range{initial.checkpoint,11,{{11,JournalKind::Spawn,100,0,live_bytes}}};
 CHECK(plan_root_spawn_records(initial,live_range,10,spawnplan,failure)&&spawnplan.spawns.size()==1&&spawnplan.selected.rows[0].section==1);
 BirthTracker dog_lives;CHECK(dog_lives.begin(scope,{{9,65535,100,ObjectDomain::CommonCreature,"dog_weak",true}},10));
 auto live_baseline=initial;live_baseline.rows={live_state};live_range.records={{11,JournalKind::RegistryRemove,100,0,{1,1}}};
 CHECK(plan_root_spawn_records(live_baseline,live_range,10,spawnplan,failure,&dog_lives)&&spawnplan.removed_roots.size()==1&&spawnplan.selected.rows.empty()&&dog_lives.retired(100));
 std::vector<uint8_t> zero_health(6,0),completed_death(18,0);zero_health[0]=completed_death[0]=1;zero_health[1]=2;completed_death[1]=5;
 coop_world_wire::write32(completed_death.data()+6,5);coop_world_wire::put(completed_death.data()+10,6,8);
 live_range.head=12;live_range.records={{11,JournalKind::State,100,0,zero_health},{12,JournalKind::State,100,0,completed_death}};
 CHECK(plan_root_spawn_records(live_baseline,live_range,10,spawnplan,failure)&&spawnplan.selected.rows[0].dead&&spawnplan.selected.deaths.size()==1);
 live_range.head=11;live_range.records.pop_back();CHECK(!plan_root_spawn_records(live_baseline,live_range,10,spawnplan,failure)&&failure.error==SelectedReplayError::UnstableLife);
 std::printf("PASS selected spawn descriptor/admission/bundle: %u checks\n",checks);
}
