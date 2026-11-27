#pragma once
#include "coop_world_registry.h"
#include <limits>

namespace coop_world
{
enum class MapRole { LocalStandalone, Authority, MirrorPreparing, MirrorReady, Draining };
enum class EventOrder { Next, Duplicate, WrongScope, WrongRole, SnapshotPending, Gap, Invalid };

// One context per loaded common map, not per TCP peer or snapshot transfer.
// Main/map thread only. This gate does not authenticate packets or apply engine objects.
class MapContext
{
    Registry registry_;
    Scope scope_;
    MapRole role_ = MapRole::LocalStandalone;
    uint64_t applied_ = 0;
    uint64_t snapshot_cut_ = 0;
    bool snapshot_applied_ = false;

    bool begin(const Scope& scope, MapRole role, uint64_t cut)
    {
        if (role_ != MapRole::LocalStandalone || !registry_.begin(scope)) return false;
        scope_ = scope; role_ = role; applied_ = snapshot_cut_ = cut;
        snapshot_applied_ = role == MapRole::Authority;
        return true;
    }
public:
    explicit MapContext(std::size_t capacity = 65535) : registry_(capacity) {}
    MapRole role() const { return role_; }
    Scope scope() const { return scope_; }
    uint64_t applied_sequence() const { return applied_; }
    const Registry& objects() const { return registry_; }
    bool begin_authority(const Scope& scope) { return begin(scope, MapRole::Authority, 0); }
    bool prepare_mirror(const Scope& scope, uint64_t cut) { return begin(scope, MapRole::MirrorPreparing, cut); }

    // For snapshot import or authoritative spawn. Journal spawns must first pass
    // event_order, then bind, then commit_event after successful engine application.
    BindResult bind(const ObjectKey& key, uint16_t local, const ObjectKey* parent = nullptr)
    {
        if (role_ == MapRole::LocalStandalone || role_ == MapRole::Draining) return BindResult::WrongScope;
        return registry_.bind(key, local, parent);
    }
    ParentResult reparent(const ObjectKey& key, uint64_t revision, const ObjectKey* parent = nullptr)
    {
        if (role_ == MapRole::LocalStandalone || role_ == MapRole::Draining) return ParentResult::WrongScope;
        return registry_.reparent(key, revision, parent);
    }
    EraseResult erase(const ObjectKey& key, uint16_t& local) { return registry_.erase(key, local); }

    bool snapshot_applied(const Scope& scope, uint64_t cut)
    {
        if (role_ != MapRole::MirrorPreparing || !(scope == scope_) || cut != snapshot_cut_) return false;
        snapshot_applied_ = true;
        return true;
    }
    EventOrder event_order(const Scope& scope, uint64_t sequence) const
    {
        if (!(scope == scope_)) return EventOrder::WrongScope;
        if (role_ != MapRole::MirrorPreparing && role_ != MapRole::MirrorReady) return EventOrder::WrongRole;
        if (!snapshot_applied_) return EventOrder::SnapshotPending;
        if (!sequence) return EventOrder::Invalid;
        if (sequence <= applied_) return EventOrder::Duplicate;
        return sequence - applied_ == 1 ? EventOrder::Next : EventOrder::Gap;
    }
    bool commit_event(const Scope& scope, uint64_t sequence)
    {
        if (event_order(scope, sequence) != EventOrder::Next) return false;
        applied_ = sequence; return true;
    }
    bool mirror_ready(const Scope& scope, uint64_t confirmed_through)
    {
        if (role_ != MapRole::MirrorPreparing || !(scope == scope_) || !snapshot_applied_ ||
            confirmed_through < snapshot_cut_ || confirmed_through != applied_) return false;
        role_ = MapRole::MirrorReady; return true;
    }
    // Called only after recording the corresponding engine change in the journal.
    bool authority_commit(uint64_t sequence)
    {
        if (role_ != MapRole::Authority || applied_ == (std::numeric_limits<uint64_t>::max)() ||
            sequence <= applied_ || sequence - applied_ != 1) return false;
        applied_ = sequence; return true;
    }
    void begin_drain()
    {
        if (role_ != MapRole::LocalStandalone) role_ = MapRole::Draining;
    }
    void peer_lost()
    {
        // An authority survives a peer leaving. A mirror cannot keep simulating
        // the common world or become authority just because its connection died.
        if (role_ == MapRole::MirrorPreparing || role_ == MapRole::MirrorReady) begin_drain();
    }
    bool finish_drain()
    {
        if (role_ != MapRole::Draining || !registry_.end()) return false;
        scope_ = Scope{}; role_ = MapRole::LocalStandalone;
        applied_ = snapshot_cut_ = 0; snapshot_applied_ = false;
        return true;
    }
};
}
