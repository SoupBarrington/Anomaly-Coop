#include "stdafx.h"
#include "coop_replica.h"
#include "coop_pose_interpolator.h"
#include "Actor.h"
#include "actor_defs.h"
#include "CustomOutfit.h"
#include "Inventory.h"
#include "Weapon.h"
#include "HudSound.h"
#include "ParticlesObject.h"
#include "Level.h"
#include "level_bullet_manager.h"
#include "WeaponAmmo.h"
#include "xrServer.h"
#include "../xrEngine/xr_object.h"
#include "../xrEngine/SkeletonMotions.h"
#include "../Include/xrRender/Kinematics.h"
#include "../Include/xrRender/KinematicsAnimated.h"

uint32_t coop_presentation_time_ms()
{
    // Use the same unpaused, high-resolution clock for receiving and drawing poses.
    return Device.TimerAsync_MMT();
}

namespace
{
template<size_t N> bool copy_text(char (&dst)[N], const char* src)
{
    if (!src) src = "";
    if (strlen(src) >= N) return false;
    xr_strcpy(dst, src);
    return true;
}

bool resource_name(const char* s)
{
    return s && !strstr(s, "..") && !strchr(s, ':') && s[0] != '/' && s[0] != '\\';
}

void clip_name(IKinematicsAnimated* animated, MotionID id, char (&name)[96])
{
    name[0] = 0;
    if (!animated || !id.valid() || id.slot >= animated->LL_MotionsSlotCount()) return;
    // shared_motions is a ref-counted handle; names are portable, ids are not.
    auto motions = animated->LL_MotionsSlot(id.slot);
    for (const auto& entry : *motions.cycle())
        if (entry.second == id.idx) { copy_text(name, entry.first.c_str()); return; }
}

// Session server record, deliberately outside xrServer::entities and A-Life.
// It owns the existing hold, not another allocation from the normal generator.
// This is not a CSE_Actor (nor an NPC with scripts/inventory).
class CCoopReplicaServer
{
public:
    xrServer* server;
    u32 epoch;
    u16 id;
    coop_wire::Appearance appearance;
    coop_wire::Pose pose;
    CCoopReplicaServer(xrServer* s, u32 e, u16 i, const coop_wire::Appearance& a)
        : server(s), epoch(e), id(i), appearance(a), pose(a.pose) {}
    bool can_save() const { return false; }
};

// Session-owned visual. No CGameObject::net_Spawn, Lua, schedule, physics,
// actor pointers, save/export list or STYPE_VISIBLEFORAI. Only the net-id lookup
// and the renderer's spatial database see this object; the session updates it.
class CCoopReplica : public CObject
{
    IRenderVisual* m_item = nullptr;
    Fmatrix m_item_offset;
    u16 m_right = BI_NONE, m_left = BI_NONE;
    char m_item_section[128] = {};
    uint8_t m_addons = 0;
    HUD_SOUND_COLLECTION_LAYERED* m_shot_sounds = nullptr;
    CParticlesObject* m_flame = nullptr;
    shared_str m_flame_name;
    u32 m_muzzle_log = 0;
    char m_clips[3][96] = {};
    bool m_unknown_logged = false;
    float m_pitch = 0;
    CCoopPoseInterpolator m_pose;
    bool m_frozen = false;
    struct FrozenTracks : IUpdateTracksCallback
    {
        bool operator()(float, IKinematicsAnimated&) override { return true; }
    } m_frozen_tracks;
    static void pitch_bone(CBoneInstance* bone, float factor)
    {
        auto self = static_cast<CCoopReplica*>(bone->callback_param());
        const Fvector position = bone->mTransform.c;
        Fmatrix rotation; rotation.setXYZ(-self->m_pitch * factor, 0, 0);
        bone->mTransform.mulA_43(rotation);
        bone->mTransform.c = position;
    }
    static void spine_callback(CBoneInstance* b) { pitch_bone(b, .2f); }
    static void shoulder_callback(CBoneInstance* b) { pitch_bone(b, .7f); }
    static void head_callback(CBoneInstance* b) { pitch_bone(b, .1f); }
    u16 actor_bone(const char* key) const
    {
        auto kinematics = Visual()->dcast_PKinematics();
        return kinematics && pSettings->line_exist(cNameSect(), key)
            ? kinematics->LL_BoneID(pSettings->r_string(cNameSect(), key)) : BI_NONE;
    }
    static void set_bone_visible(IKinematics* model, const char* name, bool visible)
    {
        const u16 id = model->LL_BoneID(name);
        if (id != BI_NONE) model->LL_SetBoneVisible(id, visible ? TRUE : FALSE, TRUE);
    }
    void show_addons(const char* section, uint8_t addons)
    {
        auto model = m_item ? m_item->dcast_PKinematics() : nullptr;
        if (!model || !section || !section[0]) return;
        auto shown = [&](const char* key, uint8_t bit)
        {
            if (!pSettings->line_exist(section, key)) return false;
            const int status = pSettings->r_s32(section, key);
            if (status == 1) return true;
            if (status == 2) return (addons & bit) != 0;
            return false;
        };
        const bool scope = shown("scope_status", 1);
        const bool launcher = shown("grenade_launcher_status", 2);
        const bool silencer = shown("silencer_status", 4);
        const bool modular = pSettings->line_exist(section, "modular_attachments") &&
            pSettings->r_bool(section, "modular_attachments");
        model->CalculateBones_Invalidate();
        if (modular)
        {
            set_bone_visible(model, "wpn_scope", false);
            set_bone_visible(model, "wpn_scoped_hide", !scope);
            set_bone_visible(model, "wpn_scoped_unhide", scope);
        }
        else
            set_bone_visible(model, "wpn_scope", scope);
        set_bone_visible(model, "wpn_silencer", silencer);
        set_bone_visible(model, "wpn_launcher", launcher);
        model->CalculateBones(TRUE);
    }
    void bind_actor()
    {
        auto kinematics = Visual()->dcast_PKinematics();
        const u16 spine = kinematics->LL_BoneID("bip01_spine1");
        const u16 shoulder = kinematics->LL_BoneID("bip01_spine2");
        const u16 head = kinematics->LL_BoneID("bip01_head");
        if (spine != BI_NONE) kinematics->LL_GetBoneInstance(spine).set_callback(bctCustom, spine_callback, this);
        if (shoulder != BI_NONE) kinematics->LL_GetBoneInstance(shoulder).set_callback(bctCustom, shoulder_callback, this);
        if (head != BI_NONE) kinematics->LL_GetBoneInstance(head).set_callback(bctCustom, head_callback, this);
        m_right = actor_bone("weapon_bone0");
        m_left = actor_bone("weapon_bone1");
    }
    void set_held_item(const char* item, uint8_t addons)
    {
        char previous[128];
        xr_strcpy(previous, m_item_section);
        stop_flame();
        Render->model_Delete(m_item);
        m_item = nullptr;
        m_item_offset.identity();
        m_addons = addons & 7;
        xr_strcpy(m_item_section, item ? item : "");
        m_left = actor_bone("weapon_bone1");
        if (!m_item_section[0]) { release_shot_sounds(); return; }
        if (pSettings->section_exist(m_item_section) && pSettings->line_exist(m_item_section, "hand_dependence") &&
            pSettings->r_s32(m_item_section, "hand_dependence") == 1)
            m_left = actor_bone("weapon_bone2"); // same one-handed basis as CWeapon::UpdateXForm
        if (!pSettings->section_exist(m_item_section) || !pSettings->line_exist(m_item_section, "visual") ||
            m_right == BI_NONE)
        {
            Msg("! coop item visual unavailable: %s", m_item_section);
            release_shot_sounds();
            return;
        }
        const char* model = pSettings->r_string(m_item_section, "visual");
        if (!resource_name(model) || !Render->models_Exists(model))
        {
            Msg("! coop item visual unavailable: %s", m_item_section);
            release_shot_sounds();
            return;
        }
        m_item = Render->model_Create(model);
        if (auto item_kinematics = m_item->dcast_PKinematics()) item_kinematics->CalculateBones(TRUE);
        if (pSettings->line_exist(m_item_section, "orientation"))
        {
            Fvector rotation = pSettings->r_fvector3(m_item_section, "orientation");
            rotation.mul(PI / 180.f);
            m_item_offset.setHPB(rotation.x, rotation.y, rotation.z);
        }
        if (pSettings->line_exist(m_item_section, "position"))
            m_item_offset.translate_over(pSettings->r_fvector3(m_item_section, "position"));
        show_addons(m_item_section, m_addons);
        if (xr_strcmp(previous, m_item_section)) load_shot_sounds();
        Msg("* coop item attached section=%s model=%s right=%u support=%u addons=%u",
            m_item_section, model, m_right, m_left, m_addons);
    }
    void release_shot_sounds() { xr_delete(m_shot_sounds); }
    void stop_flame()
    {
        if (!m_flame) return;
        m_flame->SetAutoRemove(true);
        m_flame->Stop();
        m_flame = nullptr;
        m_flame_name = "";
    }
    void load_shot_sounds()
    {
        release_shot_sounds();
        if (!m_item_section[0]) return;
        m_shot_sounds = xr_new<HUD_SOUND_COLLECTION_LAYERED>();
        auto load = [&](const char* line, const char* alias)
        {
            if (pSettings->line_exist(m_item_section, line))
                m_shot_sounds->LoadSound(m_item_section, line, alias, false, sg_SourceType);
        };
        load("snd_shoot", "sndShot");
        load("snd_silncer_shot", "sndSilencer");
        load("snd_shoot_grenade", "sndGrenade");
    }
    bool silenced() const
    {
        if (!pSettings->line_exist(m_item_section, "silencer_status")) return false;
        const int status = pSettings->r_s32(m_item_section, "silencer_status");
        if (status == 1) return true;
        return status == 2 && (m_addons & 4) != 0;
    }
    bool item_world(Fmatrix& world) const
    {
        if (!m_item || m_right == BI_NONE || !Visual()) return false;
        auto kinematics = Visual()->dcast_PKinematics();
        if (!kinematics) return false;
        const Fmatrix& right = kinematics->LL_GetTransform(m_right);
        Fmatrix local = right;
        if (m_left != BI_NONE)
        {
            Fvector along, side, normal;
            along.sub(kinematics->LL_GetTransform(m_left).c, right.c);
            if (along.square_magnitude() > EPS_S)
            {
                along.normalize(); side.crossproduct(right.j, along);
                if (side.square_magnitude() > EPS_S)
                {
                    side.normalize(); normal.crossproduct(along, side); normal.normalize();
                    local.set(side, normal, along, right.c);
                }
            }
        }
        Fmatrix attached; attached.mul_43(XFORM(), local); world.mul_43(attached, m_item_offset);
        return true;
    }
    void burst(const char* key, const Fmatrix& xform)
    {
        if (!pSettings->line_exist(m_item_section, key)) return;
        const char* name = pSettings->r_string(m_item_section, key);
        if (!name || !name[0]) return;
        auto* particles = CParticlesObject::Create(name, TRUE);
        if (!particles) return;
        particles->SetXFORM(xform);
        particles->Play(false);
    }
    void flame(const char* key, const Fmatrix& xform)
    {
        if (!pSettings->line_exist(m_item_section, key)) return;
        const char* name = pSettings->r_string(m_item_section, key);
        if (!name || !name[0]) return;
        if (m_flame && m_flame_name.size() && !xr_strcmp(m_flame_name.c_str(), name) &&
            m_flame->IsLooped() && m_flame->IsPlaying())
        {
            m_flame->SetXFORM(xform);
            return;
        }
        stop_flame();
        m_flame = CParticlesObject::Create(name, FALSE);
        if (!m_flame) return;
        m_flame_name = name;
        m_flame->SetXFORM(xform);
        m_flame->Play(false);
    }
public:
    bool can_save() const { return false; }
    bool register_schedule() const override { return false; }
    bool initialize(const CCoopReplicaServer& state)
    {
        m_item_offset.identity();
        setID(state.id);
        cName_set(state.appearance.name);
        cNameSect_set(state.appearance.section);
        cNameVisual_set(state.appearance.visual);
        auto kinematics = Visual() ? Visual()->dcast_PKinematics() : nullptr;
        if (!kinematics || !Visual()->dcast_PKinematicsAnimated()) return false;
        bind_actor();
        set_held_item(state.appearance.item, state.appearance.addons);
        apply(state.pose);
        update();
        setReady(TRUE);
        setVisible(TRUE);
        setEnabled(FALSE);
        spatial.type &= ~(STYPE_VISIBLEFORAI | STYPE_COLLIDEABLE | STYPE_OBSTACLE);
        spatial_register();
        return true;
    }
    bool apply_look(const coop_wire::Appearance& appearance)
    {
        if (m_frozen) return true;
        const bool visual_changed = !*cNameVisual() || xr_strcmp(cNameVisual().c_str(), appearance.visual) != 0;
        if (visual_changed)
        {
            cNameVisual_set(appearance.visual);
            auto kinematics = Visual() ? Visual()->dcast_PKinematics() : nullptr;
            if (!kinematics || !Visual()->dcast_PKinematicsAnimated()) return false;
            bind_actor();
            // A new skeleton is in bind pose. Cached clip names would make the
            // next pose skip PlayCycle, so the body stays flat until the clip changes.
            for (auto& clip : m_clips) clip[0] = 0;
        }
        if (visual_changed || xr_strcmp(m_item_section, appearance.item) != 0 || m_addons != (appearance.addons & 7))
            set_held_item(appearance.item, appearance.addons);
        if (visual_changed)
            apply(appearance.pose);
        return true;
    }
    ~CCoopReplica() override
    {
        if (Visual() && Visual()->dcast_PKinematicsAnimated())
            Visual()->dcast_PKinematicsAnimated()->SetUpdateTracksCalback(nullptr);
        stop_flame();
        release_shot_sounds();
        Render->model_Delete(m_item);
    }
    void freeze()
    {
        m_frozen = true;
        // Drop into a corpse pose instead of freezing mid-stride; a frozen
        // running frame reads as an unnatural corpse and keeps the skeleton's
        // last animated transform, which is what made nearby contact trigger
        // overlapping collision sounds on the client.
        if (auto animated = Visual() ? Visual()->dcast_PKinematicsAnimated() : nullptr)
        {
            auto death = animated->ID_Cycle_Safe("death_init");
            if (death.valid()) animated->PlayCycle(death);
            animated->SetUpdateTracksCalback(&m_frozen_tracks);
        }
        // Take the body out of the spatial database so the local player's
        // physics/collision queries (footsteps, contact sounds) no longer hit
        // the frozen corpse. Rendering is unaffected: renderable_Render draws
        // the visual directly.
        spatial_unregister();
    }
    void apply(const coop_wire::Pose& p)
    {
        if (m_frozen) return;
        m_pose.receive(p, coop_presentation_time_ms());
        auto animated = Visual()->dcast_PKinematicsAnimated();
        for (unsigned part = 0; part < 3; ++part)
        {
            if (!p.clips[part][0] || !strcmp(m_clips[part], p.clips[part])) continue;
            copy_text(m_clips[part], p.clips[part]);
            auto id = animated->ID_Cycle_Safe(p.clips[part]);
            if (id.valid()) animated->PlayCycle(id);
            else if (!m_unknown_logged)
            {
                m_unknown_logged = true;
                Msg("! coop unknown animation ignored: %s", p.clips[part]);
            }
        }
    }
    void update()
    {
        if (m_frozen) return;
        const auto pose = m_pose.sample(coop_presentation_time_ms());
        m_pitch = angle_normalize_signed(pose.pitch);
        // Actor_Movement uses rotateY(-yaw); setHPB(-yaw,0,0) is its inverse.
        XFORM().rotateY(-pose.yaw);
        Position().set(pose.x, pose.y, pose.z);
        auto animated = Visual()->dcast_PKinematicsAnimated();
        animated->UpdateTracks();
        auto k = Visual()->dcast_PKinematics();
        k->CalculateBones_Invalidate();
        k->CalculateBones(TRUE);
        if (m_item)
            if (auto item_k = m_item->dcast_PKinematics())
            {
                item_k->CalculateBones_Invalidate();
                item_k->CalculateBones(TRUE);
            }
        if (m_flame && !m_flame->IsLooped() && !m_flame->IsPlaying() && !m_flame->PSI_alive())
            stop_flame();
        spatial_move();
    }
    bool fire_point(uint8_t mode, Fmatrix& world, Fvector& position)
    {
        if (m_frozen || !m_item_section[0] || !Visual()) return false;
        auto kinematics = Visual()->dcast_PKinematics();
        if (!kinematics) return false;
        kinematics->CalculateBones_Invalidate();
        kinematics->CalculateBones(TRUE);
        if (!item_world(world)) return false;
        const bool quiet = mode == 0 && silenced();
        const char* point_key = "fire_point";
        if (mode == 1 && pSettings->line_exist(m_item_section, "fire_point2")) point_key = "fire_point2";
        else if (quiet && pSettings->line_exist(m_item_section, "fire_point_silencer")) point_key = "fire_point_silencer";
        if (!pSettings->line_exist(m_item_section, point_key)) return false;
        world.transform_tiny(position, pSettings->r_fvector3(m_item_section, point_key));
        return true;
    }
    void muzzle(uint8_t mode, const Fvector& direction)
    {
        Fmatrix world;
        Fvector position;
        if (!fire_point(mode, world, position)) return;
        const bool quiet = mode == 0 && silenced();
        Fmatrix particles = world;
        if (direction.square_magnitude() > EPS_S)
        {
            particles.k.normalize(direction);
            Fvector up; up.set(0.f, 1.f, 0.f);
            particles.i.crossproduct(up, particles.k);
            if (particles.i.square_magnitude() < EPS_S)
                particles.i.crossproduct(Fvector().set(1.f, 0.f, 0.f), particles.k);
            particles.i.normalize();
            particles.j.crossproduct(particles.k, particles.i);
        }
        particles.c.set(position);
        const char* flame_key = "flame_particles";
        const char* smoke_key = "smoke_particles";
        if (mode == 1 && pSettings->line_exist(m_item_section, "flame_particles_2")) flame_key = "flame_particles_2";
        else if (quiet && pSettings->line_exist(m_item_section, "silencer_flame_particles"))
        {
            flame_key = "silencer_flame_particles";
            if (pSettings->line_exist(m_item_section, "silencer_smoke_particles")) smoke_key = "silencer_smoke_particles";
        }
        flame(flame_key, particles);
        burst(smoke_key, particles);
        if (mode == 0) burst("shot_particles", particles);
        const char* alias = mode == 1 ? "sndGrenade" : (quiet ? "sndSilencer" : "sndShot");
        if (m_shot_sounds)
        {
            if (!m_shot_sounds->FindSoundItem(alias, false) && m_shot_sounds->FindSoundItem("sndShot", false))
                alias = "sndShot";
            if (m_shot_sounds->FindSoundItem(alias, false))
                m_shot_sounds->PlaySound(alias, position, this, false);
        }
        const u32 now = coop_presentation_time_ms();
        if (u32(now - m_muzzle_log) >= 250)
        {
            m_muzzle_log = now;
            Msg("* coop muzzle section=%s mode=%u", m_item_section, mode);
        }
    }
    void renderable_Render() override
    {
        Render->set_Transform(&XFORM());
        Render->add_Visual(Visual());
        Visual()->getVisData().hom_frame = Device.dwFrame;
        Fmatrix world;
        if (!item_world(world)) return;
        Render->set_Transform(&world);
        Render->add_Visual(m_item);
    }
};

CCoopReplicaServer* replica_server = nullptr;
CCoopReplica* replica = nullptr;
CLevel* replica_level = nullptr;
}

bool coop_capture_pose(coop_wire::Pose& p)
{
    auto actor = Actor();
    if (!actor || !actor->Visual()) return false;
    p.x = actor->Position().x; p.y = actor->Position().y; p.z = actor->Position().z;
    p.yaw = actor->Orientation().yaw; p.pitch = actor->Orientation().pitch;
    p.movement = (actor->MovingState() & mcCrouch ? 1 : 0) | (actor->AnyMove() ? 2 : 0);
    auto animated = actor->Visual()->dcast_PKinematicsAnimated();
    clip_name(animated, actor->m_current_legs, p.clips[0]);
    clip_name(animated, actor->m_current_torso, p.clips[1]);
    clip_name(animated, actor->m_current_head, p.clips[2]);
    return true;
}

bool coop_capture_appearance(coop_wire::Appearance& a)
{
    auto actor = Actor();
    if (!actor || !actor->g_Alive() || !coop_capture_pose(a.pose)) return false;
    auto outfit = actor->GetOutfit();
    auto item = actor->inventory().ActiveItem();
    uint8_t addons = 0;
    if (item)
        if (auto* weapon = smart_cast<CWeapon*>(&item->object()))
            addons = weapon->GetAddonsState() & 7;
    a.addons = addons;
    return copy_text(a.section, actor->cNameSect().c_str()) &&
        copy_text(a.visual, actor->cNameVisual().c_str()) &&
        copy_text(a.outfit, outfit ? outfit->cNameSect().c_str() : "") &&
        copy_text(a.item, item ? item->object().cNameSect().c_str() : "") &&
        copy_text(a.name, actor->Name() && actor->Name()[0] ? actor->Name() : "player");
}

bool coop_validate_appearance(const coop_wire::Appearance& a)
{
    if (!pSettings->section_exist(a.section) || !resource_name(a.visual) || !Render->models_Exists(a.visual))
    {
        Msg("! coop missing actor visual section=%s visual=%s", a.section, a.visual);
        return false;
    }
    // Validate before either side creates a visible body. No fallback stalker.
    IRenderVisual* model = Render->model_Create(a.visual);
    const bool valid = model && model->dcast_PKinematics() && model->dcast_PKinematicsAnimated();
    Render->model_Delete(model);
    if (!valid) Msg("! coop actor visual is not animated: %s", a.visual);
    if (a.addons & ~7) return false;
    return valid;
}

bool coop_create_replica(xrServer* server, u32 epoch, u16 id, const coop_wire::Appearance& a)
{
    if (replica || !g_pGameLevel || Level().Server != server || Level().Objects.net_Find(id) ||
        !server->CoopIDs().Attach(id, epoch)) return false;
    replica_server = xr_new<CCoopReplicaServer>(server, epoch, id, a);
    replica = xr_new<CCoopReplica>();
    if (!replica->initialize(*replica_server))
    {
        xr_delete(replica); xr_delete(replica_server);
        server->CoopIDs().Detach(id, epoch);
        return false;
    }
    replica_level = &Level();
    Level().Objects.net_Register(replica);
    Msg("* coop replica spawned id=%u name=%s visual=%s outfit=%s item=%s addons=%u",
        id, a.name, a.visual, a.outfit, a.item, a.addons);
    return true;
}

bool coop_update_replica_appearance(const coop_wire::Appearance& a)
{
    if (!replica || !replica_server || !replica->apply_look(a)) return false;
    replica_server->appearance = a;
    Msg("* coop replica look visual=%s outfit=%s item=%s addons=%u",
        a.visual, a.outfit[0] ? a.outfit : "none", a.item[0] ? a.item : "none", a.addons);
    return true;
}

void coop_destroy_replica()
{
    if (!replica) return;
    replica->setVisible(FALSE);
    replica->spatial_unregister();
    if (g_pGameLevel == replica_level && Level().Objects.net_Find(replica->ID()) == replica)
        Level().Objects.net_Unregister(replica);
    if (g_pGameLevel && Level().Server == replica_server->server)
        replica_server->server->CoopIDs().Detach(replica_server->id, replica_server->epoch);
    Msg("* coop replica removed id=%u", replica->ID());
    xr_delete(replica); xr_delete(replica_server); replica_level = nullptr;
}

void coop_apply_pose(const coop_wire::Pose& pose)
{
    if (!replica) return;
    replica_server->pose = pose;
    replica->apply(pose);
}

void coop_update_replica() { if (replica) replica->update(); }
bool coop_local_alive() { return Actor() && Actor()->g_Alive(); }
void coop_freeze_replica() { if (replica) replica->freeze(); }
void coop_play_muzzle(uint8_t mode, float x, float y, float z)
{
    if (!replica) return;
    Fvector direction; direction.set(x, y, z);
    replica->muzzle(mode, direction);
}
bool coop_replica_fire_point(uint8_t mode, float& x, float& y, float& z)
{
    if (!replica) return false;
    Fmatrix world;
    Fvector position;
    if (!replica->fire_point(mode, world, position)) return false;
    x = position.x; y = position.y; z = position.z;
    return true;
}
void coop_observer_tracer(uint8_t mode, float x, float y, float z)
{
    if (!replica || !g_pGameLevel || mode > 1) return;
    Fvector direction; direction.set(x, y, z);
    if (direction.square_magnitude() < EPS_S) return;
    direction.normalize();
    float mx = 0.f, my = 0.f, mz = 0.f;
    if (!coop_replica_fire_point(mode, mx, my, mz)) return;
    const char* weapon = replica_server ? replica_server->appearance.item : "";
    if (!weapon || !weapon[0] || !pSettings->section_exist(weapon) ||
        !pSettings->line_exist(weapon, "ammo_class") || !pSettings->line_exist(weapon, "bullet_speed") ||
        !pSettings->line_exist(weapon, "fire_distance")) return;
    string256 ammo;
    _GetItem(pSettings->r_string(weapon, "ammo_class"), 0, ammo);
    if (!ammo[0] || !pSettings->section_exist(ammo)) return;
    CCartridge cartridge;
    cartridge.Load(ammo, 0);
    if (cartridge.bullet_material_idx == u16(-1)) return;
    const float speed = pSettings->r_float(weapon, "bullet_speed");
    const float range = pSettings->r_float(weapon, "fire_distance");
    if (!std::isfinite(speed) || speed <= 0.f || !std::isfinite(range) || range <= 0.f) return;
    Fvector origin; origin.set(mx, my, mz);
    Level().BulletManager().AddBullet(origin, direction, speed, 0.01f, 0.f, replica->ID(), u16(-1),
        ALife::eHitTypeFireWound, range, cartridge, 1.f, false);
}
bool coop_has_replica() { return replica != nullptr; }
const char* coop_replica_name() { return replica_server ? replica_server->appearance.name : "none"; }
