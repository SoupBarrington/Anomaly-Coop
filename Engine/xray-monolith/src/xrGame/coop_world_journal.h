#pragma once
#include "coop_world_registry.h"
#include <deque>
#include <vector>
#include <limits>
#include <utility>

// B1.2 component only: not yet connected to save, transport or import.
// Owned by map authority, all calls on its session thread. Never owned by
// temporary snapshot files/bindings. Call append only for committed mutations.
namespace coop_world
{
enum class JournalKind { Spawn, State, Parent, Destroy, RegistryAdd, RegistryRemove, RegistryParent, SelectedReady, ActorPickup, ActorDrop, CreatureOffline, StalkerVitals, StalkerPresence, BoundRemove, StalkerBirth, InventoryBirth, InventoryMove, InventoryContents, StorageBox, Squad, InventoryGroundPose, GroundPresence };
enum class JournalResult { Ok, Duplicate, Invalid, WrongScope, Unknown,
    Gap, Resnapshot, Exhausted, Full };
struct JournalRecord
{
    uint64_t sequence = 0;
    JournalKind kind = JournalKind::State;
    // COI2 host_life, NOT local u16 nor Registry::ObjectKey::id.
    uint64_t life = 0, parent_life = 0;
    std::vector<uint8_t> payload;
};
struct JournalLimits
{
    std::size_t records = 4096, payload_bytes = 4 * 1024 * 1024;
    std::size_t record_bytes = 64 * 1024, cursors = 10;
};
struct JournalCursor
{
    uint64_t base = 0, sent = 0, applied = 0;
    bool resnapshot = false;
};

class Journal
{
    Scope scope_;
    JournalLimits limits_;
    std::deque<JournalRecord> records_;
    std::map<uint64_t, JournalCursor> cursors_;
    uint64_t sequence_ = 0, next_cursor_ = 0;
    std::size_t bytes_ = 0;

    void discard_front()
    {
        const auto sequence = records_.front().sequence;
        bytes_ -= records_.front().payload.size();
        records_.pop_front();
        for (auto& cursor : cursors_)
            if (cursor.second.applied < sequence) cursor.second.resnapshot = true;
    }
    JournalResult find(const Scope& scope, uint64_t token, JournalCursor*& out)
    {
        if (!scope_.valid() || !(scope == scope_)) return JournalResult::WrongScope;
        const auto it = cursors_.find(token);
        if (it == cursors_.end()) return JournalResult::Unknown;
        out = &it->second;
        return out->resnapshot ? JournalResult::Resnapshot : JournalResult::Ok;
    }
public:
    explicit Journal(JournalLimits limits = {}) : limits_(limits) {}
    bool begin(const Scope& scope)
    {
        if (scope_.valid() || !scope.valid() || !limits_.records ||
            !limits_.payload_bytes || !limits_.record_bytes || !limits_.cursors) return false;
        scope_ = scope;
        return true;
    }
    void end()
    {
        records_.clear(); cursors_.clear(); bytes_ = 0; sequence_ = 0; scope_ = {};
        // Do not recycle cursor tokens: late cancellation must not cancel a new peer.
    }
    uint64_t sequence() const { return sequence_; }
    std::size_t size() const { return records_.size(); }
    std::size_t payload_bytes() const { return bytes_; }
    const Scope& scope() const { return scope_; }
    // Read-only diagnostic copy; never an ACK or a catch-up reader.
    bool latest(JournalRecord& out) const
    {
        if (records_.empty()) return false;
        out=records_.back(); return true;
    }

    JournalResult append(const Scope& scope, JournalKind kind, uint64_t life,
        uint64_t parent_life, const std::vector<uint8_t>& payload)
    {
        if (!scope_.valid() || !(scope == scope_)) return JournalResult::WrongScope;
        if (!life || parent_life == life ||
            (kind != JournalKind::Spawn && kind != JournalKind::State &&
             kind != JournalKind::Parent && kind != JournalKind::Destroy &&
             kind != JournalKind::RegistryAdd && kind != JournalKind::RegistryRemove &&
             kind != JournalKind::RegistryParent && kind != JournalKind::SelectedReady &&
             kind != JournalKind::ActorPickup && kind != JournalKind::ActorDrop && kind != JournalKind::CreatureOffline && kind != JournalKind::StalkerVitals && kind != JournalKind::StalkerPresence && kind != JournalKind::BoundRemove && kind != JournalKind::StalkerBirth && kind != JournalKind::InventoryBirth && kind != JournalKind::InventoryMove && kind != JournalKind::InventoryContents && kind != JournalKind::StorageBox && kind != JournalKind::Squad && kind != JournalKind::InventoryGroundPose && kind != JournalKind::GroundPresence) ||
            ((kind == JournalKind::ActorPickup || kind == JournalKind::ActorDrop) && !parent_life) ||
            ((kind != JournalKind::Spawn && kind != JournalKind::Parent && kind != JournalKind::RegistryParent && kind != JournalKind::RegistryRemove &&
              kind != JournalKind::ActorPickup && kind != JournalKind::ActorDrop && kind != JournalKind::BoundRemove && kind != JournalKind::InventoryBirth && kind != JournalKind::InventoryMove && kind != JournalKind::InventoryContents) && parent_life))
            return JournalResult::Invalid;
        if (sequence_ == (std::numeric_limits<uint64_t>::max)()) return JournalResult::Exhausted;
        // An unrecordable committed mutation still advances the stream. All old
        // snapshots become unusable; a NEW snapshot at this sequence can recover.
        if (payload.size() > limits_.record_bytes || payload.size() > limits_.payload_bytes)
        {
            ++sequence_;
            records_.clear(); bytes_ = 0;
            for (auto& cursor : cursors_) cursor.second.resnapshot = true;
            return JournalResult::Resnapshot;
        }
        JournalRecord record{sequence_ + 1, kind, life, parent_life, payload};
        // Allocate before modifying history. Allocation failure is fatal to the
        // caller's capture operation; it must never claim a successful checkpoint.
        records_.push_back(std::move(record));
        ++sequence_;
        while (records_.size() > limits_.records || payload.size() > limits_.payload_bytes - bytes_)
            discard_front();
        bytes_ += payload.size();
        return JournalResult::Ok;
    }

    // Pin only the CURRENT boundary, synchronously with a future consistent save.
    // This method itself neither saves nor establishes atomicity with the engine.
    JournalResult pin(const Scope& scope, uint64_t& token, uint64_t& base)
    {
        if (!scope_.valid() || !(scope == scope_)) return JournalResult::WrongScope;
        if (cursors_.size() >= limits_.cursors) return JournalResult::Full;
        if (next_cursor_ == (std::numeric_limits<uint64_t>::max)()) return JournalResult::Exhausted;
        const auto candidate = next_cursor_ + 1;
        cursors_.emplace(candidate, JournalCursor{sequence_, sequence_, sequence_, false});
        token = next_cursor_ = candidate; base = sequence_;
        return JournalResult::Ok;
    }
    JournalResult cancel(const Scope& scope, uint64_t token)
    {
        if (!scope_.valid() || !(scope == scope_)) return JournalResult::WrongScope;
        return cursors_.erase(token) ? JournalResult::Ok : JournalResult::Unknown;
    }
    JournalResult cursor(const Scope& scope, uint64_t token, JournalCursor& out)
    {
        JournalCursor* found = nullptr;
        const auto result = find(scope, token, found);
        if (found) out = *found;
        return result;
    }
    // Copies are stable across appends. No borrowed pointer into rolling storage.
    JournalResult read(const Scope& scope, uint64_t token, uint64_t sequence, JournalRecord& out)
    {
        JournalCursor* found = nullptr;
        const auto result = find(scope, token, found);
        if (result != JournalResult::Ok) return result;
        if (sequence <= found->base || sequence > sequence_) return JournalResult::Invalid;
        if (records_.empty() || sequence < records_.front().sequence) return JournalResult::Resnapshot;
        out = records_[static_cast<std::size_t>(sequence - records_.front().sequence)];
        return JournalResult::Ok;
    }
    // Call only AFTER the transport accepted this exact record. Retransmission
    // is allowed, skipping a record is not. ACK is applied, not merely received.
    JournalResult sent(const Scope& scope, uint64_t token, uint64_t sequence)
    {
        JournalCursor* found = nullptr;
        const auto result = find(scope, token, found);
        if (result != JournalResult::Ok) return result;
        if (sequence < found->base || sequence > sequence_) return JournalResult::Invalid;
        if (sequence <= found->sent) return JournalResult::Duplicate;
        if (sequence - found->sent != 1) return JournalResult::Gap;
        found->sent = sequence;
        return JournalResult::Ok;
    }
    JournalResult acknowledge(const Scope& scope, uint64_t token, uint64_t sequence)
    {
        JournalCursor* found = nullptr;
        const auto result = find(scope, token, found);
        if (result != JournalResult::Ok) return result;
        if (sequence < found->base || sequence > found->sent) return JournalResult::Invalid;
        if (sequence <= found->applied) return JournalResult::Duplicate;
        found->applied = sequence;
        return JournalResult::Ok;
    }
};
}
