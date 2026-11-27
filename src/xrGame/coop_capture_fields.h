#pragma once
#include "coop_selected_baseline.h"
#include "coop_capture_boundary.h"
#include "coop_stalker_vitals.h"
namespace coop_world
{
struct CapturedFields
{
    SnapshotID identity;
    std::array<uint8_t,selected_row_bytes> bytes{};
    const void* runtime=nullptr; // Comparison only, never dereferenced.
    std::vector<uint8_t> stalker_vitals; // Human vitals travel in the first journal window.
};

inline bool build_captured_baseline(const coop_world_wire::SnapshotCheckpoint& checkpoint,
    const std::vector<SnapshotID>& ids, const std::vector<CapturedFields>& captured, SelectedBaseline& out)
{
    std::map<uint32_t, const CapturedFields*> remaining;
    for (const auto& row : captured) {
        if (!row.stalker_vitals.empty()) continue;
        if (common_domain(row.identity.domain) && !remaining.emplace(row.identity.life, &row).second)
            return false;
    }

    auto read = [&](const SnapshotID& id, SelectedState& state) {
        const auto it = remaining.find(id.life);
        if (it == remaining.end())
            return false;
        const auto& row = *it->second;
        if (row.identity.local != id.local || row.identity.parent != id.parent ||
            row.identity.domain != id.domain || row.identity.section != id.section || !row.identity.online ||
            !read_selected_state(row.bytes.data(), row.bytes.size(), state))
            return false;
        remaining.erase(it);
        return true;
    };

    SelectedBaseline result;
    if (!build_selected_baseline(checkpoint, ids, read, result) || !remaining.empty())
        return false;
    out = std::move(result);
    return true;
}
}
