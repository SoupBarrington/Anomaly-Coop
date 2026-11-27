#include "coop_map_context.h"
#include "coop_world_scope_wire.h"
static void test_context()
{
    const Scope scope{123,1,1}, other{124,1,1};
    const ObjectKey key{scope,1,1};
    MapContext host;
    check(host.role()==MapRole::LocalStandalone && !host.scope().valid(),"initial role");
    check(host.begin_authority(scope) && !host.begin_authority(other),"authority reassignment accepted");
    check(host.bind(key,10)==BindResult::Bound,"authority bind");
    check(!host.authority_commit(2) && host.authority_commit(1) && !host.authority_commit(1),"authority journal order");
    host.peer_lost();uint16_t local=0;
    check(host.role()==MapRole::Authority && host.objects().resolve(key,local) && local==10 && host.applied_sequence()==1,"peer loss destroyed authority world");
    check(host.event_order(scope,2)==EventOrder::WrongRole && !host.commit_event(scope,2),"authority imported mirror event");
    host.begin_drain();
    check(!host.finish_drain() && !host.authority_commit(2),"live authority discarded");
    check(host.bind({scope,2,1},11)==BindResult::WrongScope && host.reparent(key,1)==ParentResult::WrongScope,"draining accepted mutations");
    check(host.erase(key,local)==EraseResult::Removed && host.finish_drain(),"authority teardown");
    check(host.role()==MapRole::LocalStandalone && host.applied_sequence()==0 && !host.scope().valid(),"teardown leaked metadata");
    puts("PASS authority survives peer loss and requires explicit drained shutdown");

    MapContext mirror;
    check(mirror.prepare_mirror(scope,50),"prepare mirror");
    check(!mirror.mirror_ready(scope,50) && mirror.event_order(scope,51)==EventOrder::SnapshotPending,"mirror ready before snapshot");
    check(!mirror.snapshot_applied(other,50) && !mirror.snapshot_applied(scope,49),"wrong snapshot cut accepted");
    check(mirror.bind(key,20)==BindResult::Bound && mirror.snapshot_applied(scope,50),"snapshot apply");
    check(mirror.event_order(scope,50)==EventOrder::Duplicate && mirror.event_order(scope,52)==EventOrder::Gap,"snapshot tail boundary");
    check(!mirror.commit_event(scope,52) && mirror.applied_sequence()==50,"gap advanced cursor");
    check(mirror.event_order(other,51)==EventOrder::WrongScope && !mirror.commit_event(other,51),"wrong world advanced cursor");
    check(!mirror.mirror_ready(scope,51) && mirror.commit_event(scope,51),"catchup gate");
    check(!mirror.mirror_ready(scope,50) && mirror.mirror_ready(scope,51),"wrong confirmation cut");
    check(mirror.role()==MapRole::MirrorReady && mirror.commit_event(scope,52),"live mirror event");
    check(!mirror.authority_commit(53) && !mirror.begin_authority(scope),"mirror self promoted");
    puts("PASS snapshot and contiguous journal gate mirror readiness");

    mirror.peer_lost();
    check(mirror.role()==MapRole::Draining && !mirror.commit_event(scope,53) && !mirror.finish_drain(),"lost mirror kept processing");
    check(mirror.erase(key,local)==EraseResult::Removed && mirror.finish_drain(),"mirror drain");
    check(mirror.prepare_mirror(other,0) && mirror.snapshot_applied(other,0),"fresh mirror");
    check(mirror.event_order(scope,1)==EventOrder::WrongScope && mirror.event_order(other,0)==EventOrder::Invalid,"old or wrapped event accepted");
    check(mirror.mirror_ready(other,0),"empty snapshot could not be ready");
    mirror.peer_lost();check(mirror.finish_drain(),"empty disconnect");
    check(mirror.prepare_mirror(scope,12),"prepare cancellation");
    mirror.peer_lost();check(mirror.finish_drain(),"cancel before snapshot blocked");
    puts("PASS cancellation, reconnection and old-world isolation");

    const auto last=(std::numeric_limits<uint64_t>::max)();
    check(mirror.prepare_mirror(scope,last-1) && mirror.snapshot_applied(scope,last-1),"last sequence snapshot");
    check(mirror.commit_event(scope,last) && mirror.mirror_ready(scope,last),"last sequence apply");
    check(mirror.event_order(scope,last)==EventOrder::Duplicate && mirror.event_order(scope,0)==EventOrder::Invalid && !mirror.commit_event(scope,0),"sequence wrapped");
    check(mirror.applied_sequence()==last,"overflow changed sequence");
    puts("PASS journal sequence overflow cannot restart at zero");

    const Scope asymmetric{0x0807060504030201ULL,0x0c0b0a09,0x100f0e0d};
    std::array<uint8_t,coop_world_wire::scope_bytes> bytes{};
    check(coop_world_wire::encode(asymmetric,bytes),"encode scope");
    for (std::size_t i=0;i<bytes.size();++i) check(bytes[i]==i+1,"scope wire endianness");
    Scope decoded=scope;
    check(coop_world_wire::decode(bytes.data(),bytes.size(),decoded) && decoded==asymmetric,"scope decode");
    for(std::size_t length=0;length<bytes.size();++length) {
        decoded=scope;
        check(!coop_world_wire::decode(bytes.data(),length,decoded) && decoded==scope,"truncated scope changed output");
    }
    check(!coop_world_wire::decode(bytes.data(),bytes.size()+1,decoded) && !coop_world_wire::decode(nullptr,bytes.size(),decoded),"invalid scope length/pointer");
    for(unsigned field=0;field<3;++field) {
        auto bad=bytes;
        const unsigned begin=field==0?0:field==1?8:12, end=field==0?8:field==1?12:16;
        for(unsigned i=begin;i<end;++i) bad[i]=0;
        decoded=scope;
        check(!coop_world_wire::decode(bad.data(),bad.size(),decoded) && decoded==scope,"zero scope component accepted");
    }
    auto unchanged=bytes;check(!coop_world_wire::encode(Scope{},bytes) && bytes==unchanged,"bad encode changed output");
    puts("PASS scope wire fixed byte order, exact lengths and invalid fields");

    coop_world_wire::Checkpoint checkpoint{asymmetric,0x1817161514131211ULL}, parsed{scope,77};
    std::array<uint8_t,coop_world_wire::checkpoint_bytes> marker{};
    check(coop_world_wire::encode(checkpoint,marker),"checkpoint encode");
    for(std::size_t i=0;i<marker.size();++i) check(marker[i]==i+1,"checkpoint wire endianness");
    check(coop_world_wire::decode(marker.data(),marker.size(),parsed) && parsed.scope==asymmetric && parsed.sequence==checkpoint.sequence,"checkpoint decode");
    for(std::size_t length=0;length<marker.size();++length) {
        parsed={scope,77};
        check(!coop_world_wire::decode(marker.data(),length,parsed) && parsed.scope==scope && parsed.sequence==77,"truncated marker changed output");
    }
    check(!coop_world_wire::decode(marker.data(),marker.size()+1,parsed),"trailing marker bytes");
    checkpoint.sequence=0;
    check(coop_world_wire::encode(checkpoint,marker) && coop_world_wire::decode(marker.data(),marker.size(),parsed) && parsed.sequence==0,"initial snapshot sequence zero rejected");
    puts("PASS snapshot checkpoint codec and atomic rejection");
}
