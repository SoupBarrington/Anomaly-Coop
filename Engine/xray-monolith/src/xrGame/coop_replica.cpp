#include "stdafx.h"
#include "coop_replica.h"
#include "coop_pose_interpolator.h"
#include "Actor.h"
#include "actor_defs.h"
#include "CustomOutfit.h"
#include "Inventory.h"
#include "Level.h"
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
        auto k = Visual()->dcast_PKinematics();
        if (!k || !Visual()->dcast_PKinematicsAnimated()) return false;
        const u16 spine = k->LL_BoneID("bip01_spine1");
        const u16 shoulder = k->LL_BoneID("bip01_spine2");
        const u16 head = k->LL_BoneID("bip01_head");
        if (spine != BI_NONE) k->LL_GetBoneInstance(spine).set_callback(bctCustom, spine_callback, this);
        if (shoulder != BI_NONE) k->LL_GetBoneInstance(shoulder).set_callback(bctCustom, shoulder_callback, this);
        if (head != BI_NONE) k->LL_GetBoneInstance(head).set_callback(bctCustom, head_callback, this);
        auto bone = [&](const char* key) -> u16
        {
            return pSettings->line_exist(state.appearance.section, key)
                ? k->LL_BoneID(pSettings->r_string(state.appearance.section, key)) : BI_NONE;
        };
        m_right = bone("weapon_bone0"); m_left = bone("weapon_bone1");
        const char* item = state.appearance.item;
        if (item[0] && pSettings->section_exist(item) && pSettings->line_exist(item, "hand_dependence") &&
            pSettings->r_s32(item, "hand_dependence") == 1)
            m_left = bone("weapon_bone2"); // same one-handed basis as CWeapon::UpdateXForm
        if (item[0] && pSettings->section_exist(item) && pSettings->line_exist(item, "visual"))
        {
            const char* model = pSettings->r_string(item, "visual");
            if (resource_name(model) && Render->models_Exists(model) && m_right != BI_NONE)
            {
                m_item = Render->model_Create(model);
                if (auto item_k = m_item->dcast_PKinematics()) item_k->CalculateBones(TRUE);
                if (pSettings->line_exist(item, "orientation"))
                {
                    Fvector rotation = pSettings->r_fvector3(item, "orientation");
                    rotation.mul(PI / 180.f);
                    m_item_offset.setHPB(rotation.x, rotation.y, rotation.z);
                }
                if (pSettings->line_exist(item, "position"))
                    m_item_offset.translate_over(pSettings->r_fvector3(item, "position"));
                Msg("* coop item attached section=%s model=%s right=%u support=%u", item, model, m_right, m_left);
            }
            else Msg("! coop item visual unavailable: %s", item);
        }
        apply(state.pose);
        update();
        setReady(TRUE);
        setVisible(TRUE);
        setEnabled(FALSE);
        spatial.type &= ~(STYPE_VISIBLEFORAI | STYPE_COLLIDEABLE | STYPE_OBSTACLE);
        spatial_register();
        return true;
    }
    ~CCoopReplica() override
    {
        if (Visual() && Visual()->dcast_PKinematicsAnimated())
            Visual()->dcast_PKinematicsAnimated()->SetUpdateTracksCalback(nullptr);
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
        spatial_move();
    }
    void renderable_Render() override
    {
        Render->set_Transform(&XFORM());
        Render->add_Visual(Visual());
        Visual()->getVisData().hom_frame = Device.dwFrame;
        if (!m_item || m_right == BI_NONE) return;
        auto k = Visual()->dcast_PKinematics();
        const Fmatrix& right = k->LL_GetTransform(m_right);
        Fmatrix local = right;
        if (m_left != BI_NONE)
        {
            Fvector d, r, n;
            d.sub(k->LL_GetTransform(m_left).c, right.c);
            if (d.square_magnitude() > EPS_S)
            {
                d.normalize(); r.crossproduct(right.j, d);
                if (r.square_magnitude() > EPS_S)
                {
                    r.normalize(); n.crossproduct(d, r); n.normalize();
                    local.set(r, n, d, right.c);
                }
            }
        }
        Fmatrix attached, world; attached.mul_43(XFORM(), local); world.mul_43(attached, m_item_offset);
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
    Msg("* coop local snapshot outfit=%s item=%s", outfit ? outfit->cNameSect().c_str() : "none",
        item ? item->object().cNameSect().c_str() : "none (empty active slot)");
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
    Msg("* coop replica spawned id=%u name=%s visual=%s outfit=%s item=%s", id, a.name, a.visual, a.outfit, a.item);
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
bool coop_has_replica() { return replica != nullptr; }
const char* coop_replica_name() { return replica_server ? replica_server->appearance.name : "none"; }
