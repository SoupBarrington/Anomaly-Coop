#pragma once
#include "coop_world_journal.h"
#include "coop_world_checkpoint.h"
#include <algorithm>

// Standalone candidate envelope, not a protocol-11 message. Received != applied.
// Payloads remain opaque here: consumers must validate each operation before use.
namespace coop_world_wire {
constexpr size_t journal_checkpoint_bytes=32;
inline bool encode_journal_checkpoint(const SnapshotCheckpoint& cp,std::array<uint8_t,journal_checkpoint_bytes>& out) {
    if(!cp.valid())return false;
    std::array<uint8_t,scope_bytes> scope;encode(cp.scope,scope);std::copy(scope.begin(),scope.end(),out.begin());
    put(out.data()+16,cp.snapshot_id,8);put(out.data()+24,cp.base_sequence,8);return true;
}
inline bool decode_journal_checkpoint(const uint8_t* bytes,size_t size,SnapshotCheckpoint& out) {
    if(!bytes || size!=journal_checkpoint_bytes)return false;
    SnapshotCheckpoint cp;if(!decode(bytes,scope_bytes,cp.scope))return false;
    cp.snapshot_id=get(bytes+16,8);cp.base_sequence=get(bytes+24,8);if(!cp.valid())return false;
    out=cp;return true;
}
constexpr size_t journal_header_bytes=48,journal_record_header_bytes=21;
constexpr size_t journal_record_limit=4096,journal_payload_limit=4*1024*1024,journal_single_limit=64*1024;
constexpr size_t journal_transfer_limit=journal_header_bytes+journal_record_limit*journal_record_header_bytes+journal_payload_limit;
struct JournalRange {
    SnapshotCheckpoint checkpoint;
    uint64_t head=0;
    std::vector<coop_world::JournalRecord> records;
};
inline uint8_t journal_kind_wire(coop_world::JournalKind kind) {
    using K=coop_world::JournalKind;
    switch(kind){case K::Spawn:return 1;case K::State:return 2;case K::Parent:return 3;case K::Destroy:return 4;
    case K::RegistryAdd:return 5;case K::RegistryRemove:return 6;case K::RegistryParent:return 7;case K::SelectedReady:return 8;
    case K::ActorPickup:return 9;case K::ActorDrop:return 10;case K::CreatureOffline:return 11;case K::StalkerVitals:return 12;case K::StalkerPresence:return 13;case K::BoundRemove:return 14;case K::StalkerBirth:return 15;case K::InventoryBirth:return 16;case K::InventoryMove:return 17;case K::InventoryContents:return 18;case K::StorageBox:return 19;case K::Squad:return 20;case K::InventoryGroundPose:return 21;case K::GroundPresence:return 22;}
    return 0;
}
inline bool journal_kind_decode(uint8_t byte,coop_world::JournalKind& kind) {
    using K=coop_world::JournalKind;
    switch(byte){case 1:kind=K::Spawn;break;case 2:kind=K::State;break;case 3:kind=K::Parent;break;case 4:kind=K::Destroy;break;
    case 5:kind=K::RegistryAdd;break;case 6:kind=K::RegistryRemove;break;case 7:kind=K::RegistryParent;break;case 8:kind=K::SelectedReady;break;
    case 9:kind=K::ActorPickup;break;case 10:kind=K::ActorDrop;break;case 11:kind=K::CreatureOffline;break;case 12:kind=K::StalkerVitals;break;case 13:kind=K::StalkerPresence;break;case 14:kind=K::BoundRemove;break;case 15:kind=K::StalkerBirth;break;case 16:kind=K::InventoryBirth;break;case 17:kind=K::InventoryMove;break;case 18:kind=K::InventoryContents;break;case 19:kind=K::StorageBox;break;case 20:kind=K::Squad;break;case 21:kind=K::InventoryGroundPose;break;case 22:kind=K::GroundPresence;break;default:return false;}
    return true;
}
inline bool journal_record_shape(const coop_world::JournalRecord& r) {
    using K=coop_world::JournalKind;
    return journal_kind_wire(r.kind)!=0 && r.life && r.life<=UINT32_MAX && r.parent_life<=UINT32_MAX && r.life!=r.parent_life &&
        ((r.kind==K::ActorPickup || r.kind==K::ActorDrop) ? r.parent_life!=0 :
         !r.parent_life || r.kind==K::Spawn || r.kind==K::Parent || r.kind==K::RegistryParent || r.kind==K::RegistryRemove || r.kind==K::BoundRemove || r.kind==K::InventoryBirth || r.kind==K::InventoryMove || r.kind==K::InventoryContents) && r.payload.size()<=journal_single_limit;
}
inline bool encode_journal_range(const JournalRange& range,std::vector<uint8_t>& out) {
    if(!range.checkpoint.valid() || range.head<range.checkpoint.base_sequence || range.records.size()>journal_record_limit ||
        range.head-range.checkpoint.base_sequence!=range.records.size())return false;
    size_t payload=0;
    for(size_t i=0;i<range.records.size();++i) {
        const auto& r=range.records[i];
        if(r.sequence!=range.checkpoint.base_sequence+i+1 || !journal_record_shape(r) || r.payload.size()>journal_payload_limit-payload)return false;
        payload+=r.payload.size();
    }
    std::vector<uint8_t> bytes(journal_header_bytes+range.records.size()*journal_record_header_bytes+payload);
    std::memcpy(bytes.data(),"CJR1",4);std::array<uint8_t,scope_bytes> scope;encode(range.checkpoint.scope,scope);
    std::copy(scope.begin(),scope.end(),bytes.begin()+4);
    put(bytes.data()+20,range.checkpoint.snapshot_id,8);put(bytes.data()+28,range.checkpoint.base_sequence,8);
    put(bytes.data()+36,range.head,8);put(bytes.data()+44,range.records.size(),4);
    size_t pos=journal_header_bytes;
    for(const auto& r:range.records) {
        put(bytes.data()+pos,r.sequence,8);bytes[pos+8]=journal_kind_wire(r.kind);
        put(bytes.data()+pos+9,r.life,4);put(bytes.data()+pos+13,r.parent_life,4);put(bytes.data()+pos+17,r.payload.size(),4);
        pos+=journal_record_header_bytes;std::copy(r.payload.begin(),r.payload.end(),bytes.begin()+pos);pos+=r.payload.size();
    }
    out=std::move(bytes);return true;
}
inline bool decode_journal_range(const uint8_t* bytes,size_t size,const SnapshotCheckpoint& expected,JournalRange& out) {
    if(!expected.valid() || !bytes || size<journal_header_bytes || size>journal_transfer_limit || std::memcmp(bytes,"CJR1",4))return false;
    JournalRange result;
    if(!decode(bytes+4,scope_bytes,result.checkpoint.scope))return false;
    result.checkpoint.snapshot_id=get(bytes+20,8);result.checkpoint.base_sequence=get(bytes+28,8);
    result.head=get(bytes+36,8);const auto count=get(bytes+44,4);
    if(!(result.checkpoint==expected) || result.head<expected.base_sequence || count>journal_record_limit || result.head-expected.base_sequence!=count)return false;
    size_t pos=journal_header_bytes,payload=0;
    result.records.reserve(static_cast<size_t>(count));
    for(uint64_t i=0;i<count;++i) {
        if(size-pos<journal_record_header_bytes)return false;
        coop_world::JournalRecord r;r.sequence=get(bytes+pos,8);
        if(!journal_kind_decode(bytes[pos+8],r.kind))return false;
        r.life=get(bytes+pos+9,4);r.parent_life=get(bytes+pos+13,4);const auto length=get(bytes+pos+17,4);
        pos+=journal_record_header_bytes;
        if(r.sequence!=expected.base_sequence+i+1 || !journal_record_shape(r) || length>journal_single_limit ||
            length>size-pos || length>journal_payload_limit-payload)return false;
        r.payload.assign(bytes+pos,bytes+pos+static_cast<size_t>(length));pos+=static_cast<size_t>(length);payload+=static_cast<size_t>(length);
        result.records.push_back(std::move(r));
    }
    if(pos!=size)return false;
    out=std::move(result);return true;
}
class JournalRangeReceiver {
    SnapshotCheckpoint expected_;
    size_t size_=0;uint32_t crc_=0;
    bool begun_=false,failed_=false,complete_=false;
    std::vector<uint8_t> bytes_;
    bool reject(){failed_=true;complete_=false;return false;}
public:
    void clear(){*this=JournalRangeReceiver{};}
    bool complete()const{return complete_;}
    bool failed()const{return failed_;}
    size_t received()const{return bytes_.size();}
    bool begin(const SnapshotCheckpoint& expected,size_t size,uint32_t crc) {
        if(failed_ || begun_ || !expected.valid() || size<journal_header_bytes || size>journal_transfer_limit)return reject();
        expected_=expected;size_=size;crc_=crc;begun_=true;return true;
    }
    bool append(size_t offset,const uint8_t* bytes,size_t size) {
        if(failed_ || !begun_ || complete_ || !bytes || !size || size>4096 || offset>bytes_.size())return reject();
        if(offset<bytes_.size()) {
            if(size>bytes_.size()-offset || !std::equal(bytes,bytes+size,bytes_.begin()+offset))return reject();
            return true; // Exact earlier bytes only; never extends a duplicate chunk.
        }
        if(size>size_-bytes_.size())return reject();
        bytes_.insert(bytes_.end(),bytes,bytes+size);return true;
    }
    bool finish(JournalRange& out) {
        if(failed_ || !begun_ || complete_ || bytes_.size()!=size_ || checksum(bytes_.data(),bytes_.size())!=crc_)return reject();
        JournalRange result;
        if(!decode_journal_range(bytes_.data(),bytes_.size(),expected_,result))return reject();
        out=std::move(result);complete_=true;return true;
    }
};
}
