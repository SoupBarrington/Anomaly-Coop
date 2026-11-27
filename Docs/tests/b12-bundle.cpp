#include "coop_snapshot_bundle.h"
#include "coop_bundle_transfer.h"
#include <cstdio>
#include <cstdlib>
using namespace coop_world_wire;
using namespace coop_world;
unsigned checks=0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL %d: %s\n",__LINE__,#x);std::exit(1); } } while(0)
SelectedBaseline selected_baseline;
std::vector<byte> selected_baseline_bytes;
bool selected_baseline_valid=false,selected_bundle_valid=false;
SnapshotBundleManifest selected_bundle;
std::array<byte,SnapshotBundleManifest::wire_bytes> selected_bundle_bytes{};
template<size_t N> void xr_strcpy(char (&dest)[N],const char* source) { strcpy_s(dest,N,source); }
#include "b12-bundle-native.h"
int main()
{
    Pair pair;std::memcpy(pair.basename,"coop_boot_0123456789abcdef0123456789abcdef",43);
    pair.files[0].resize(13,1);pair.files[1]={2,3};
    std::vector<SnapshotID> ids={{1,65535,10,ObjectDomain::CommonCreature,"dog_weak",true},
        {2,1,20,ObjectDomain::CommonItem,"medkit",true}};
    CHECK(encode_snapshot_ids(ids,pair.files[2]));
    SnapshotCheckpoint cp{{11,1,1},7,0};
    SelectedBaseline state;state.checkpoint=cp;
    SelectedState dog;dog.life=10;dog.section=1;dog.health=1;
    SelectedState medkit;medkit.life=20;medkit.parent_life=10;medkit.section=2;medkit.condition=.7f;medkit.uses=1;medkit.max_uses=2;
    state.rows={dog,medkit};std::vector<byte> baseline;CHECK(encode_selected_baseline(state,baseline));
    SnapshotBundleManifest manifest;CHECK(manifest.capture(cp,pair,baseline));
    CHECK(!manifest.capture(cp,pair,baseline));CHECK(manifest.matches(cp,pair,baseline));
    std::array<byte,SnapshotBundleManifest::wire_bytes> wire{};CHECK(manifest.encode(wire));
    SnapshotBundleManifest received;CHECK(received.decode(wire.data(),wire.size()));
    CHECK(received.matches(cp,pair,baseline));CHECK(received.baseline_size()==baseline.size());
    CHECK(!received.decode(wire.data(),wire.size()));
    for(size_t n=0;n<wire.size();++n) {
        auto bad=wire;bad[n]^=1;SnapshotBundleManifest changed;
        CHECK(!changed.decode(bad.data(),bad.size()) || !changed.matches(cp,pair,baseline));
    }
    for(size_t n=0;n<wire.size();++n) { SnapshotBundleManifest bad;CHECK(!bad.decode(wire.data(),n) && !bad.valid()); }
    for(size_t n=0;n<baseline.size();++n) {
        auto bad=baseline;bad[n]^=1;CHECK(!received.matches(cp,pair,bad));
    }
    for(unsigned i=0;i<file_count;++i) {
        auto bad=pair;bad.files[i][0]^=1;CHECK(!received.matches(cp,bad,baseline));
        bad=pair;bad.files[i].push_back(0);CHECK(!received.matches(cp,bad,baseline));
    }
    for(unsigned i=0;i<5;++i) {
        auto bad=cp;
        if(i==0)++bad.scope.session;else if(i==1)++bad.scope.map;else if(i==2)++bad.scope.authority_epoch;
        else if(i==3)++bad.snapshot_id;else ++bad.base_sequence;
        CHECK(!received.matches(bad,pair,baseline));
        auto changed=state;changed.checkpoint=bad;std::vector<byte> bytes;CHECK(encode_selected_baseline(changed,bytes));
        SnapshotBundleManifest rejected;CHECK(!rejected.capture(cp,pair,bytes) && !rejected.valid());
        auto forged=wire;
        write32(forged.data()+4+CheckpointManifest::wire_bytes,static_cast<word>(bytes.size()));
        write32(forged.data()+8+CheckpointManifest::wire_bytes,checksum(bytes.data(),bytes.size()));
        SnapshotBundleManifest receiver;CHECK(receiver.decode(forged.data(),forged.size()));
        CHECK(!receiver.matches(cp,pair,bytes));
    }
    // Recomputed CRC is not enough: reject syntactically valid but mismatched catalog rows.
    for(unsigned i=0;i<6;++i) {
        auto changed=state;
        if(i==0)changed.rows.pop_back();
        if(i==1){auto extra=medkit;extra.life=30;changed.rows.push_back(extra);}
        if(i==2)changed.rows[1].life=21;
        if(i==3)changed.rows[1].parent_life=0;
        if(i==4){changed.rows[0]=medkit;changed.rows[0].life=10;changed.rows[0].parent_life=0;}
        if(i==5)changed.rows.clear();
        std::vector<byte> bytes;CHECK(encode_selected_baseline(changed,bytes));
        SnapshotBundleManifest rejected;CHECK(!rejected.capture(cp,pair,bytes) && !rejected.valid());
        auto forged=wire;
        write32(forged.data()+4+CheckpointManifest::wire_bytes,static_cast<word>(bytes.size()));
        write32(forged.data()+8+CheckpointManifest::wire_bytes,checksum(bytes.data(),bytes.size()));
        SnapshotBundleManifest receiver;CHECK(receiver.decode(forged.data(),forged.size()));
        CHECK(!receiver.matches(cp,pair,bytes));
    }
    auto private_ids=ids;private_ids[1].online=false;auto other=pair;CHECK(encode_snapshot_ids(private_ids,other.files[2]));
    SnapshotBundleManifest offline;CHECK(!offline.capture(cp,other,baseline));
    Pair output;CHECK(received.begin_files(output));CHECK(!received.begin_files(output));
    for(unsigned i=0;i<file_count;++i) {
        std::vector<byte> chunk(pair.files[i].size()+5);chunk[0]=static_cast<byte>(i);write32(chunk.data()+1,0);
        std::memcpy(chunk.data()+5,pair.files[i].data(),pair.files[i].size());CHECK(output.append(chunk.data(),chunk.size()));
    }
    CHECK(output.finish(0));CHECK(received.matches(cp,output,baseline));
    auto renamed=output;renamed.basename[10]='f';CHECK(!received.matches(cp,renamed,baseline));
    for(word size:{word(0),word(39),word(41),word(SnapshotBundleManifest::baseline_limit+1)}) {
        auto bad=wire;write32(bad.data()+4+CheckpointManifest::wire_bytes,size);
        SnapshotBundleManifest rejected;CHECK(!rejected.decode(bad.data(),bad.size()) && !rejected.valid());
    }
    auto empty=pair;CHECK(encode_snapshot_ids({},empty.files[2]));state.rows.clear();CHECK(encode_selected_baseline(state,baseline));
    SnapshotBundleManifest valid_empty;CHECK(valid_empty.capture(cp,empty,baseline));CHECK(valid_empty.matches(cp,empty,baseline));
    SnapshotBundleManifest rejected;CHECK(!rejected.decode(nullptr,wire.size()));CHECK(!rejected.decode(wire.data(),wire.size()+1));
    CHECK(!rejected.capture({},empty,baseline));auto badname=empty;badname.basename[42]='x';CHECK(!rejected.capture(cp,badname,baseline));
    CHECK(!rejected.valid());CHECK(rejected.decode(wire.data(),wire.size())); // failure did not poison reuse
    SnapshotBundleManifest invalid;auto sentinel=wire;
    CHECK(!invalid.encode(sentinel) && sentinel==wire);
    Pair dirty;dirty.files[1]={9};CHECK(!received.begin_files(dirty) && dirty.files[1]==std::vector<byte>{9});
    const char* name="coop_boot_0123456789abcdef0123456789abcdef";
    selected_baseline=state;selected_baseline_bytes=baseline;selected_baseline_valid=true;
    auto native=empty;native.basename[0]=0;
    CHECK(coop_world_seal_bundle(native,name) && selected_bundle_valid);
    CHECK(selected_bundle.matches(cp,native,baseline));
    SnapshotBundleManifest sealed;CHECK(sealed.decode(selected_bundle_bytes.data(),selected_bundle_bytes.size()));
    CHECK(sealed.matches(cp,native,baseline));
    selected_baseline_valid=false;CHECK(!coop_world_seal_bundle(native,name));
    CHECK(!selected_bundle_valid && !selected_bundle.valid() && native.files[0].empty() && !native.basename[0]);
    CHECK((selected_bundle_bytes==std::array<byte,SnapshotBundleManifest::wire_bytes>{}));
    selected_baseline_valid=true;native=empty;CHECK(!coop_world_seal_bundle(native,nullptr) && native.files[1].empty());
    native=empty;CHECK(!coop_world_seal_bundle(native,"bad") && !selected_bundle_valid);
    native=empty;++selected_baseline.checkpoint.snapshot_id;CHECK(!coop_world_seal_bundle(native,name));
    CHECK(native.files[2].empty() && !selected_bundle.valid());selected_baseline=state;
    native=empty;native.files[1].clear();CHECK(!coop_world_seal_bundle(native,name));
    native=empty;selected_baseline_bytes[0]^=1;CHECK(!coop_world_seal_bundle(native,name));
    selected_baseline_bytes=baseline;native=empty;CHECK(coop_world_seal_bundle(native,name));
    CHECK(selected_bundle.checkpoint()==cp); // failed previous attempt did not poison new capture
    std::array<byte,SnapshotBundleManifest::wire_bytes> exported{};std::vector<byte> exported_state;
    CHECK(coop_world_export_bundle(native,cp.scope,exported,exported_state) && exported_state==baseline);
    auto foreign_scope=cp.scope;++foreign_scope.authority_epoch;
    CHECK(!coop_world_export_bundle(native,foreign_scope,exported,exported_state));
    auto corrupted=native;corrupted.files[1][0]^=1;
    CHECK(!coop_world_export_bundle(corrupted,cp.scope,exported,exported_state));
    CHECK(exported==selected_bundle_bytes && exported_state==baseline);
    selected_bundle_valid=false;CHECK(!coop_world_export_bundle(native,cp.scope,exported,exported_state));selected_bundle_valid=true;
    std::array<byte,SnapshotBundleManifest::wire_bytes> transfer_wire{};
    CHECK(selected_bundle.encode(transfer_wire));
    auto send_files=[&](BundleReceiver& rx,Pair& target) {
        for(unsigned i=0;i<file_count;++i) {
            std::vector<byte> chunk(native.files[i].size()+5);chunk[0]=static_cast<byte>(i);
            std::memcpy(chunk.data()+5,native.files[i].data(),native.files[i].size());
            CHECK(rx.append(chunk.data(),chunk.size(),target));
        }
    };
    std::vector<byte> csb(baseline.size()+5);csb[0]=3;std::memcpy(csb.data()+5,baseline.data(),baseline.size());
    BundleReceiver rx;Pair incoming;CHECK(rx.begin(cp.scope,transfer_wire.data(),transfer_wire.size(),incoming));
    send_files(rx,incoming);CHECK(rx.append(csb.data(),csb.size(),incoming));CHECK(rx.finish(0,incoming));
    CHECK(rx.complete && rx.baseline==baseline);CHECK(!rx.finish(0,incoming));
    rx.clear();incoming.clear();CHECK(!rx.append(csb.data(),csb.size(),incoming) && rx.failed);
    CHECK(!rx.begin(cp.scope,transfer_wire.data(),transfer_wire.size(),incoming));
    for(unsigned mode=0;mode<9;++mode) {
        rx.clear();incoming.clear();CHECK(rx.begin(cp.scope,transfer_wire.data(),transfer_wire.size(),incoming));
        if(mode==0){CHECK(!rx.append(csb.data(),csb.size(),incoming));continue;}
        if(mode==1){CHECK(!rx.begin(cp.scope,transfer_wire.data(),transfer_wire.size(),incoming));continue;}
        send_files(rx,incoming);
        auto bad=csb;
        if(mode==2){CHECK(!rx.finish(0,incoming));continue;}
        if(mode==3)write32(bad.data()+1,1);
        if(mode==4)bad[0]=2;
        if(mode==5)bad.push_back(0);
        if(mode==6){bad.back()^=1;CHECK(rx.append(bad.data(),bad.size(),incoming));CHECK(!rx.finish(0,incoming));continue;}
        if(mode==7){CHECK(rx.append(bad.data(),bad.size(),incoming));CHECK(!rx.append(bad.data(),bad.size(),incoming));continue;}
        if(mode==8){CHECK(rx.append(bad.data(),bad.size(),incoming));CHECK(!rx.finish(1,incoming));continue;}
        CHECK(!rx.append(bad.data(),bad.size(),incoming));CHECK(rx.failed && !rx.complete);
    }
    rx.clear();incoming.clear();auto foreign=cp.scope;++foreign.session;
    CHECK(!rx.begin(foreign,transfer_wire.data(),transfer_wire.size(),incoming) && !incoming.begun);
    std::printf("PASS snapshot bundle: %u checks\n",checks);
}
