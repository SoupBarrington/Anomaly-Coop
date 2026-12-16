#include "stdafx.h"
#include "coop_stalker_view.h"
#include "coop_pose_interpolator.h"
#include "coop_replica.h"
#include "coop_world.h"
#include "ai/stalker/ai_stalker.h"
#include "ai/monsters/basemonster/base_monster.h"
#include "coop_selected_types.h"
#include "ai/monsters/bloodsucker/bloodsucker.h"
#include "ai/monsters/poltergeist/poltergeist.h"
#include "characterphysicssupport.h"
#include "PHMovementControl.h"
#include "Level.h"
#include "Inventory.h"
#include "seniority_hierarchy_holder.h"
#include "team_hierarchy_holder.h"
#include "squad_hierarchy_holder.h"
#include "group_hierarchy_holder.h"
#include "../Include/xrRender/Kinematics.h"
#include "../xrPhysics/PhysicsShell.h"
#include "../xrServerEntities/PHSynchronize.h"
#include "../xrServerEntities/PHNetState.h"
#include "xrServer_Objects_ALife_Monsters.h"
#include "xrServer.h"
#include "../xrEngine/SkeletonMotions.h"
#include "../Include/xrRender/KinematicsAnimated.h"
#include "../xrPhysics/phvalide.h"
#include <map>

bool coop_apply_killer(CGameObject*,const std::string&);

// Lives whose death this process already turned into a local shell.
// Later bone packets must not teleport that shell back into the map.
static std::set<uint32_t> local_stalker_ragdolls;

bool coop_stalker_view::read_bones(CAI_Stalker& npc,coop_world::StalkerVitals& event)
{
    if(!coop_world_corpse_layout(npc,256,event.skeleton))return false;
    event.bones.clear();
    for(unsigned i=0;i<npc.PHGetSyncItemsNumber();++i) {
        SPHNetState state={};npc.PHGetSyncItem(i)->get_State(state);
        const auto& p=state.position;const auto& q=state.quaternion;
        event.bones.push_back({p.x,p.y,p.z,q.x,q.y,q.z,q.w});
    }
    return event.valid();
}

// A journal death must not run local loot, relation, sound, AI or killer
// callbacks. Retire the simulation membership and activate the normal shell.
struct CoopMirrorStalkerDeathAccess
{
    static bool apply(CAI_Stalker& npc,const coop_world::StalkerVitals& event,bool preflight,bool witnessed)
    {
        auto* support=npc.character_physics_support();
        auto* visual=npc.Visual()?npc.Visual()->dcast_PKinematics():nullptr;
        if(!support || support->m_eType!=CCharacterPhysicsSupport::etStalker || !visual ||
            !visual->LL_BoneCount() || visual->LL_BoneID("bip01_pelvis")==BI_NONE ||
            !ph_boundaries().contains(npc.Position()))return false;
        auto* shell=npc.PPhysicsShell();
        if(npc.AlreadyDie()) {
            if(!shell || !shell->get_ElementsNumber() || !std::isfinite(npc.GetfHealth()) || npc.GetfHealth()>0)return false;
        } else if(!npc.m_registered_member || npc.GetfHealth()<=0 || shell || !support->movement() ||
            support->m_eState!=CCharacterPhysicsSupport::esAlive || npc.use_simplified_visual())return false;
        Fvector target;target.set(event.position[0],event.position[1],event.position[2]);
        if(!ph_boundaries().contains(target))return false;
        for(const auto& bone:event.bones) {
            Fvector center;center.set(bone[0],bone[1],bone[2]);
            if(!ph_boundaries().contains(center))return false;
        }
        u32 layout=0;
        if(shell && (!coop_world_corpse_layout(npc,256,layout) || layout!=event.skeleton ||
            npc.PHGetSyncItemsNumber()!=event.bones.size()))return false;
        if(preflight)return true;
        if(!npc.AlreadyDie()) {
            npc.set_death_time();npc.CEntity::set_ready_to_save();npc.SetfHealth(event.health);
            npc.m_registered_member=false;
            Level().seniority_holder().team(npc.g_Team()).squad(npc.g_Squad()).group(npc.g_Group()).unregister_member(&npc);
            npc.spatial.type&=~STYPE_REACTTOSOUND;
            npc.inventory().SetSlotsUseful(false);
            support->ActivateShell(nullptr);
            shell=npc.PPhysicsShell();
            if(!shell || !shell->get_ElementsNumber() || support->movement()->CharacterExist())return false;
        }
        npc.SetfHealth(event.health);npc.m_game_death_time=event.game_death;
        // A body this client was already watching falls from its own skeleton.
        // Writing the host matrices and freezing the elements is what left the
        // corpse inside the level and stacked contact sounds on every touch.
        if(witnessed) {
            if(!shell)return false;
            if(local_stalker_ragdolls.insert(event.life).second) {
                Fmatrix physical;shell->GetGlobalTransformDynamic(&physical);
                if(!ph_boundaries().contains(physical.c)) {
                    local_stalker_ragdolls.erase(event.life);return false;
                }
                npc.XFORM().set(physical);visual->CalculateBones_Invalidate();visual->CalculateBones(TRUE);
                npc.spatial_move();
                Msg("* coop stalker corpse local life=%u",event.life);
            }
            return npc.AlreadyDie() && npc.GetfHealth()==event.health && coop_apply_killer(&npc,event.killer);
        }
        if(!layout && (!coop_world_corpse_layout(npc,256,layout) || layout!=event.skeleton || npc.PHGetSyncItemsNumber()!=event.bones.size()))return false;
        for(u16 i=0;i<event.bones.size();++i) {
            const auto& b=event.bones[i];
            SPHNetState state={};state.position.set(b[0],b[1],b[2]);
            state.previous_position=state.position;state.quaternion.set(b[3],b[4],b[5],b[6]);
            state.quaternion.normalize();state.previous_quaternion=state.quaternion;
            state.enabled=false;
            npc.PHGetSyncItem(i)->set_State(state);
            SPHNetState actual={};npc.PHGetSyncItem(i)->get_State(actual);
            const auto& q=actual.quaternion;const auto& expected=state.quaternion;
            const float dot=q.x*expected.x+q.y*expected.y+q.z*expected.z+q.w*expected.w;
            if(!actual.position.similar(state.position,.002f) || !std::isfinite(dot) || std::fabs(dot)<.9999f)return false;
        }
        // One placement for a body this client did not watch die. Leave the
        // shell dynamic so a penetrating snapshot can settle instead of buzzing.
        shell->Enable();
        Msg("* coop stalker corpse placed life=%u",event.life);
        // A corpse loaded from disk can have its new object transform at the
        // host position while its reconstructed physics root is elsewhere.
        Fmatrix physical;shell->GetGlobalTransformDynamic(&physical);
        if(!ph_boundaries().contains(physical.c))return false;
        // Physical centers are already in host world coordinates. Translating
        // them a second time would displace the body when bind transforms differ.
        npc.XFORM().set(physical);visual->CalculateBones_Invalidate();visual->CalculateBones(TRUE);
        npc.spatial_move();
        return npc.AlreadyDie() && npc.GetfHealth()==event.health && coop_apply_killer(&npc,event.killer);
    }
};
namespace coop_stalker_view
{
namespace
{
struct Track {
    uint32_t host_life=0,local_life=0,last=0;
    coop_world::Scope scope;
    CCoopPoseInterpolator root;
    bool mutant=false;
    Fmatrix draw;
};
std::vector<std::pair<u16,u32>> authority;
std::map<u16,u32> authority_lives;
size_t cursor=0;
bool extra_slot=false;
std::map<u16,Track> tracks;
std::map<std::pair<shared_str,u16>,uint64_t> clips;
unsigned sent=0,received=0,animated_rows=0,missed=0,mutants_animated=0,mutant_draws=0,interpolated_draws=0;

uint64_t signature(const char* name,uint64_t hash=14695981039346656037ull)
{
    if(!name || !*name)return 0;
    do {hash^=static_cast<unsigned char>(*name);hash*=1099511628211ull;}while(*name++);
    return hash;
}
// Motion indices refer to the model's loaded slot. Check the local definition,
// resource and cycle name on both peers before passing any ID to the renderer.
uint64_t clip_signature(IKinematicsAnimated& skeleton,MotionID motion)
{
    if(!motion.valid() || motion.slot>=skeleton.LL_MotionsSlotCount())return 0;
    auto slot=skeleton.LL_MotionsSlot(motion.slot);
    if(motion.idx>=slot.motion_defs()->size())return 0;
    const auto key=std::make_pair(slot.id(),u16(motion.idx));
    const auto found=clips.find(key);
    if(found!=clips.end())return found->second;
    if(clips.size()>=4096)clips.clear();
    uint64_t digest=0;
    for(const auto& cycle:*slot.cycle())if(cycle.second==motion.idx) {
        digest=signature(*cycle.first,signature(*slot.id()));break;
    }
    clips.emplace(key,digest);return digest;
}
CBlend* dominant(IKinematicsAnimated& skeleton,u16 part)
{
    CBlend* best=nullptr;
    for(u32 i=0;i<skeleton.LL_PartBlendsCount(part);++i) {
        auto* blend=skeleton.LL_PartBlend(part,i);
        if(blend && !blend->channel && (!best || blend->blendAmount>best->blendAmount))best=blend;
    }
    return best;
}
CCustomMonster* living(u16 id)
{
    if(!g_pGameLevel || !Level().Server)return nullptr;
    auto* npc=smart_cast<CCustomMonster*>(Level().Objects.net_Find(id));
    if(!npc || npc->getDestroy() || !npc->g_Alive() || !npc->Visual())return nullptr;
    return smart_cast<CAI_Stalker*>(npc) ||
        (smart_cast<CBaseMonster*>(npc) && coop_world::selected_kind(*npc->cNameSect())==1) ? npc : nullptr;
}
bool sample(CCustomMonster& npc,Row& row)
{
    row.model=signature(npc.cNameVisual().c_str());
    if(auto* flyer=smart_cast<CPoltergeist*>(&npc))row.hidden_flyer=flyer->is_hidden();
    const auto& position=npc.Position();
    Fvector angles;npc.XFORM().getHPB(angles);
    row.root={position.x,position.y,position.z,angles.x};
    auto* animated=npc.Visual()->dcast_PKinematicsAnimated();
    if(!animated)return false;
    for(u16 part=0;part<4 && part<animated->partitions().count();++part) {
        auto* blend=dominant(*animated,part);
        if(!blend || !(blend->timeTotal>0) || !std::isfinite(blend->timeCurrent))continue;
        const auto digest=clip_signature(*animated,blend->motionID);
        if(!digest)continue;
        float phase=blend->timeCurrent/blend->timeTotal;
        if(!std::isfinite(phase))continue;
        clamp(phase,0.f,1.f);
        row.parts[part]={digest,u16(blend->motionID.slot),u16(blend->motionID.idx),u16(phase*65535.f),
            blend->playing?blend->speed:0.f};
    }
    return valid(row);
}
bool play(CCustomMonster& npc,const Row& row)
{
    auto* animated=npc.Visual()->dcast_PKinematicsAnimated();
    if(!animated)return false;
    // Check every part before replacing any blend.
    for(u16 p=0;p<4;++p) {
        const auto& c=row.parts[p];
        if(c.signature && (p>=animated->partitions().count() ||
            clip_signature(*animated,MotionID(c.slot,c.index))!=c.signature))return false;
    }
    bool played=false;
    for(u16 p=0;p<4;++p) {
        const auto& c=row.parts[p];if(!c.signature)continue;
        const MotionID id(c.slot,c.index);
        auto* blend=dominant(*animated,p);
        const bool same=blend && blend->motionID==id && blend->timeTotal>0;
        if(!same)
            blend=animated->LL_PlayCycle(p,id,FALSE,nullptr,nullptr,0);
        if(!blend || !(blend->timeTotal>0))return false;
        const float target=float(c.phase)/65535.f;
        float current=blend->timeCurrent/blend->timeTotal;
        if(!std::isfinite(current))current=target;
        float delta=target-current;
        if(delta>0.5f)delta-=1.f;
        if(delta<-0.5f)delta+=1.f;
        // The rendered clip already advances. Rewriting its phase on every
        // sample restarts the visible step of whoever is walking.
        if(!same || c.speed==0.f || std::fabs(delta)>0.25f)
            blend->timeCurrent=target*blend->timeTotal;
        blend->speed=c.speed;
        played=true;
    }
    if(played) {
        ++animated_rows;
        if(smart_cast<CBaseMonster*>(&npc))++mutants_animated;
    }
    return true;
}
}
void clear()
{
    authority.clear();authority_lives.clear();cursor=0;extra_slot=false;clips.clear();tracks.clear();local_stalker_ragdolls.clear();
    sent=received=animated_rows=missed=mutants_animated=mutant_draws=interpolated_draws=0;
}
bool bind_host(uint16_t local,uint32_t life)
{
    if(!life || !g_pGameLevel)return false;
    auto* npc=smart_cast<CAI_Stalker*>(Level().Objects.net_Find(local));
    if(!npc || npc->getDestroy() || !authority_lives.emplace(local,life).second)return false;
    authority.emplace_back(local,life);return true;
}
void unbind_host(uint16_t local,uint32_t life)
{
    const auto found=authority_lives.find(local);
    if(found!=authority_lives.end() && found->second==life) {
        authority_lives.erase(found);
        authority.erase(std::remove(authority.begin(),authority.end(),std::make_pair(local,life)),authority.end());
    }
}
uint32_t watched(uint16_t local)
{
    const auto found=authority_lives.find(local);
    return found==authority_lives.end()?0:found->second;
}
void capture(Frame& frame)
{
    if(!g_pGameLevel || !Level().Server)return;
    // Include mutants that were born or switched online after the snapshot.
    auto eligible=authority;
    for(u32 i=0;i<Level().Objects.o_count();++i) {
        auto* mutant=smart_cast<CBaseMonster*>(Level().Objects.o_get_by_iterator(i));
        if(!mutant || !mutant->g_Alive() || mutant->getDestroy() ||
            coop_world::selected_kind(*mutant->cNameSect())!=1)continue;
        const auto life=coop_world_object_life(mutant->ID());
        if(life)eligible.emplace_back(mutant->ID(),life);
    }
    const size_t count=eligible.size();
    if(!count)return;
    cursor%=count;
    // Spread one sweep over two sends. Odd populations alternate the spare
    // slot. Large populations keep the cursor when a packet reaches its cap.
    const size_t slots=count/2 + (extra_slot ? count%2 : 0);
    extra_slot=!extra_slot;
    for(size_t i=0;i<slots && frame.rows.size()<max_rows;++i) {
        const auto entry=eligible[cursor];cursor=(cursor+1)%count;
        auto* npc=living(entry.first);
        if(!npc || coop_world_object_life(entry.first)!=entry.second)continue;
        Row row;row.life=entry.second;
        if(sample(*npc,row))frame.rows.push_back(row);
    }
    sent+=unsigned(frame.rows.size());
}
void receive(const Frame& frame)
{
    const u32 now=coop_presentation_time_ms();
    for(const auto& row:frame.rows) {
        u16 local=65535;
        if(!coop_world_resolve(frame.scope,row.life,local)){++missed;continue;}
        auto* npc=living(local);
        auto* se=Level().Server->ID_to_entity(local);
        const u32 local_life=coop_world_object_life(local);
        Fvector pos;pos.set(row.root[0],row.root[1],row.root[2]);
        if(!npc || !local_life || !coop_world_is_bound_mirror_entity(se) || !ph_boundaries().contains(pos)){++missed;continue;}
        if(signature(npc->cNameVisual().c_str())!=row.model) {
            auto* bloodsucker=smart_cast<CAI_Bloodsucker*>(npc);
            if(bloodsucker && row.model==signature(bloodsucker->m_visual_default.c_str()))bloodsucker->apply_mirror_predator(false);
            else if(bloodsucker && row.model==signature(bloodsucker->m_visual_predator))bloodsucker->apply_mirror_predator(true);
        }
        if(signature(npc->cNameVisual().c_str())!=row.model || !play(*npc,row)){++missed;continue;}
        if(auto* flyer=smart_cast<CPoltergeist*>(npc))flyer->apply_mirror_hidden(row.hidden_flyer);
        else if(row.hidden_flyer){++missed;continue;}
        auto& track=tracks[local];
        if(track.host_life!=row.life || track.local_life!=local_life || !(track.scope==frame.scope))track=Track{};
        track.host_life=row.life;track.local_life=local_life;track.scope=frame.scope;track.last=now;track.mutant=smart_cast<CBaseMonster*>(npc)!=nullptr;
        coop_wire::Pose pose;
        pose.x=pos.x;pose.y=pos.y;pose.z=pos.z;pose.yaw=row.root[3];
        track.root.receive(pose,now);
        ++received;
    }
}
bool apply_vitals(const coop_world::Scope& scope,const coop_world::StalkerVitals& event,bool preflight)
{
    if(!event.valid() || !g_pGameLevel || !Level().Server)return false;
    u16 local=65535;
    if(!coop_world_resolve(scope,event.life,local))return false;
    auto* npc=smart_cast<CAI_Stalker*>(Level().Objects.net_Find(local));
    auto* se=smart_cast<CSE_ALifeHumanStalker*>(Level().Server->ID_to_entity(local));
    if(!npc || npc->getDestroy() || !se || !se->m_bOnline || se->ID_Parent!=65535 ||
        !coop_world_is_bound_mirror_entity(se) || npc->cNameSect()!=se->s_name)return false;
    if(event.dead()) {
        const auto found=tracks.find(local);
        const u32 local_life=coop_world_object_life(local);
        const bool witnessed=local_stalker_ragdolls.count(event.life) ||
            (found!=tracks.end() && found->second.host_life==event.life && found->second.local_life==local_life);
        if(!CoopMirrorStalkerDeathAccess::apply(*npc,event,preflight,witnessed))return false;
    } else if(npc->AlreadyDie() || npc->GetfHealth()<=0)return false;
    if(preflight)return true;
    if(event.dead()){se->m_game_death_time=event.game_death;se->o_Position=npc->Position();tracks.erase(local);}
    else npc->SetfHealth(event.health);
    se->set_health(event.health);
    return se->get_health()==event.health && npc->GetfHealth()==event.health;
}
void update(CAI_Stalker* object)
{
    const auto it=tracks.find(object->ID());if(it==tracks.end())return;
    const auto& track=it->second;
    const u32 now=coop_presentation_time_ms();u16 local=65535;
    if(!object->g_Alive() || object->getDestroy() || now-track.last>1500 ||
        !coop_world_resolve(track.scope,track.host_life,local) || local!=object->ID() ||
        coop_world_object_life(local)!=track.local_life) {tracks.erase(it);return;}
    const auto pose=track.root.sample(now);
    Fvector pos;pos.set(pose.x,pose.y,pose.z);
    auto* support=object->character_physics_support();
    auto* movement=support?support->movement():nullptr;
    if(movement && movement->CharacterExist()) {
        movement->SetPosition(pos);movement->SetVelocity(0,0,0);
    }
    object->XFORM().setHPB(pose.yaw,0,0);object->XFORM().c=pos;object->spatial_move();
}
Fmatrix* visual_root(CGameObject* object)
{
    if(tracks.empty())return nullptr;
    const auto found=tracks.find(object->ID());
    if(found==tracks.end() || !found->second.mutant)return nullptr;
    auto& track=found->second;
    u16 local=65535;
    const u32 now=coop_presentation_time_ms();
    if(now-track.last>1500 || object!=living(object->ID()) ||
        !coop_world_resolve(track.scope,track.host_life,local) || local!=object->ID() ||
        coop_world_object_life(local)!=track.local_life) {tracks.erase(found);return nullptr;}
    const auto pose=track.root.sample(now);
    Fvector angles;object->XFORM().getHPB(angles);
    track.draw.setHPB(pose.yaw,angles.y,angles.z);
    track.draw.c.set(pose.x,pose.y,pose.z);
    ++mutant_draws;
    if(!track.draw.c.similar(object->Position(),.005f))++interpolated_draws;
    return &track.draw;
}
void status()
{
    Msg("* coop mutant view animated=%u draws=%u interpolated=%u",mutants_animated,mutant_draws,interpolated_draws);
    Msg("* coop stalker view eligible=%u sent=%u received=%u animated=%u skipped=%u tracked=%u",
        unsigned(authority.size()),sent,received,animated_rows,missed,unsigned(tracks.size()));
}
}
