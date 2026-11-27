#pragma once
#include "coop_selected_baseline.h"

namespace coop_world_wire
{
// Standalone B1.2 proposal, not a protocol-10 message. Byte/catalog agreement
// is not a proof of native/Lua atomicity and never grants MirrorReady.
class SnapshotBundleManifest
{
    CheckpointManifest files_;
    word baseline_size_=0,baseline_crc_=0;
    static bool consistent(const SnapshotCheckpoint& expected,const Pair& pair,
        const std::vector<byte>& bytes)
    {
        coop_world::SelectedBaseline baseline;
        std::vector<coop_world::SnapshotID> ids;
        if (!coop_world::decode_selected_baseline(bytes.data(),bytes.size(),baseline) ||
            !(baseline.checkpoint==expected) ||
            !coop_world::decode_snapshot_ids(pair.files[2].data(),pair.files[2].size(),ids)) return false;
        std::map<uint32_t,const coop_world::SelectedState*> rows;
        for (const auto& row:baseline.rows) rows.emplace(row.life,&row);
        coop_world::SelectedBaseline checked;
        auto read=[&](const coop_world::SnapshotID& id,coop_world::SelectedState& state) {
            const auto found=rows.find(id.life);
            if (found==rows.end()) return false;
            state=*found->second;return true;
        };
        // Reuse the authoritative selection rules: exactly common online
        // dog_weak/medkit, correct parent life and section, no extra rows.
        return coop_world::build_selected_baseline(expected,ids,read,checked) &&
            checked.rows.size()==baseline.rows.size();
    }
public:
    static constexpr size_t wire_bytes=4+CheckpointManifest::wire_bytes+8;
    static constexpr size_t baseline_limit=coop_world::selected_header_bytes+
        size_t(65535)*coop_world::selected_row_bytes;
    bool valid() const { return files_.valid(); }
    const SnapshotCheckpoint& checkpoint() const { return files_.checkpoint(); }
    word baseline_size() const { return baseline_size_; }
    bool capture(const SnapshotCheckpoint& expected,const Pair& pair,const std::vector<byte>& baseline)
    {
        if (valid() || baseline.size()>baseline_limit || !consistent(expected,pair,baseline)) return false;
        CheckpointManifest files;
        if (!files.capture(expected,pair)) return false;
        files_=files;baseline_size_=static_cast<word>(baseline.size());
        baseline_crc_=checksum(baseline.data(),baseline.size());return true;
    }
    bool encode(std::array<byte,wire_bytes>& out) const
    {
        if (!valid()) return false;
        std::array<byte,CheckpointManifest::wire_bytes> files{};
        if (!files_.encode(files)) return false;
        std::memcpy(out.data(),"CWB1",4);
        std::memcpy(out.data()+4,files.data(),files.size());
        write32(out.data()+4+files.size(),baseline_size_);
        write32(out.data()+8+files.size(),baseline_crc_);return true;
    }
    bool decode(const byte* data,size_t size)
    {
        if (valid() || !data || size!=wire_bytes || std::memcmp(data,"CWB1",4)) return false;
        CheckpointManifest files;
        if (!files.decode(data+4,CheckpointManifest::wire_bytes)) return false;
        const word length=read32(data+4+CheckpointManifest::wire_bytes);
        if (length<coop_world::selected_header_bytes || length>baseline_limit ||
            (length-coop_world::selected_header_bytes)%coop_world::selected_row_bytes) return false;
        files_=files;baseline_size_=length;
        baseline_crc_=read32(data+8+CheckpointManifest::wire_bytes);return true;
    }
    // Metadata decode alone is insufficient; call matches after ALL bytes
    // arrive, with the checkpoint expected by the owning connection.
    bool matches(const SnapshotCheckpoint& expected,const Pair& pair,const std::vector<byte>& baseline) const
    {
        return valid() && baseline.size()==baseline_size_ &&
            checksum(baseline.data(),baseline.size())==baseline_crc_ &&
            files_.matches(expected,pair) && consistent(expected,pair,baseline);
    }
    bool begin_files(Pair& out) const { return valid() && files_.begin_files(out); }
};
}
