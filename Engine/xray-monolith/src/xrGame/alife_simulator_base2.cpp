////////////////////////////////////////////////////////////////////////////
//	Module 		: alife_simulator_base2.cpp
//	Created 	: 25.12.2002
//  Modified 	: 12.05.2004
//	Author		: Dmitriy Iassenev
//	Description : ALife Simulator base class
////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "alife_simulator_base.h"
#include "relation_registry.h"
#include "alife_registry_wrappers.h"
#include "xrServer_Objects_ALife_Items.h"
#include "alife_graph_registry.h"
#include "alife_object_registry.h"
#include "alife_story_registry.h"
#include "alife_schedule_registry.h"
#include "alife_smart_terrain_registry.h"
#include "alife_group_registry.h"
#include "coop_world.h"

using namespace ALife;

// Register an imported object. Attached medkits are excluded from the level graph by graph().update. No spawn supplies,
// Lua registration callbacks, story/group/smart enrollment or offline scheduling.
// Caller owns allocation and must unload the mirror if later materialization fails.
bool CALifeSimulatorBase::register_mirror_root(CSE_ALifeDynamicObject* object,const coop_world::Scope& scope,u32 host_life,u32 parent_life,bool inventory_birth)
{
    if(!coop_world_bind_mirror_root(objects(),object,scope,host_life,parent_life,false,inventory_birth))return false;
    objects().add(object);
    if(!coop_world_bind_mirror_root(objects(),object,scope,host_life,parent_life,true,inventory_birth)) {
        objects().remove(object->ID);return false;
    }
    setup_simulator(object);
    graph().update(object);
    return true;
}

void CALifeSimulatorBase::unregister_mirror_squad(CSE_ALifeDynamicObject* group)
{
    scheduled().remove(group,true);groups().remove(group);
    if(group->m_story_id!=u32(-1))story_objects().remove(group->m_story_id);
    objects().remove(group->ID);
}

void CALifeSimulatorBase::register_mirror_squad(CSE_ALifeDynamicObject* group)
{
    objects().add(group);
    setup_simulator(group);
    groups().add(group);
}

bool CALifeSimulatorBase::register_mirror_stalker(const coop_world::Scope& scope,
    const std::vector<std::pair<CSE_ALifeDynamicObject*,u32>>& tree)
{
    if(!coop_world_bind_stalker_tree(objects(),scope,tree,false))return false;
    const bool new_root=!objects().object(tree.front().first->ID,true);
    std::vector<CSE_ALifeDynamicObject*> created;
    for(const auto& member:tree)if(!objects().object(member.first->ID,true)) {
        objects().add(member.first);created.push_back(member.first);
    }
    if(!coop_world_bind_stalker_tree(objects(),scope,tree,true)) {
        for(auto it=created.rbegin();it!=created.rend();++it)objects().remove((*it)->ID);
        return false;
    }
    for(auto* object:created)setup_simulator(object);
    if(new_root && smart_cast<CSE_ALifeMonsterAbstract*>(tree.front().first)->m_group_id==65535)
        graph().update(tree.front().first);
    return true;
}

void CALifeSimulatorBase::register_object(CSE_ALifeDynamicObject* object, bool add_object)
{
	object->on_before_register();

	if (add_object)
		objects().add(object);

	graph().update(object);
	scheduled().add(object);
	story_objects().add(object->m_story_id, object);
	smart_terrains().add(object);
	groups().add(object);

	setup_simulator(object);

	CSE_ALifeInventoryItem* item = smart_cast<CSE_ALifeInventoryItem*>(object);
	if (item && item->attached())
	{
		CSE_ALifeDynamicObject* II = objects().object(item->base()->ID_Parent);

#ifdef DEBUG
		if (std::find(II->children.begin(),II->children.end(),item->base()->ID) != II->children.end()) {
			Msg							("[LSS] Specified item [%s][%d] is already attached to the specified object [%s][%d]",item->base()->name_replace(),item->base()->ID,II->name_replace(),II->ID);
			FATAL						("[LSS] Cannot recover from the previous error!");
		}
#endif

		II->children.push_back(item->base()->ID);
		II->attach(item, true, false);
	}

	if (can_register_objects())
		object->on_register();
}

void CALifeSimulatorBase::unregister_object(CSE_ALifeDynamicObject* object, bool alife_query)
{
	object->on_unregister();

	CSE_ALifeInventoryItem* item = smart_cast<CSE_ALifeInventoryItem*>(object);
	if (item && item->attached())
		graph().detach(*objects().object(item->base()->ID_Parent), item,
		               objects().object(item->base()->ID_Parent)->m_tGraphID, alife_query,true,true);

	objects().remove(object->ID);
	story_objects().remove(object->m_story_id);
	smart_terrains().remove(object);
	groups().remove(object);

	if (!object->m_bOnline)
	{
		graph().remove(object, object->m_tGraphID);
		scheduled().remove(object);
	}
	else if (object->ID_Parent == 0xffff)
	{
		//			if (object->used_ai_locations())
		graph().level().remove(object, !object->used_ai_locations());
	}
}

void CALifeSimulatorBase::on_death(CSE_Abstract* killed, CSE_Abstract* killer)
{
	typedef CSE_ALifeOnlineOfflineGroup::MEMBER GROUP_MEMBER;

	CSE_ALifeCreatureAbstract* creature = smart_cast<CSE_ALifeCreatureAbstract*>(killed);
	if (creature)
		creature->on_death(killer);

	GROUP_MEMBER* member = smart_cast<GROUP_MEMBER*>(killed);
	if (!member)
		return;

	if (member->m_group_id == 0xffff)
		return;

	groups().object(member->m_group_id).notify_on_member_death(member);
}
