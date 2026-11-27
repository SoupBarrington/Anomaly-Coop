#pragma once

#include "id_generator.h"

// The normal server allocator, with serialized access and temporary co-op holds.
class CCoopIDPool
{
	typedef CID_Generator<u32, u8, u16, u8, u16, 0, u16(-2), 256, u16(-1)> generator_type;
	generator_type m_generator;
	xrCriticalSection m_lock;
	xrCriticalSection m_switch_lock;
	u8 m_reserved[8192] = {};
	u8 m_attached[8192] = {}; // live session replicas; holds survive their destruction
	u32 m_epoch = 0;
	u32 m_count = 0;

public:
	// Switching frees and immediately reacquires the same parent/child ids.
	// Keep that whole transaction indivisible to Snapshot/Reserve.
	// Separate from the allocator lock: normal engine allocations must not wait
	// for the whole switch while holding unrelated engine/network locks.
	xrCriticalSection& SwitchLock() { return m_switch_lock; }

	u16 Generate(u16 id)
	{
		xrCriticalSectionGuard guard(m_lock);
		return m_generator.tfGetID(id);
	}

    // Import allocation must fail cleanly on exhaustion, not assert in tfGetID.
    // A normal owned ID, NOT a replica reservation. Caller frees it exactly once.
    template<class Accept> bool TryGenerateWhere(u16& out,Accept accept)
    {
        xrCriticalSectionGuard switching(m_switch_lock);
        xrCriticalSectionGuard guard(m_lock);
        u8 occupied[8192];m_generator.occupied_bitmap(occupied,sizeof(occupied));
        for(u32 id=1;id<65535;++id) {
            if((occupied[id/8] & (1u<<(id%8)))||!accept(u16(id)))continue;
            out=m_generator.tfGetID(u16(id));return true;
        }
        return false;
    }
    bool TryGenerate(u16& out){return TryGenerateWhere(out,[](u16){return true;});}

	void Free(u16 id, u32 time)
	{
		xrCriticalSectionGuard guard(m_lock);
		if (m_reserved[id / 8] & (1u << (id % 8)))
		{
			Msg("! coop cannot free reserved object id %u", id);
			return;
		}
		m_generator.vfFreeID(id, time);
	}

	void Clear()
	{
		xrCriticalSectionGuard guard(m_lock);
		m_generator = generator_type();
		memset(m_reserved, 0, sizeof(m_reserved));
		memset(m_attached, 0, sizeof(m_attached));
		m_count = 0;
		++m_epoch;
	}

	u32 Snapshot(u8* bits, u32 bytes)
	{
		xrCriticalSectionGuard switching(m_switch_lock);
		xrCriticalSectionGuard guard(m_lock);
		m_generator.occupied_bitmap(bits, bytes);
		bits[0] |= 1; // actor 0 is never a replica, even before its spawn.
		return m_epoch;
	}

	u32 Epoch()
	{
		xrCriticalSectionGuard guard(m_lock);
		return m_epoch;
	}

	bool Reserve(u16 id, u32 epoch)
	{
		xrCriticalSectionGuard switching(m_switch_lock);
		xrCriticalSectionGuard guard(m_lock);
		if (epoch != m_epoch || id == 0 || id == u16(-1) || !m_generator.available(id))
			return false;
		m_generator.tfGetID(id); // reserve the host-selected value, never choose a replacement.
		m_reserved[id / 8] |= u8(1u << (id % 8));
		++m_count;
		return true;
	}

	bool Attach(u16 id, u32 epoch)
	{
		xrCriticalSectionGuard guard(m_lock);
		if (epoch != m_epoch || id == 0 || id == u16(-1)) return false;
		const u8 bit = u8(1u << (id % 8));
		if (!(m_reserved[id / 8] & bit) || (m_attached[id / 8] & bit)) return false;
		m_attached[id / 8] |= bit;
		return true;
	}

	void Detach(u16 id, u32 epoch)
	{
		xrCriticalSectionGuard guard(m_lock);
		if (epoch == m_epoch) m_attached[id / 8] &= u8(~(1u << (id % 8)));
	}

	void Release(u32 epoch)
	{
		xrCriticalSectionGuard guard(m_lock);
		if (epoch != m_epoch)
			return; // the registry was reset; never free ids from its new world.
		for (u8 attached : m_attached)
			if (attached) { Msg("! coop cannot release ids with a live replica"); return; }
		for (u32 id = 1; id < 65535; ++id)
			if (m_reserved[id / 8] & (1u << (id % 8)))
				m_generator.vfFreeID(u16(id), 0);
		memset(m_reserved, 0, sizeof(m_reserved));
		m_count = 0;
	}

	u32 ReservedCount()
	{
		xrCriticalSectionGuard guard(m_lock);
		return m_count;
	}
};
