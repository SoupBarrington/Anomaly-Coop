#include "coop_life_ids.h"
#include <stdexcept>
#include <cstdio>
#define IC inline
#define THROW2(ok,message) do { if (!(ok)) throw std::runtime_error(message); } while(0)
#define START_PROFILE(name)
#define STOP_PROFILE
static void Msg(const char*, ...) {}
namespace ALife { using _OBJECT_ID=uint16_t; }
class CSE_ALifeDynamicObject { public: uint16_t ID; bool online=false; };
class CALifeObjectRegistry {
public:
    using OBJECT_REGISTRY=std::map<uint16_t,CSE_ALifeDynamicObject*>;
    OBJECT_REGISTRY m_objects;
    coop_world::LifeIDs m_coop_lives;
    void add(CSE_ALifeDynamicObject* object);
    void remove(const ALife::_OBJECT_ID& id,bool no_assert=false);
    CSE_ALifeDynamicObject* object(const ALife::_OBJECT_ID& id,bool no_assert=false) const;
    const OBJECT_REGISTRY& objects() const;
    OBJECT_REGISTRY& objects();
};
// Compile the actual engine add/remove methods, not a copied implementation.
#include "alife_object_registry_inline.h"
static unsigned registered=0,removed=0;
static uint32_t removed_life=0;
static bool bound=false;
static uint32_t retired=0;
CoopBoundRemoval coop_world_prepare_bound_removal(const CALifeObjectRegistry& registry,CSE_ALifeDynamicObject* object) {
    if(!bound)return {};
    uint32_t life=0;
    THROW2(registry.m_coop_lives.lookup(object->ID,life) && registry.object(object->ID)==object,"bound removal capture");
    return {life,0,object->ID,false};
}
void coop_world_removed_bound(const CALifeObjectRegistry& registry,const CoopBoundRemoval& row) {
    uint32_t life=0;
    THROW2(!registry.object(row.id,true) && !registry.m_coop_lives.lookup(row.id,life),"bound removal before erasure");
    retired=row.life;
}
void coop_world_registered_life(const CALifeObjectRegistry& r,CSE_ALifeDynamicObject* o) {
    uint32_t life=0;
    THROW2(r.object(o->ID,true)==o && r.m_coop_lives.lookup(o->ID,life),"registration journal precedes commit");
    ++registered;
}
CoopLifeRemoval coop_world_prepare_life_removal(const CALifeObjectRegistry& r,CSE_ALifeDynamicObject* o) {
    uint32_t life=0;
    THROW2(r.object(o->ID,true)==o && r.m_coop_lives.lookup(o->ID,life),"removal key captured too late");
    return {life,1};
}
void coop_world_removed_life(const CALifeObjectRegistry& r,CoopLifeRemoval removal) {
    uint32_t life=0;
    THROW2(!r.object(17,true) && !r.m_coop_lives.lookup(17,life),"removal journal precedes commit");
    ++removed;removed_life=removal.life;
}
int main() {
    try {
        CALifeObjectRegistry registry;CSE_ALifeDynamicObject entity{17};
        registry.add(&entity);uint32_t before=0,after=0;
        THROW2(registry.m_coop_lives.lookup(17,before),"add hook missing");
        entity.online=true;entity.online=false;
        THROW2(registry.m_coop_lives.lookup(17,after) && before==after,"body state changed life");
        registry.remove(17);
        THROW2(!registry.m_coop_lives.lookup(17,after),"remove hook missing");
        THROW2(registered==1 && removed==1 && removed_life==before,"lifecycle observation missing");
        // Same address AND local id: polling either would miss this new life.
        registry.add(&entity);
        THROW2(registry.m_coop_lives.lookup(17,after) && before!=after,"pointer/id reuse retained life");
        registry.remove(18,true);
        uint32_t preserved=0;
        THROW2(registry.m_coop_lives.lookup(17,preserved) && preserved==after,"unknown removal damaged catalog");
        THROW2(registered==2 && removed==1,"unknown removal recorded");
        bool duplicate=false;
        try { registry.add(&entity); } catch(const std::runtime_error&) { duplicate=true; }
        THROW2(duplicate && registered==2,"rejected duplicate recorded");
        bound=true;registry.remove(17);
        THROW2(retired==after && removed==1,"bound life reported twice or with stale generation");
        puts("PASS actual ALife add/remove hooks, same-address/id reuse, unknown removal");return 0;
    } catch(const std::exception& e) { fprintf(stderr,"FAIL %s\n",e.what());return 1; }
}
