#pragma once
#include "coop_world_protocol.h"
#include "coop_world_scope_wire.h"
#include <utility>

// Proposed B1.2 envelope, NOT a protocol-10 message. This binds bytes to a
// checkpoint; it cannot prove that engine capture was atomic or complete.
namespace coop_world_wire
{
struct SnapshotCheckpoint
{
    coop_world::Scope scope;
    uint64_t snapshot_id = 0, base_sequence = 0;
    bool valid() const { return scope.valid() && snapshot_id != 0; }
    bool operator==(const SnapshotCheckpoint& other) const
    {
        return scope == other.scope && snapshot_id == other.snapshot_id &&
            base_sequence == other.base_sequence;
    }
};

class CheckpointManifest
{
    // Magic, Scope, snapshot id, journal base, existing three-file manifest.
    static constexpr size_t prefix = 4 + scope_bytes + 8 + 8;
    static constexpr size_t name_bytes = 42;
    static constexpr size_t file_manifest_bytes = manifest_prefix + name_bytes;
    SnapshotCheckpoint checkpoint_;
    std::array<byte, file_manifest_bytes> files_{};
public:
    static constexpr size_t wire_bytes = prefix + file_manifest_bytes;
    const SnapshotCheckpoint& checkpoint() const { return checkpoint_; }
    bool valid() const { return checkpoint_.valid(); }

    bool capture(const SnapshotCheckpoint& checkpoint, const Pair& pair)
    {
        if (valid() || !checkpoint.valid()) return false;
        // Do not call Pair::manifest on an unterminated externally built name.
        if (pair.basename[name_bytes] != 0 || !valid_basename(pair.basename, name_bytes)) return false;
        std::array<byte, file_manifest_bytes> files{};
        size_t length = 0;
        if (!pair.manifest(files.data(), length) || length != files.size()) return false;
        files_ = files; checkpoint_ = checkpoint;
        return true;
    }
    bool encode(std::array<byte, wire_bytes>& out) const
    {
        if (!valid()) return false;
        std::array<byte, scope_bytes> scope;
        if (!coop_world_wire::encode(checkpoint_.scope, scope)) return false;
        std::memcpy(out.data(), "CWC1", 4);
        std::memcpy(out.data() + 4, scope.data(), scope.size());
        put(out.data() + 4 + scope_bytes, checkpoint_.snapshot_id, 8);
        put(out.data() + 4 + scope_bytes + 8, checkpoint_.base_sequence, 8);
        std::memcpy(out.data() + prefix, files_.data(), files_.size());
        return true;
    }
    bool decode(const byte* data, size_t size)
    {
        if (valid() || !data || size != wire_bytes || std::memcmp(data, "CWC1", 4)) return false;
        SnapshotCheckpoint checkpoint;
        if (!coop_world_wire::decode(data + 4, scope_bytes, checkpoint.scope)) return false;
        checkpoint.snapshot_id = get(data + 4 + scope_bytes, 8);
        checkpoint.base_sequence = get(data + 4 + scope_bytes + 8, 8);
        Pair validation;
        if (!checkpoint.valid() || !validation.begin(data + prefix, file_manifest_bytes)) return false;
        std::memcpy(files_.data(), data + prefix, files_.size());
        checkpoint_ = checkpoint;
        return true;
    }
    // Only publish a receiver Pair after the entire metadata has been accepted.
    bool begin_files(Pair& out) const
    {
        if (!valid() || out.begun || out.complete) return false;
        for (const auto& file : out.files) if (!file.empty()) return false;
        Pair parsed;
        if (!parsed.begin(files_.data(), files_.size())) return false;
        out = std::move(parsed);
        return true;
    }
    bool matches(const SnapshotCheckpoint& expected, const Pair& pair) const
    {
        if (!valid() || !(expected == checkpoint_)) return false;
        CheckpointManifest actual;
        return actual.capture(expected, pair) && actual.files_ == files_;
    }
};
}
