#pragma once
#include "coop_world_journal.h"
#include "coop_world_checkpoint.h"
namespace coop_world {
// One bootstrap's cursor. Bounded retention: eviction invalidates it, never ACKs it.
class BootstrapTail {
    uint64_t token_=0;
    coop_world_wire::SnapshotCheckpoint checkpoint_;
    uint64_t sent_=0,applied_=0;
public:
    BootstrapTail()=default;
    BootstrapTail(const BootstrapTail&)=delete;
    BootstrapTail& operator=(const BootstrapTail&)=delete;
    bool active()const{return token_!=0;}
    const coop_world_wire::SnapshotCheckpoint& checkpoint()const{return checkpoint_;}
    bool begin(Journal& journal,const coop_world_wire::SnapshotCheckpoint& checkpoint) {
        if(active() || !checkpoint.valid() || !(journal.scope()==checkpoint.scope) || journal.sequence()!=checkpoint.base_sequence)return false;
        uint64_t token=0,base=0;
        if(journal.pin(checkpoint.scope,token,base)!=JournalResult::Ok)return false;
        if(base!=checkpoint.base_sequence){journal.cancel(checkpoint.scope,token);return false;}
        token_=token;checkpoint_=checkpoint;sent_=applied_=base;return true;
    }
    bool valid(Journal& journal)const {
        if(!active())return false;
        JournalCursor cursor;
        return journal.cursor(checkpoint_.scope,token_,cursor)==JournalResult::Ok &&
            cursor.base==checkpoint_.base_sequence && cursor.sent==sent_ && cursor.applied==applied_;
    }
    uint64_t applied()const{return applied_;}
    // First fixed range only; call after its END has been queued successfully.
    bool sent(Journal& journal,uint64_t head) {
        if(!valid(journal) || sent_!=checkpoint_.base_sequence || head<sent_ || head>journal.sequence())return false;
        while(sent_<head) {
            if(journal.sent(checkpoint_.scope,token_,sent_+1)!=JournalResult::Ok)return false;
            ++sent_;
        }
        return true;
    }
    bool acknowledge(Journal& journal,uint64_t head) {
        if(!valid(journal) || head!=sent_)return false;
        const auto result=journal.acknowledge(checkpoint_.scope,token_,head);
        if(result!=JournalResult::Ok && result!=JournalResult::Duplicate)return false;
        applied_=head;return true;
    }
    // Stable, bounded copy to a fixed head; neither transport-send nor applied ACK.
    // Failed copies leave both caller outputs unchanged.
    bool copy(Journal& journal,uint64_t& head,std::vector<JournalRecord>& out)const {
        if(!valid(journal) || sent_!=checkpoint_.base_sequence || applied_!=checkpoint_.base_sequence)return false;
        const auto end=journal.sequence();
        const auto base=checkpoint_.base_sequence;
        const JournalLimits bounds;
        if(end<base || end-base>bounds.records)return false;
        std::vector<JournalRecord> result;size_t bytes=0;
        for(uint64_t n=0;n<end-base;++n) {
            JournalRecord record;
            if(journal.read(checkpoint_.scope,token_,base+n+1,record)!=JournalResult::Ok ||
                record.payload.size()>bounds.payload_bytes-bytes)return false;
            bytes+=record.payload.size();result.push_back(std::move(record));
        }
        if(!valid(journal))return false;
        head=end;out=std::move(result);return true;
    }
    void release(Journal& journal) {
        if(active())journal.cancel(checkpoint_.scope,token_);
        token_=0;checkpoint_={};sent_=applied_=0;
    }
};
}
