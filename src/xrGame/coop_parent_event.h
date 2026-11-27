#pragma once
#include "coop_selected_baseline.h"
#include "coop_journal_transfer.h"
#include "coop_initial_pose.h"
namespace coop_world {
// One complete committed transition; independent of CJR2 window boundaries.
struct ParentEvent {
    uint32_t previous=0;
    SelectedState state;
};
constexpr size_t parent_event_bytes=5+selected_row_bytes;
inline bool parent_event_valid(const ParentEvent& e) {
    const auto& s=e.state;
    return s.valid() && s.section==2 && s.life!=e.previous && e.previous!=s.parent_life &&
        s.uses<=s.max_uses && s.condition>=0 && s.condition<=1 &&
        (s.parent_life || initial_pose_rigid(s.pose));
}
inline bool encode_parent_event(const ParentEvent& e,std::vector<uint8_t>& out) {
    if(!parent_event_valid(e))return false;
    std::vector<uint8_t> p(parent_event_bytes);p[0]=1;
    coop_world_wire::write32(p.data()+1,e.previous);
    if(!write_selected_state(e.state,p.data()+5))return false;
    out.swap(p);return true;
}
inline bool decode_parent_event(const JournalRecord& r,ParentEvent& out) {
    if(!r.sequence || !coop_world_wire::journal_record_shape(r) || r.kind!=JournalKind::Parent ||
        r.payload.size()!=parent_event_bytes || r.payload[0]!=1)return false;
    ParentEvent e;e.previous=coop_world_wire::read32(r.payload.data()+1);
    if(!read_selected_state(r.payload.data()+5,selected_row_bytes,e.state) ||
        !parent_event_valid(e) || e.state.life!=r.life || e.state.parent_life!=r.parent_life)return false;
    out=e;return true;
}
struct SelectedParentTransition {
    uint64_t sequence=0;
    SelectedState before,after;
};
}
