#pragma once
#include "coop_spawn_bundle.h"
#include "coop_birth_tracker.h"
#include "coop_journal_transfer.h"
namespace coop_world {
struct ClassifiedReady {
    ObjectDomain domain=ObjectDomain::Invalid;
    SelectedState state;
    std::vector<uint8_t> spawn_bundle;
};
// Candidate CRD1 payload for a NEW protocol. Not interchangeable with the
// protocol16 SelectedReady diagnostic row. Scope/sequence belong to CJR2.
inline bool encode_classified_ready(const ClassifiedReady& event,std::vector<uint8_t>& out)
{
    std::vector<uint8_t> body;
    if(common_domain(event.domain)) {
        // Complete native packet also carries host ID; provided by caller via
        // the CSP1 container, never inferred from life or a client's local ID.
        SelectedSpawnBundle bundle;
        if(!decode_spawn_bundle(event.spawn_bundle.data(),event.spawn_bundle.size(),bundle)||
            bundle.descriptor.domain!=event.domain)return false;
        std::array<uint8_t,selected_row_bytes> a{},b{};
        if(!write_selected_state(event.state,a.data())||!write_selected_state(bundle.descriptor.state,b.data())||a!=b)return false;
        body=event.spawn_bundle;
    } else {
        if((event.domain!=ObjectDomain::Personal&&event.domain!=ObjectDomain::OtherMap)||!event.spawn_bundle.empty()||
            !event.state.valid()||(event.domain==ObjectDomain::Personal&&!event.state.parent_life))return false;
        body.resize(selected_row_bytes);if(!write_selected_state(event.state,body.data()))return false;
    }
    std::vector<uint8_t> bytes={'C','R','D','1',static_cast<uint8_t>(event.domain)};
    bytes.insert(bytes.end(),body.begin(),body.end());out.swap(bytes);return true;
}
inline bool decode_classified_ready(const JournalRecord& record,ClassifiedReady& out)
{
    const auto& p=record.payload;
    if(!record.sequence||record.kind!=JournalKind::SelectedReady||!coop_world_wire::journal_record_shape(record)||
        record.parent_life||p.size()<5||p[0]!='C'||p[1]!='R'||p[2]!='D'||p[3]!='1')return false;
    ClassifiedReady event;event.domain=static_cast<ObjectDomain>(p[4]);
    if(common_domain(event.domain)) {
        SelectedSpawnBundle bundle;
        if(!decode_spawn_bundle(p.data()+5,p.size()-5,bundle)||bundle.descriptor.domain!=event.domain)return false;
        event.state=bundle.descriptor.state;event.spawn_bundle.assign(p.begin()+5,p.end());
    } else {
        if((event.domain!=ObjectDomain::Personal&&event.domain!=ObjectDomain::OtherMap)||
            !read_selected_state(p.data()+5,p.size()-5,event.state)||
            (event.domain==ObjectDomain::Personal&&!event.state.parent_life))return false;
    }
    if(event.state.life!=record.life)return false;
    out=std::move(event);return true;
}
// Commit the classification only after both wire validation and the pending
// lifetime check succeed. This is metadata admission, never a runtime ACK.
inline bool admit_classified_ready(const Scope& scope,const JournalRecord& record,
    BirthTracker& births,ClassifiedReady& out,bool& common)
{
    ClassifiedReady event;
    if(!decode_classified_ready(record,event))return false;
    BirthTracker next=births;bool selected=false;
    if(!next.finish(scope,record.sequence,event.state,event.domain,selected))return false;
    births=std::move(next);out=std::move(event);common=selected;return true;
}
}
