#pragma once
#include <atomic>
#include <cstdint>

// Independent of the rewindable prediction clock. Contact passes also move bodies.
class PhysicsStepRevision
{
    std::atomic<uint64_t> entered{0};
    std::atomic<uint64_t> finished{0};

public:
    class Pass
    {
        PhysicsStepRevision& revision;
    public:
        explicit Pass(PhysicsStepRevision& owner) : revision(owner) { ++revision.entered; }
        ~Pass() { ++revision.finished; }
        Pass(const Pass&) = delete;
        Pass& operator=(const Pass&) = delete;
    };

    bool read(uint64_t& result) const
    {
        // Read completions first. Equality means the world was between passes
        // at that point, including when a contact callback nested another pass.
        const uint64_t complete = finished.load();
        if (entered.load() != complete)
            return false;
        result = complete;
        return true;
    }
};
