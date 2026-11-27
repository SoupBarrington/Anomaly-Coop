#pragma once
#include "coop_native_spawn.h"
namespace coop_world {
// SPHBonesData::net_Save: mask8,root2,min/max24,count2, eight bytes per bone.
// Model-specific mask/root/count and quaternion quality require import policy.
inline bool inspect_native_bones(const std::vector<uint8_t>& p,size_t begin,size_t end,size_t& next)
{
    if(begin>end || end>p.size() || end-begin<36)return false;
    bool extent=false;
    for(unsigned i=0;i<3;++i) {
        const float lo=selected_get_float(p.data()+begin+10+i*4),hi=selected_get_float(p.data()+begin+22+i*4);
        if(!std::isfinite(lo)||!std::isfinite(hi)||hi<lo||!std::isfinite(hi-lo))return false;
        extent=extent||(hi-lo>.001f);
    }
    if(!extent)return false;
    const auto count=coop_world_wire::get(p.data()+begin+34,2);
    if(!count || count>(end-begin-36)/8)return false;
    const size_t finish=begin+36+size_t(count)*8;
    for(size_t pos=begin+36;pos<finish;pos+=8)if(p[pos+7]>1)return false;
    next=finish;return true;
}
// Narrow v128 se_monster layout. Structural check
// only: referenced IDs, model, restrictions and Lua section need import policy.
inline bool validate_native_bone_model(const std::vector<uint8_t>& p,size_t begin,size_t end,
    unsigned model_bones,unsigned sync_elements)
{
    size_t next=0;
    if(!inspect_native_bones(p,begin,end,next)||!model_bones||model_bones>64||!sync_elements)return false;
    const auto root=coop_world_wire::get(p.data()+begin+8,2),count=coop_world_wire::get(p.data()+begin+34,2);
    if(root>=model_bones||count!=sync_elements)return false;
    // All-ones visibility masks are valid even for models with fewer than64 bones.
    // q8 truncation gives component error <2/255; squared norm error <.032.
    for(size_t pos=begin+36;pos<next;pos+=8) {
        float norm=0;
        for(unsigned i=3;i<7;++i){const float q=float(p[pos+i])/255.0001f*2.f-1.f;norm+=q*q;}
        if(std::fabs(norm-1.f)>.04f)return false;
    }
    return true;
}
enum class NativeDogReferenceKind { OutRestriction, InRestriction, Killer, SmartTerrain, PhysicsSource, Special };
struct NativeDogReference { size_t offset; NativeDogReferenceKind kind; };
struct NativeDogLayout {
    std::vector<NativeDogReference> references;
    size_t native_end=0; // Lua se_monster tail starts here; not an object reference.
    uint8_t skeleton_flags=0;
    size_t flags_offset=0,bones_end=0;
};
inline bool validate_native_dog_state(const std::vector<uint8_t>& p,size_t begin,size_t end,uint16_t script_version,size_t* bones_offset=nullptr,NativeDogLayout* layout=nullptr)
{
    if(begin>end || end>p.size())return false;size_t n=begin;
    NativeDogLayout parsed;
    const auto skip=[&](size_t size){if(size>end-n)return false;n+=size;return true;};
    const auto str=[&](){while(n<end&&p[n])++n;if(n==end)return false;++n;return true;};
    const auto real=[&](){if(end-n<4)return false;float f=selected_get_float(p.data()+n);n+=4;return std::isfinite(f);};
    const auto id=[&](NativeDogReferenceKind kind){if(end-n<2)return false;if(layout)parsed.references.push_back({n,kind});n+=2;return true;};
    const auto ids=[&](NativeDogReferenceKind kind){if(end-n<4)return false;auto count=coop_world_wire::read32(p.data()+n);n+=4;if(count>(end-n)/2)return false;for(uint32_t i=0;i<count;++i)if(!id(kind))return false;return true;};
    // ALifeObject + DynamicObjectVisual.
    if(!skip(2)||!real()||!skip(12)||!str()||!skip(8)||!str()||!skip(1))return false;
    // CreatureAbstract, MonsterAbstract.
    if(!skip(3)||!real()||!ids(NativeDogReferenceKind::OutRestriction)||!ids(NativeDogReferenceKind::InRestriction)||
        !id(NativeDogReferenceKind::Killer)||!skip(8)||!str()||!str()||!id(NativeDogReferenceKind::SmartTerrain))return false;
    if(n==end||p[n]>1)return false;++n; // binary bool m_task_reached
    if(!str()||n==end)return false;const auto flags=p[n++];
    if((flags&~15u)||!id(NativeDogReferenceKind::PhysicsSource))return false;
    parsed.skeleton_flags=flags;
    parsed.flags_offset=n-3; // flags precede the u16 source ID
    const size_t saved_offset=(flags&4u)?n:0;
    if(flags&4u) { size_t next=0;if(!inspect_native_bones(p,n,end,next))return false;n=next; }
    parsed.bones_end=n;
    if(!id(NativeDogReferenceKind::Special))return false;
    parsed.native_end=n;
    if(script_version>10 && (!str()||!str()))return false;
    if(n!=end)return false;
    if(bones_offset)*bones_offset=saved_offset;
    if(layout)*layout=std::move(parsed);
    return true;
}
// Structural remap only, not permission to instantiate a monster. The caller
// resolves each host ID using the current Scope/catalog and the reference role.
// Never copy an unresolved host reference into the client's object namespace.
template<class Resolve>
bool remap_native_dog_references(const std::vector<uint8_t>& p,size_t begin,size_t end,uint16_t script_version,
    Resolve resolve,std::vector<uint8_t>& out)
{
    NativeDogLayout layout;
    if(!validate_native_dog_state(p,begin,end,script_version,nullptr,&layout))return false;
    auto next=p;
    for(const auto& reference:layout.references) {
        const auto host=static_cast<uint16_t>(coop_world_wire::get(p.data()+reference.offset,2));
        if(host==65535) {
            if(reference.kind==NativeDogReferenceKind::OutRestriction||reference.kind==NativeDogReferenceKind::InRestriction)return false;
            continue;
        }
        uint16_t local=65535;
        if(!resolve(host,reference.kind,local)||local==65535)return false;
        coop_world_wire::put(next.data()+reference.offset,local,2);
    }
    out=std::move(next);return true;
}
inline bool validate_native_dog_update(const std::vector<uint8_t>& p,size_t begin)
{
    // Creature health/time/flags/position/angles/team + Monster graph/distances.
    if(begin>p.size()||p.size()-begin!=52)return false;
    const unsigned offsets[]={0,9,13,17,21,25,29,33,44,48};
    for(auto offset:offsets)if(!std::isfinite(selected_get_float(p.data()+begin+offset)))return false;
    return true;
}
inline bool dog_navigation_reference(NativeDogReferenceKind kind)
{
    return kind==NativeDogReferenceKind::SmartTerrain || kind==NativeDogReferenceKind::OutRestriction ||
        kind==NativeDogReferenceKind::InRestriction;
}

// Local IDs in the same order that the native server object reads them.
struct DogNavigation {
    uint16_t terrain=65535;
    std::vector<uint16_t> out,in;
};

// CRestrictedObject joins names into string4096. The restriction manager
// normalizes at most 128 entries per side and uses string256 for each name.
struct DogRestrictionNames {
    size_t bytes=0,count=0;
    bool append(const char* names) {
        if(!names)return false;
        if(!*names)return true;
        if(count)++bytes;
        size_t token=0;
        ++count;
        for(const char* ch=names;*ch;++ch) {
            if(*ch==','){++count;token=0;}
            else if(++token>=256)return false;
            if(++bytes>=4096 || count>128)return false;
        }
        return true;
    }
};

template<class Resolve>
bool read_dog_navigation(const std::vector<uint8_t>& bytes,const NativeDogLayout& layout,
    const std::map<uint16_t,uint32_t>& lives,Resolve resolve,DogNavigation& result,std::vector<uint8_t>* patched)
{
    std::set<uint16_t> seen;
    DogNavigation navigation;
    for(const auto& ref:layout.references) {
        if(!dog_navigation_reference(ref.kind))continue;
        const auto host=uint16_t(coop_world_wire::get(bytes.data()+ref.offset,2));
        if(host==65535) {
            if(ref.kind!=NativeDogReferenceKind::SmartTerrain)return false;
            continue;
        }
        const auto entry=lives.find(host);
        uint16_t local=65535;
        if(entry==lives.end() || !resolve(entry->second,ref.kind,local) || local==65535)return false;
        seen.insert(host);
        if(ref.kind==NativeDogReferenceKind::SmartTerrain)navigation.terrain=local;
        else if(ref.kind==NativeDogReferenceKind::OutRestriction)navigation.out.push_back(local);
        else navigation.in.push_back(local);
        if(patched)coop_world_wire::put(patched->data()+ref.offset,local,2);
    }
    if(seen.size()!=lives.size())return false;
    result=std::move(navigation);return true;
}
// se_monster's two Lua strings are intentionally excluded from the native class.
template<class Resolve>
bool prepare_native_dog(const std::vector<uint8_t>& remapped,const NativeSpawnIdentity& identity,
    uint16_t host_id,uint16_t local_id,const std::map<uint16_t,uint32_t>& lives,Resolve resolve,
    DogNavigation& navigation,std::vector<uint8_t>& out,size_t& native_end,bool dead=false)
{
    NativeDogLayout layout;size_t bones=0;
    if(local_id==65535||identity.state_offset>remapped.size()||remapped.size()-identity.state_offset<2||
        !validate_native_dog_state(remapped,identity.state_offset+2,identity.state_end,identity.script_version,&bones,&layout)||
        (bones && !dead))return false;
    // flSpawnCopy invokes UnsplitSingle on another physics shell during Spawn.
    if(layout.skeleton_flags&2u)return false;
    auto next=remapped;
    for(const auto& ref:layout.references) {
        const auto host=uint16_t(coop_world_wire::get(remapped.data()+ref.offset,2));
        if(host==65535 || dog_navigation_reference(ref.kind))continue;
        if(ref.kind==NativeDogReferenceKind::PhysicsSource && host==host_id)
            coop_world_wire::put(next.data()+ref.offset,local_id,2);
        else if(dead && ref.kind==NativeDogReferenceKind::Killer)
            coop_world_wire::put(next.data()+ref.offset,65535,2); // death attribution belongs to the host
        else return false;
    }
    if(!read_dog_navigation(remapped,layout,lives,resolve,navigation,&next))return false;
    next.erase(next.begin()+layout.native_end,next.begin()+identity.state_end);
    native_end=layout.native_end;
    if(bones) {
        // Server STATE can contain an older offline pose. Spawn a normal shell;
        // the separate current host pose is checked against that shell first.
        next[layout.flags_offset]&=0xfb;
        next.erase(next.begin()+bones,next.begin()+layout.bones_end);
        native_end-=layout.bones_end-bones;
    }
    coop_world_wire::put(next.data()+identity.state_offset,native_end-identity.state_offset,2);
    out=std::move(next);return true;
}
}
