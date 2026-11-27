#pragma once
#include "coop_journal_transfer.h"

// CJR2 is a standalone successor envelope, not yet enabled in the session.
// Snapshot identity never changes: after is a separate exclusive lower bound.
namespace coop_world_wire {
constexpr size_t journal_window_header_bytes=56;
constexpr size_t journal_window_limit=journal_transfer_limit+8;
struct JournalWindow {
    SnapshotCheckpoint checkpoint;
    uint64_t after=0,head=0;
    std::vector<coop_world::JournalRecord> records;
};
inline bool journal_window_shape(const JournalWindow& window) {
    if(!window.checkpoint.valid() || window.after<window.checkpoint.base_sequence || window.head<window.after ||
        window.records.size()>journal_record_limit || window.head-window.after!=window.records.size())return false;
    size_t payload=0;
    for(size_t i=0;i<window.records.size();++i) {
        const auto& r=window.records[i];
        if(r.sequence!=window.after+i+1 || !journal_record_shape(r) || r.payload.size()>journal_payload_limit-payload)return false;
        payload+=r.payload.size();
    }
    return true;
}
inline bool encode_journal_window(const JournalWindow& window,std::vector<uint8_t>& out) {
    if(!journal_window_shape(window))return false;
    size_t size=journal_window_header_bytes+window.records.size()*journal_record_header_bytes;
    for(const auto& r:window.records)size+=r.payload.size();
    std::vector<uint8_t> bytes(size);
    std::memcpy(bytes.data(),"CJR2",4);
    std::array<uint8_t,journal_checkpoint_bytes> cp;encode_journal_checkpoint(window.checkpoint,cp);
    std::copy(cp.begin(),cp.end(),bytes.begin()+4);
    put(bytes.data()+36,window.after,8);put(bytes.data()+44,window.head,8);put(bytes.data()+52,window.records.size(),4);
    size_t pos=journal_window_header_bytes;
    for(const auto& r:window.records) {
        put(bytes.data()+pos,r.sequence,8);bytes[pos+8]=journal_kind_wire(r.kind);
        put(bytes.data()+pos+9,r.life,4);put(bytes.data()+pos+13,r.parent_life,4);put(bytes.data()+pos+17,r.payload.size(),4);
        pos+=journal_record_header_bytes;std::copy(r.payload.begin(),r.payload.end(),bytes.begin()+pos);pos+=r.payload.size();
    }
    out=std::move(bytes);return true;
}
inline bool decode_journal_window(const uint8_t* bytes,size_t size,const SnapshotCheckpoint& expected,
    uint64_t expected_after,JournalWindow& out) {
    if(!expected.valid() || expected_after<expected.base_sequence || !bytes || size<journal_window_header_bytes ||
        size>journal_window_limit || std::memcmp(bytes,"CJR2",4))return false;
    JournalWindow result;
    if(!decode_journal_checkpoint(bytes+4,journal_checkpoint_bytes,result.checkpoint) || !(result.checkpoint==expected))return false;
    result.after=get(bytes+36,8);result.head=get(bytes+44,8);const auto count=get(bytes+52,4);
    if(result.after!=expected_after || result.head<result.after || count>journal_record_limit || result.head-result.after!=count)return false;
    size_t pos=journal_window_header_bytes,payload=0;
    result.records.reserve(static_cast<size_t>(count));
    for(uint64_t i=0;i<count;++i) {
        if(size-pos<journal_record_header_bytes)return false;
        coop_world::JournalRecord r;r.sequence=get(bytes+pos,8);
        if(!journal_kind_decode(bytes[pos+8],r.kind))return false;
        r.life=get(bytes+pos+9,4);r.parent_life=get(bytes+pos+13,4);const auto length=get(bytes+pos+17,4);
        pos+=journal_record_header_bytes;
        if(r.sequence!=result.after+i+1 || !journal_record_shape(r) || length>journal_single_limit ||
            length>size-pos || length>journal_payload_limit-payload)return false;
        r.payload.assign(bytes+pos,bytes+pos+static_cast<size_t>(length));pos+=static_cast<size_t>(length);payload+=static_cast<size_t>(length);
        result.records.push_back(std::move(r));
    }
    if(pos!=size)return false;
    out=std::move(result);return true;
}
}

namespace coop_world {
// One outstanding fixed window. Capture does not mark transport accepted or applied.
// A new window starts at the last exact ACK, never at a newly invented snapshot base.
class JournalWindowCursor {
    uint64_t token_=0,applied_=0,sent_=0,offered_=0;
    bool pending_=false,queued_=false;
    coop_world_wire::SnapshotCheckpoint checkpoint_;
public:
    JournalWindowCursor()=default;
    JournalWindowCursor(const JournalWindowCursor&)=delete;
    JournalWindowCursor& operator=(const JournalWindowCursor&)=delete;
    bool active()const{return token_!=0;}
    bool pending()const{return pending_;}
    uint64_t applied()const{return applied_;}
    const coop_world_wire::SnapshotCheckpoint& checkpoint()const{return checkpoint_;}
    bool valid(Journal& journal)const {
        if(!active())return false;
        JournalCursor state;
        return journal.cursor(checkpoint_.scope,token_,state)==JournalResult::Ok &&
            state.base==checkpoint_.base_sequence && state.applied==applied_ && state.sent==sent_;
    }
    bool begin(Journal& journal,const coop_world_wire::SnapshotCheckpoint& cp) {
        if(active() || !cp.valid() || !(journal.scope()==cp.scope) || journal.sequence()!=cp.base_sequence)return false;
        uint64_t token=0,base=0;
        if(journal.pin(cp.scope,token,base)!=JournalResult::Ok)return false;
        if(base!=cp.base_sequence){journal.cancel(cp.scope,token);return false;}
        token_=token;checkpoint_=cp;applied_=sent_=offered_=base;pending_=queued_=false;return true;
    }
    bool capture(Journal& journal,coop_world_wire::JournalWindow& out) {
        if(!valid(journal) || pending_ || sent_!=applied_)return false;
        coop_world_wire::JournalWindow result;result.checkpoint=checkpoint_;result.after=applied_;result.head=journal.sequence();
        if(result.head<result.after || result.head-result.after>coop_world_wire::journal_record_limit)return false;
        size_t payload=0;
        for(uint64_t n=0;n<result.head-result.after;++n) {
            JournalRecord r;
            if(journal.read(checkpoint_.scope,token_,result.after+n+1,r)!=JournalResult::Ok ||
                !coop_world_wire::journal_record_shape(r) || r.payload.size()>coop_world_wire::journal_payload_limit-payload)return false;
            payload+=r.payload.size();result.records.push_back(std::move(r));
        }
        if(!valid(journal))return false;
        out=std::move(result);offered_=out.head;pending_=true;queued_=false;return true;
    }
    // Call only once the exact captured window was accepted by the transport.
    bool sent(Journal& journal,const coop_world_wire::SnapshotCheckpoint& cp,uint64_t after,uint64_t head) {
        if(!valid(journal) || !pending_ || !(cp==checkpoint_) || after!=applied_ || head!=offered_)return false;
        if(queued_)return true;
        while(sent_<head) {
            if(journal.sent(cp.scope,token_,sent_+1)!=JournalResult::Ok)return false;
            ++sent_;
        }
        queued_=true;return true;
    }
    // Receipt/partial ACK is not an applied boundary. Late ACKs never release a new window.
    bool acknowledge(Journal& journal,const coop_world_wire::SnapshotCheckpoint& cp,uint64_t after,uint64_t head) {
        if(!valid(journal) || !pending_ || !queued_ || !(cp==checkpoint_) || after!=applied_ || head!=offered_ || head!=sent_)return false;
        const auto result=journal.acknowledge(cp.scope,token_,head);
        if(result!=JournalResult::Ok && result!=JournalResult::Duplicate)return false;
        applied_=head;pending_=queued_=false;return true;
    }
    void release(Journal& journal) {
        if(active())journal.cancel(checkpoint_.scope,token_);
        token_=applied_=sent_=offered_=0;pending_=queued_=false;checkpoint_={};
    }
};
}
