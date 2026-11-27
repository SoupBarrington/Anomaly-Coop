#pragma once
#include <cstdint>
#include <cstddef>
#include <map>
#include <set>

// Object identity for the common world, independent of process-local xrServer ids.
// All calls belong to the map/session thread. This class never allocates engine ids.
namespace coop_world
{
struct Scope
{
    uint64_t session = 0;
    uint32_t map = 0, authority_epoch = 0;
    bool valid() const { return session && map && authority_epoch; }
    bool operator==(const Scope& other) const
    { return session == other.session && map == other.map && authority_epoch == other.authority_epoch; }
};
struct ObjectKey
{
    Scope scope;
    uint32_t id = 0, incarnation = 0;
    bool valid() const { return scope.valid() && id && incarnation; }
};
enum class BindResult { Bound, Duplicate, WrongScope, Invalid, Stale, LiveConflict, LocalConflict, Full };
enum class EraseResult { Removed, Duplicate, WrongScope, Invalid, Stale, Unknown, HasChildren };
enum class ParentResult { Changed, Duplicate, WrongScope, Invalid, Stale, Unknown, Gap, Conflict, Cycle };

class Registry
{
    struct Entry
    {
        uint32_t incarnation;
        uint16_t local;
        uint32_t parent;
        bool live;
        uint64_t parent_revision;
        std::size_t children;
    };
    Scope scope_;
    // Tombstones persist until the scope ends; capacity bounds history, not only live objects.
    std::map<uint32_t, Entry> objects_;
    std::map<uint16_t, uint32_t> locals_;
    std::set<uint32_t> leaves_;
    std::size_t capacity_;
public:
    explicit Registry(std::size_t capacity = 65535) : capacity_(capacity) {}
    bool begin(const Scope& scope)
    {
        // Never silently discard live bindings during an authority change.
        if (!scope.valid() || scope_.valid()) return false;
        scope_ = scope; return true;
    }
    bool end()
    {
        if (!locals_.empty()) return false;
        objects_.clear(); leaves_.clear(); scope_ = Scope(); return true;
    }
    std::size_t live_count() const { return locals_.size(); }
    std::size_t history_count() const { return objects_.size(); }
    bool resolve(const ObjectKey& key, uint16_t& local) const
    {
        if (!key.valid() || !(key.scope == scope_)) return false;
        auto it = objects_.find(key.id);
        if (it == objects_.end() || !it->second.live || it->second.incarnation != key.incarnation) return false;
        local = it->second.local; return true;
    }
    bool reverse(uint16_t local, ObjectKey& key) const
    {
        auto it = locals_.find(local); if (it == locals_.end()) return false;
        const auto& e = objects_.at(it->second);
        key = {scope_, it->second, e.incarnation}; return true;
    }
    BindResult bind(const ObjectKey& key, uint16_t local, const ObjectKey* parent = nullptr)
    {
        // The engine allocator supports zero. Exclude the actor by its domain,
        // not by assuming its local numeric id (replica reservations differ).
        if (!key.valid() || local == 65535) return BindResult::Invalid;
        if (!(key.scope == scope_)) return BindResult::WrongScope;
        uint16_t parent_local = 0;
        if (parent && (parent->id == key.id || !resolve(*parent, parent_local))) return BindResult::Invalid;
        const uint32_t parent_id = parent ? parent->id : 0;
        auto it = objects_.find(key.id);
        if (it != objects_.end()) {
            const auto& e = it->second;
            if (key.incarnation < e.incarnation || (!e.live && key.incarnation == e.incarnation)) return BindResult::Stale;
            if (e.live) {
                if (key.incarnation == e.incarnation && local == e.local && parent_id == e.parent) return BindResult::Duplicate;
                return BindResult::LiveConflict;
            }
        } else if (objects_.size() >= capacity_) return BindResult::Full;
        if (locals_.count(local)) return BindResult::LocalConflict;
        objects_[key.id] = {key.incarnation, local, parent_id, true, 0, 0};
        leaves_.insert(key.id);
        if (parent_id) { ++objects_.at(parent_id).children; leaves_.erase(parent_id); }
        locals_[local] = key.id; return BindResult::Bound;
    }
    // Ordered ownership results only: this is not authorization of a pickup request.
    // Revision zero belongs to bind; each applied result advances exactly once.
    ParentResult reparent(const ObjectKey& key, uint64_t revision, const ObjectKey* parent = nullptr)
    {
        if (!key.valid() || !revision) return ParentResult::Invalid;
        if (!(key.scope == scope_)) return ParentResult::WrongScope;
        auto it = objects_.find(key.id);
        if (it == objects_.end()) return ParentResult::Unknown;
        auto& e = it->second;
        if (!e.live || key.incarnation != e.incarnation || revision < e.parent_revision)
            return ParentResult::Stale;
        uint16_t parent_local = 0;
        if (parent && !resolve(*parent, parent_local)) return ParentResult::Invalid;
        const uint32_t parent_id = parent ? parent->id : 0;
        if (revision == e.parent_revision)
            return parent_id == e.parent ? ParentResult::Duplicate : ParentResult::Conflict;
        // Subtraction avoids overflow when the last revision is UINT64_MAX.
        if (revision - e.parent_revision != 1) return ParentResult::Gap;
        // Existing bindings form a forest. Reject a cycle before changing either field.
        for (uint32_t ancestor = parent_id; ancestor; ancestor = objects_.at(ancestor).parent)
            if (ancestor == key.id) return ParentResult::Cycle;
        if (e.parent != parent_id) {
            if (e.parent && --objects_.at(e.parent).children == 0) leaves_.insert(e.parent);
            if (parent_id) { ++objects_.at(parent_id).children; leaves_.erase(parent_id); }
            e.parent = parent_id;
        }
        e.parent_revision = revision;
        return ParentResult::Changed;
    }
    bool parent_of(const ObjectKey& key, ObjectKey& parent, uint64_t& revision) const
    {
        uint16_t local = 0;
        if (!resolve(key, local)) return false;
        const auto& e = objects_.at(key.id);
        parent = e.parent ? ObjectKey{scope_, e.parent, objects_.at(e.parent).incarnation} : ObjectKey{};
        revision = e.parent_revision;
        return true;
    }
    // Select a childless binding for orderly teardown. The caller removes the
    // engine object first, then erase()s its binding; end() never drops live ids.
    bool next_leaf(ObjectKey& key, uint16_t& local) const
    {
        if (leaves_.empty()) return false;
        auto candidate = objects_.find(*leaves_.begin());
        key = {scope_, candidate->first, candidate->second.incarnation};
        local = candidate->second.local;
        return true;
    }
    EraseResult erase(const ObjectKey& key, uint16_t& removed_local)
    {
        if (!key.valid()) return EraseResult::Invalid;
        if (!(key.scope == scope_)) return EraseResult::WrongScope;
        auto it = objects_.find(key.id);
        if (it == objects_.end()) return EraseResult::Unknown;
        auto& e = it->second;
        if (key.incarnation != e.incarnation) return EraseResult::Stale;
        if (!e.live) return EraseResult::Duplicate;
        if (e.children) return EraseResult::HasChildren;
        removed_local = e.local;
        leaves_.erase(key.id);
        if (e.parent && --objects_.at(e.parent).children == 0) leaves_.insert(e.parent);
        locals_.erase(e.local); e.live = false; e.parent = 0;
        return EraseResult::Removed;
    }
};
}
