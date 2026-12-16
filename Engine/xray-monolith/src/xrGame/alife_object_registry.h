////////////////////////////////////////////////////////////////////////////
//	Module 		: alife_object_registry.h
//	Created 	: 15.01.2003
//  Modified 	: 12.05.2004
//	Author		: Dmitriy Iassenev
//	Description : ALife object registry
////////////////////////////////////////////////////////////////////////////

#pragma once

#include "xrServer_Objects_ALife.h"
#include "profiler.h"
#include "coop_life_ids.h"

#pragma warning(push)
#pragma warning(disable:4995)
#include <malloc.h>
#pragma warning(pop)

class CALifeObjectRegistry
{
public:
	typedef xr_map<ALife::_OBJECT_ID, CSE_ALifeDynamicObject*> OBJECT_REGISTRY;
	ALife::_OBJECT_ID max_id = ALife::_OBJECT_ID(-1);

protected:
	OBJECT_REGISTRY m_objects;
	coop_world::LifeIDs m_coop_lives;

private:
	void save(IWriter& memory_stream, CSE_ALifeDynamicObject* object, u32& object_count);

public:
	static CSE_ALifeDynamicObject* get_object(IReader& file_stream);

public:
	CALifeObjectRegistry(LPCSTR section);
	virtual ~CALifeObjectRegistry();
	virtual void save(IWriter& memory_stream);
	void load(IReader& file_stream);
	IC void add(CSE_ALifeDynamicObject* object);
	IC void remove(const ALife::_OBJECT_ID& id, bool no_assert = false);
	IC CSE_ALifeDynamicObject* object(const ALife::_OBJECT_ID& id, bool no_assert = false) const;
	IC const OBJECT_REGISTRY& objects() const;
	IC OBJECT_REGISTRY& objects();
	bool coop_life_id(ALife::_OBJECT_ID id, uint32_t& life) const { return m_coop_lives.lookup(id, life); }
	bool coop_find_local(uint32_t life, ALife::_OBJECT_ID& id) const { return m_coop_lives.find_local(life, id); }
};

#include "alife_object_registry_inline.h"
