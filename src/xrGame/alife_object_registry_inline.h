////////////////////////////////////////////////////////////////////////////
//	Module 		: alife_object_registry_inline.h
//	Created 	: 15.01.2003
//  Modified 	: 12.05.2004
//	Author		: Dmitriy Iassenev
//	Description : ALife object registry inline functions
////////////////////////////////////////////////////////////////////////////

#pragma once
#include "coop_world_lifecycle.h"

IC void CALifeObjectRegistry::add(CSE_ALifeDynamicObject* object)
{
	if (objects().find(object->ID) != objects().end())
	{
		THROW2((*(objects().find(object->ID))).second == object,
		       "The specified object is already presented in the Object Registry!");
		THROW2((*(objects().find(object->ID))).second != object,
		       "Object with the specified ID is already presented in the Object Registry!");
	}

	m_objects.insert(std::make_pair(object->ID, object));
	if (!m_coop_lives.add(object->ID))
		Msg("! coop A-Life identity registration failed id=%u", object->ID);
	coop_world_registered_life(*this, object);
}

IC void CALifeObjectRegistry::remove(const ALife::_OBJECT_ID& id, bool no_assert)
{
	OBJECT_REGISTRY::iterator I = m_objects.find(id);
	if (I == m_objects.end())
	{
		THROW2(no_assert, "The specified object hasn't been found in the Object Registry!");
		return;
	}

	const auto bound = coop_world_prepare_bound_removal(*this,I->second);
    const auto removal = bound.life ? CoopLifeRemoval{} : coop_world_prepare_life_removal(*this,I->second);
	m_coop_lives.remove(id);
	m_objects.erase(I);
	if(bound.life)coop_world_removed_bound(*this,bound);
    else coop_world_removed_life(*this,removal);
}

IC CSE_ALifeDynamicObject* CALifeObjectRegistry::object(const ALife::_OBJECT_ID& id, bool no_assert) const
{
	START_PROFILE("ALife/objects::object")
		OBJECT_REGISTRY::const_iterator I = objects().find(id);

		if (objects().end() == I)
		{
#ifdef DEBUG
		if (!no_assert)
			Msg					("There is no object with id %d!",id);
#endif
			THROW2(no_assert, "Specified object hasn't been found in the object registry!");
			return (0);
		}

		return ((*I).second);
	STOP_PROFILE
}

IC const CALifeObjectRegistry::OBJECT_REGISTRY& CALifeObjectRegistry::objects() const
{
	return (m_objects);
}

IC CALifeObjectRegistry::OBJECT_REGISTRY& CALifeObjectRegistry::objects()
{
	return (m_objects);
}
