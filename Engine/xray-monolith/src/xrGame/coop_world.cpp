#include "stdafx.h"
#include "MainMenu.h"
#include "pch_script.h"
#include "../../xrServerEntities/script_engine.h"
#include "coop_world.h"
#include "coop_session.h"
#include "relation_registry.h"
#include "alife_registry_container.h"
#include "actor.h"
#include "BreakableObject.h"
#include "Hit.h"
#include "coop_pickup_game.h"
#include "script_game_object.h"
#include "coop_shot_game.h"
#include "coop_harvest.h"
#include "coop_stalker_view.h"
#include "coop_inventory_game.h"
#include "ai/monsters/poltergeist/poltergeist.h"
#include "../xrServerEntities/character_info.h"
#include "../xrServerEntities/specific_character.h"
#include "character_community.h"
#include "inventory_upgrade_root.h"
#include "Level_Bullet_Manager.h"
#include "game_cl_single.h"
void coop_refresh_loot(u16 owner);
#include "coop_world_journal.h"
#include "coop_bootstrap_tail.h"
#include "coop_journal_window.h"
#include "coop_journal_transfer.h"
#include "coop_pose_sample.h"
#include "coop_selected_baseline.h"
#include "coop_loaded_compare.h"
#include "coop_initial_scalars.h"
#include "coop_initial_pose.h"
#include "coop_selected_replay.h"
#include "coop_spawn_replay.h"
#include "coop_parent_plan.h"
#include "coop_parent_queue.h"
#include "coop_native_spawn.h"
#include "coop_native_item_state.h"
#include "coop_native_dog_state.h"
#include "space_restriction_manager.h"
#include "inventory.h"
#include "InventoryOwner.h"
#include "InventoryBox.h"
#include "level_graph.h"
#include "ai_object_location.h"
#include "characterphysicssupport.h"
#include "PHMovementControl.h"
#include "../xrPhysics/PhysicsShell.h"
#include "../xrPhysics/IPHWorld.h"
#include "../xrPhysics/phvalide.h"
#include "../xrServerEntities/PHSynchronize.h"
#include "coop_snapshot_bundle.h"
#include "coop_capture_boundary.h"
#include "coop_capture_fields.h"
#include "eatable_item.h"
#include "coop_world_domains.h"
#include "coop_snapshot_ids.h"
#include "coop_offline_schedule_gate.h"
#include "alife_object_registry.h"
#include "alife_graph_registry.h"
#include "alife_group_registry.h"
#include "alife_schedule_registry.h"
#include "alife_story_registry.h"
#include "game_graph.h"
#include "game_level_cross_table.h"
#include "Level.h"
#include "xrServer.h"
#include "Actor.h"
#include "xrServer_Objects_ALife_Items.h"
#include "ai/stalker/ai_stalker.h"
#include "ai_space.h"
#include "alife_simulator.h"
#include "../xrEngine/xr_ioconsole.h"
#include "../xrEngine/Engine.h"
#include "../xrCore/rt_compressor.h"
#include <bcrypt.h>
#include <set>
#include <cmath>
#pragma comment(lib, "bcrypt.lib")

extern string_path g_last_saved_game;
extern XRCORE_API string_path g_bug_report_file;
extern BOOL psNET_direct_connect;
namespace
{
string_path basename = {}, paths[5] = {};
bool allocated = false, started = false;
const CALifeObjectRegistry* capture_registry = nullptr;
const CALifeObjectRegistry* loaded_registry = nullptr;
const CALifeObjectRegistry* journal_registry = nullptr;
coop_world::Journal authority_journal;
coop_world::BootstrapTail bootstrap_tail;
coop_world::JournalWindowCursor window_cursor;
bool journal_failed = false;
void mark_journal_failure(const char* stage,unsigned line)
{
    if(!journal_failed) {
        Msg("! coop authority journal stopped source=%s line=%u sequence=%llu",stage,line,
            static_cast<unsigned long long>(authority_journal.sequence()));
        FlushLog();
    }
    journal_failed=true;
}
uint64_t journal_save_rejected = 0;
std::map<uint32_t,coop_world::PoseSample> journal_poses;
uint64_t journal_pose_emitted=0,journal_pose_deferred=0;
coop_world::SelectedBaseline selected_baseline;
std::vector<uint8_t> selected_baseline_bytes;
uint64_t selected_baseline_serial=0;
bool selected_baseline_valid=false;
coop_world_wire::SnapshotBundleManifest selected_bundle;
std::array<uint8_t,coop_world_wire::SnapshotBundleManifest::wire_bytes> selected_bundle_bytes{};
bool selected_bundle_valid=false;
std::map<uint32_t,CoopRuntimeReady> selected_ready_pending;
coop_world::ParentCommitQueue parent_queue;
uint64_t selected_ready_emitted=0,selected_ready_cancelled=0;
std::set<uint32_t> journal_dead_lives;
uint64_t journal_death_emitted=0;
std::map<uint16_t,coop_world::ObjectDomain> capture_domains;
std::vector<coop_world::SnapshotID> capture_ids;
// Published authority topology survives temporary snapshot capture cleanup.
std::vector<coop_world::SnapshotID> parent_catalog;
std::set<uint32_t> journal_birth_pending;
std::vector<coop_world::StalkerVitals> snapshot_stalkers;
std::map<u16,u32> switched_stalkers;
std::map<u16,u32> spawned_inventory;
std::map<u16,u32> moved_inventory;
std::map<u32,std::vector<u8>> published_inventory;
std::map<u32,coop_world::InventoryGroundPose> ground_poses;
u32 ground_pose_time=0;
u32 inventory_sample_time=0;
std::map<u16,u32> watched_boxes,watched_squads;
std::map<u32,u32> published_memberships;
std::set<u32> departed_squads;
u32 squad_sample_time=0;
bool squads_dirty=false;
std::map<u32,std::vector<u8>> published_box_access;
u32 box_sample_time=0;
std::map<u16,coop_world::StalkerVitals> stalker_corpses;
u32 corpse_sample_time=0;
// Dead bodies are published once, after the shell sleeps or two seconds pass.
// A kick on the authority must not drag the mirror's corpse through the level.
struct MutantCorpseWatch { u32 seen=0; bool published=false; };
std::map<uint32_t,MutantCorpseWatch> mutant_corpse_watch;
std::set<uint32_t> local_mutant_ragdoll;
std::map<u16,u32> stalker_corpse_seen;
std::set<u16> stalker_corpse_settled;
struct StalkerExit {
    coop_world::Scope scope;
    coop_world::StalkerPresence event;
    std::map<u16,CSE_Abstract*> objects;
};
StalkerExit mirror_stalker_exit;
struct BoundRetirementWork {
    coop_world::Scope scope;
    coop_world::BoundRetirement event{};
    CSE_ALifeDynamicObject* object=nullptr;
    u16 id=65535,owner=65535;
    u32 local_life=0;
};
BoundRetirementWork mirror_retirement;
struct CoopRootRemoval {u16 local;u32 host_life,local_life;CSE_ALifeDynamicObject* server;u32 owner_life;bool actor_pickup;bool offline=false;bool ground_item=false;};
std::vector<CoopRootRemoval> mirror_root_removals;
coop_world::Scope mirror_removal_scope;
bool capture_failed = false;
uint32_t capture_callback_failures=0;
std::vector<coop_world::CapturedFields> capture_fields;
coop_world::CaptureBoundary capture_field_boundary;
bool capture_fields_active=false,capture_field_failed=false;
bool capture_fields_started=false;
uint64_t capture_field_checks=0,capture_field_reads=0;
unsigned capture_field_objects=0;
uint64_t capture_write_attempts=0;
coop_world::SnapshotBindings loaded_bindings;
std::map<u16,uint32_t> personal_roots;
coop_world::MirrorAudit mirror_audit;
coop_world::MutationAudit mutation_audit;
const char* mutation_names[]={"alife_spawn","alife_release","server_spawn","server_destroy","take","reject","hit"};
void report_mutation_audit()
{
    const auto c=mutation_audit.snapshot();
    for(unsigned k=0;k<coop_world::MutationAudit::kinds;++k)
        for(unsigned p=0;p<3;++p) for(unsigned d=0;d<4;++d) {
            const auto count=c[(k*3+p)*4+d];
            if(count) Msg("* coop mutation count op=%s phase=%u bucket=%u total=%llu sampled=%llu enforcement=observe",
                mutation_names[k],p,d,count,(std::min)(count,uint64_t(coop_world::MutationAudit::samples)));
        }
}
coop_world::OfflineScheduleGate offline_gate;
bool materialization_failed=false, materialization_sealed=false;
void report_stalker_audit(const coop_world::MirrorAudit::Counts& c)
{
    Msg("* coop stalker mirror schedule_blocked=%llu frame_blocked=%llu handler_blocked=%llu vision_blocked=%llu schedule_run=%llu frame_run=%llu handler_run=%llu",
        c[9],c[10],c[11],c[12],c[13],c[14],c[15]);
    Msg("* coop monster mirror schedule_blocked=%llu frame_blocked=%llu vision_blocked=%llu sound_blocked=%llu schedule_run=%llu frame_run=%llu sound_run=%llu",
        c[16],c[17],c[18],c[19],c[20],c[21],c[22]);
    Msg("* coop deletion protected_blocked=%llu policy=bound_common_subtree",c[static_cast<unsigned>(coop_world::MirrorWork::ProtectedDeleteBlocked)]);
    Msg("* coop ownership protected_blocked=%llu policy=bound_common_subtree",c[static_cast<unsigned>(coop_world::MirrorWork::ProtectedOwnershipBlocked)]);
    Msg("* coop spawn attached_blocked=%llu policy=bound_common_owner",c[static_cast<unsigned>(coop_world::MirrorWork::AttachedSpawnBlocked)]);
    Msg("* coop hit protected_blocked=%llu policy=bound_common_target",c[static_cast<unsigned>(coop_world::MirrorWork::ProtectedHitBlocked)]);
    Msg("* coop ammo_transfer protected_blocked=%llu policy=common_receiver_or_source",c[static_cast<unsigned>(coop_world::MirrorWork::ProtectedAmmoTransferBlocked)]);
    Msg("* coop population blocked=%llu policy=authority_only",c[static_cast<unsigned>(coop_world::MirrorWork::PopulationBlocked)]);
    Msg("* coop direct_state protected_blocked=%llu",c[static_cast<unsigned>(coop_world::MirrorWork::ProtectedStateBlocked)]);
    Msg("* coop spawn_id blocked=%llu policy=authority_only",c[static_cast<unsigned>(coop_world::MirrorWork::SpawnIdBlocked)]);
    Msg("* coop server_root blocked=%llu",c[static_cast<unsigned>(coop_world::MirrorWork::ServerRootBlocked)]);
    Msg("* coop root_factory blocked=%llu personal_allowed=%llu",c[static_cast<unsigned>(coop_world::MirrorWork::RootSpawnBlocked)],c[static_cast<unsigned>(coop_world::MirrorWork::PersonalRootAllowed)]);
    Msg("* coop server_spawn protected_blocked=%llu runtime_bolt_allowed=%llu",c[static_cast<unsigned>(coop_world::MirrorWork::ServerSpawnBlocked)],c[static_cast<unsigned>(coop_world::MirrorWork::ServerBoltAllowed)]);
}
void audit_snapshot_domains()
{
    using namespace coop_world;
    const auto& alife = ai().alife();
    const auto* actor = alife.graph().actor();
    if (!actor || !ai().game_graph().valid_vertex_id(actor->m_tGraphID)) {
        Msg("! coop domains: actor graph unavailable"); return;
    }
    const auto level = ai().game_graph().vertex(actor->m_tGraphID)->level_id();
    std::vector<DomainNode> nodes;
    const auto& objects = alife.objects().objects();
    nodes.reserve(objects.size());
    for (const auto& pair : objects) {
        auto* object = pair.second;
        ObjectKind kind = ObjectKind::Other;
        if (smart_cast<CSE_ALifeCreatureActor*>(object)) kind = ObjectKind::Actor;
        else if (object->s_flags.is(M_SPAWN_OBJECT_ASPLAYER)) kind = ObjectKind::Invalid;
        else if (smart_cast<CSE_ALifeCreatureAbstract*>(object)) kind = ObjectKind::Creature;
        else if (smart_cast<CSE_ALifeInventoryItem*>(object)) kind = ObjectKind::Item;
        ObjectLocation location = ObjectLocation::Invalid;
        if (ai().game_graph().valid_vertex_id(object->m_tGraphID))
            location = ai().game_graph().vertex(object->m_tGraphID)->level_id() == level ?
                ObjectLocation::CurrentMap : ObjectLocation::OtherMap;
        nodes.push_back({object->ID,object->ID_Parent,kind,location});
    }
    std::map<uint16_t,ObjectDomain> domains;
    if (!classify_domains(nodes,domains)) { Msg("! coop domains: invalid registry keys"); return; }
    if (capture_registry) capture_domains = domains;
    unsigned counts[7] = {};
    unsigned life_missing = 0;
    std::set<uint32_t> life_ids;
    uint32_t actor_life = 0;
    for (const auto& pair : domains) ++counts[static_cast<unsigned>(pair.second)];
    for (const auto& pair : objects) {
        uint32_t life = 0;
        if (!alife.objects().coop_life_id(pair.first,life) || !life_ids.insert(life).second) ++life_missing;
        if (pair.second == actor) actor_life = life;
    }
    Msg("* coop domains audit total=%u actor=%u personal=%u creatures=%u items=%u other=%u other_map=%u invalid=%u (diagnostic only)",
        static_cast<unsigned>(nodes.size()),counts[0],counts[1],counts[2],counts[3],counts[4],counts[5],counts[6]);
    Msg("* coop life ids total=%u unique=%u missing_or_duplicate=%u actor_local=%u actor_life=%u (host-local catalog)",
        static_cast<unsigned>(objects.size()),static_cast<unsigned>(life_ids.size()),life_missing,actor->ID,actor_life);
    unsigned reported = 0;
    for (const auto& pair : domains) {
        if (pair.second != ObjectDomain::Invalid) continue;
        const auto found = objects.find(pair.first);
        if (found != objects.end()) Msg("! coop domains unresolved id=%u parent=%u section=%s graph=%u",
            pair.first,found->second->ID_Parent,*found->second->s_name,found->second->m_tGraphID);
        if (++reported == 8) break;
    }
    FlushLog();
}
bool allocate_name()
{
    if (allocated) return false;
    string_path save_directory_path;
    const char* save_directory = FS.update_path(save_directory_path, "$game_saves$", "");
    if (!CreateDirectoryA(save_directory, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    u8 random[16];
    if (BCryptGenRandom(nullptr, random, sizeof(random), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return false;
    char suffix[33];
    for (unsigned i = 0; i < 16; ++i) sprintf_s(suffix + i * 2, 3, "%02x", random[i]);
    xr_sprintf(basename, "coop_boot_%s", suffix);
    const char* extensions[] = { ".scop", ".scoc", ".scop.part", ".scoc.part", ".lock" };
    for (unsigned i = 0; i != 5; ++i) {
        string_path relative; xr_sprintf(relative, "%s%s", basename, extensions[i]);
        FS.update_path(paths[i], "$game_saves$", relative);
        if (GetFileAttributesA(paths[i]) != INVALID_FILE_ATTRIBUTES) return false;
    }
    HANDLE h = CreateFileA(paths[4], GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h); allocated = true; return true;
}
bool read_file(const char* path, std::vector<u8>& data)
{
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size; bool ok = GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart <= coop_world_wire::max_file;
    if (ok) {
        data.resize(size_t(size.QuadPart)); DWORD count = 0;
        ok = ReadFile(h, data.data(), DWORD(data.size()), &count, nullptr) && count == data.size();
    }
    CloseHandle(h); return ok;
}
bool write_file(const char* path, const std::vector<u8>& data)
{
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD count = 0;
    bool ok = WriteFile(h, data.data(), DWORD(data.size()), &count, nullptr) && count == data.size();
    if (ok) ok = FlushFileBuffers(h) != FALSE;
    CloseHandle(h); return ok;
}
}
void coop_world_cleanup()
{
    capture_fields_active=false;capture_fields_started=false;capture_fields.clear();
    materialization_failed=materialization_sealed=false;
    offline_gate.cancel_pending();
    mirror_audit.cancel_pending();
    personal_roots.clear();
    mirror_stalker_exit={};mirror_retirement={};
    loaded_bindings.clear(); loaded_registry = nullptr;
    local_mutant_ragdoll.clear();mutant_corpse_watch.clear();stalker_corpse_seen.clear();stalker_corpse_settled.clear();
    if (allocated) for (const auto& path : paths) DeleteFileA(path);
    allocated = false; started = false; basename[0] = 0;
}
bool coop_world_journal_begin(const coop_world::Scope& scope)
{
    if (!ai().get_alife() || !authority_journal.begin(scope)) return false;
    journal_registry = &ai().alife().objects();
    capture_fields_active=false;capture_fields_started=false;capture_fields.clear();capture_field_failed=false;
    capture_field_checks=capture_field_reads=capture_write_attempts=0;capture_field_objects=0;
    capture_callback_failures=0;
    journal_dead_lives.clear();journal_death_emitted=0;
    parent_queue.clear();parent_catalog.clear();journal_birth_pending.clear();
    selected_ready_pending.clear();selected_ready_emitted=selected_ready_cancelled=0;
    selected_baseline={};selected_baseline_bytes.clear();selected_baseline_serial=0;selected_baseline_valid=false;
    selected_bundle={};selected_bundle_bytes={};selected_bundle_valid=false;
    journal_poses.clear();mutant_corpse_watch.clear();
    journal_pose_emitted=journal_pose_deferred=0;
    journal_failed = false; journal_save_rejected = 0;
    return true;
}
void coop_world_journal_end()
{
    coop_world_bootstrap_tail_release();
    coop_world_window_release();
    watched_squads.clear();published_memberships.clear();departed_squads.clear();squads_dirty=false;squad_sample_time=0;
    watched_boxes.clear();published_box_access.clear();box_sample_time=0;
    ground_poses.clear();ground_pose_time=0;published_inventory.clear();inventory_sample_time=0;spawned_inventory.clear();moved_inventory.clear();stalker_corpses.clear();stalker_corpse_seen.clear();stalker_corpse_settled.clear();switched_stalkers.clear();snapshot_stalkers.clear();authority_journal.end(); journal_registry = nullptr;
    capture_fields_active=false;capture_fields_started=false;capture_fields.clear();capture_field_failed=false;
    capture_field_checks=capture_field_reads=capture_write_attempts=0;capture_field_objects=0;
    capture_callback_failures=0;
    journal_dead_lives.clear();journal_death_emitted=0;
    parent_queue.clear();parent_catalog.clear();journal_birth_pending.clear();
    selected_ready_pending.clear();selected_ready_emitted=selected_ready_cancelled=0;
    selected_baseline={};selected_baseline_bytes.clear();selected_baseline_serial=0;selected_baseline_valid=false;
    selected_bundle={};selected_bundle_bytes={};selected_bundle_valid=false;
    journal_poses.clear();mutant_corpse_watch.clear();
    journal_pose_emitted=journal_pose_deferred=0;
    journal_failed = false; journal_save_rejected = 0;
}
void coop_world_journal_status()
{
    Msg("* coop journal active=%u sequence=%llu records=%u bytes=%u failed=%u save_rejected=%llu coverage=creatures,stalkers,squads,inventory,containers,ownership,pose,condition,death",
        authority_journal.scope().valid()?1:0,static_cast<unsigned long long>(authority_journal.sequence()),
        static_cast<unsigned>(authority_journal.size()),static_cast<unsigned>(authority_journal.payload_bytes()),
        journal_failed?1:0,static_cast<unsigned long long>(journal_save_rejected));
    coop_world::JournalRecord last;
    Msg("* coop capture callbacks failures=%u last_attempt=1",capture_callback_failures);
    Msg("* coop capture writes attempts=%llu policy=reject_snapshot_only",static_cast<unsigned long long>(capture_write_attempts));
    Msg("* coop capture fields objects=%u checks=%llu reads=%llu failed=%u atomic=0",
        capture_field_objects,static_cast<unsigned long long>(capture_field_checks),
        static_cast<unsigned long long>(capture_field_reads),capture_field_failed?1:0);
    Msg("* coop dog_death emitted=%llu tracked=%u mode=observe",
        static_cast<unsigned long long>(journal_death_emitted),static_cast<unsigned>(journal_dead_lives.size()));
    Msg("* coop selected_ready pending=%u emitted=%llu cancelled=%llu mode=observe",
        static_cast<unsigned>(selected_ready_pending.size()),
        static_cast<unsigned long long>(selected_ready_emitted),static_cast<unsigned long long>(selected_ready_cancelled));
    Msg("* coop baseline valid=%u rows=%u bytes=%u snapshot=%llu base=%llu mode=observe fields_only=1",
        selected_baseline_valid?1:0,static_cast<unsigned>(selected_baseline.rows.size()),
        static_cast<unsigned>(selected_baseline_bytes.size()),static_cast<unsigned long long>(selected_baseline.checkpoint.snapshot_id),
        static_cast<unsigned long long>(selected_baseline.checkpoint.base_sequence));
    Msg("* coop bundle valid=%u bytes=%u snapshot=%llu base=%llu mode=host_snapshot atomic=0",
        selected_bundle_valid?1:0,selected_bundle_valid?static_cast<unsigned>(selected_bundle_bytes.size()):0,
        static_cast<unsigned long long>(selected_bundle.checkpoint().snapshot_id),
        static_cast<unsigned long long>(selected_bundle.checkpoint().base_sequence));
    Msg("* coop pose_sample interval_ms=%u emitted=%llu deferred=%llu tracked=%u",
        coop_world::pose_interval_ms,static_cast<unsigned long long>(journal_pose_emitted),
        static_cast<unsigned long long>(journal_pose_deferred),static_cast<unsigned>(journal_poses.size()));
    if (authority_journal.latest(last)) {
        const char* kinds[]={"spawn","state","parent","destroy","registry_add","registry_remove","registry_parent","selected_ready","actor_pickup","actor_drop","creature_offline","stalker_vitals","stalker_presence","bound_remove","stalker_birth","inventory_birth","inventory_move","inventory_contents","storage_box","squad","inventory_ground_pose","ground_presence"};
        const auto kind=static_cast<unsigned>(last.kind);
        Msg("* coop journal last sequence=%llu kind=%s life=%llu parent_life=%llu bytes=%u tag=%u",
            static_cast<unsigned long long>(last.sequence),kind<sizeof(kinds)/sizeof(kinds[0])?kinds[kind]:"invalid",
            static_cast<unsigned long long>(last.life),static_cast<unsigned long long>(last.parent_life),
            static_cast<unsigned>(last.payload.size()),last.kind!=coop_world::JournalKind::SelectedReady && last.payload.size()>1?unsigned(last.payload[1]):0);
        if (last.kind==coop_world::JournalKind::State && last.payload.size()==18 && last.payload[0]==1 && last.payload[1]==5)
            Msg("* coop journal last dog_death health=%.9g level_time=%u game_time=%llu",
                coop_world::selected_get_float(last.payload.data()+2),coop_world_wire::read32(last.payload.data()+6),
                static_cast<unsigned long long>(coop_world_wire::get(last.payload.data()+10,8)));
        if (last.kind==coop_world::JournalKind::State && last.payload.size()==6 && last.payload[0]==1 && last.payload[1]==4)
            Msg("* coop journal last medkit_condition=%.9g",coop_world::selected_get_float(last.payload.data()+2));
        if (last.kind==coop_world::JournalKind::State && last.payload.size()==6 && last.payload[0]==1 && last.payload[1]==2) {
            const uint32_t bits=coop_world_wire::read32(last.payload.data()+2); float health=0;
            std::memcpy(&health,&bits,sizeof(health));
            Msg("* coop journal last dog_health=%.9g alive=%u",health,health>0?1:0);
        }
        if (last.kind==coop_world::JournalKind::State && last.payload.size()==51 && last.payload[0]==1 && last.payload[1]==3) {
            float position[3] = {};
            for (unsigned i=0;i<3;++i) {
                const uint32_t bits=coop_world_wire::read32(last.payload.data()+3+(9+i)*4);
                std::memcpy(&position[i],&bits,sizeof(float));
            }
            Msg("* coop journal last root_pose section=%s position=%.6g,%.6g,%.6g tracked=%u",
                last.payload[2]==1?"mutant":"medkit",position[0],position[1],position[2],static_cast<unsigned>(journal_poses.size()));
        }
    }
}
void coop_world_sample_poses(bool force)
{
    if (!journal_registry || journal_failed || !g_pGameLevel) return;
    // Called on the main frame before simulation, and immediately around save.
    // Sampling is not a mutation barrier: an A->B->A callback can be invisible.
    const uint32_t now=GetTickCount();
    std::map<uint32_t,coop_world::PoseSample> next;
    for (u32 i=0;i<Level().Objects.o_count();++i) {
        auto* object=smart_cast<CGameObject*>(Level().Objects.o_get_by_iterator(i));
        if (!object || object->getDestroy() || Level().Objects.net_Find(object->ID())!=object) continue;
        const auto* name=*object->cNameSect();
        if (!name) continue;
        const uint8_t section=coop_world::selected_kind(name);
        if (!section) continue;
        auto* server=journal_registry->object(object->ID(),true);
        // Attached item transforms are not world-space authority poses. A later
        // detach re-enters the cache and emits a fresh root pose for the same life.
        if (!server || !server->m_bOnline || server->ID_Parent!=65535 || xr_strcmp(*server->s_name,name)) continue;
        uint32_t life=0;
        if (!journal_registry->coop_life_id(object->ID(),life) || next.size()>=65535) {
            mark_journal_failure(__FUNCTION__,__LINE__); return;
        }
        if(parent_queue.pending_life(life)||journal_birth_pending.count(life))continue;
        const auto& m=object->XFORM();
        std::array<float,12> pose={{m.i.x,m.i.y,m.i.z,m.j.x,m.j.y,m.j.z,m.k.x,m.k.y,m.k.z,m.c.x,m.c.y,m.c.z}};
        auto* creature=object->cast_entity_alive();
        if(section==1 && creature && creature->AlreadyDie() && !coop_world::canonical_ragdoll_pose(pose)) {
            Msg("! coop corpse transform section=%s id=%u life=%u basis=%.6f %.6f %.6f / %.6f %.6f %.6f / %.6f %.6f %.6f",
                name,object->ID(),life,pose[0],pose[1],pose[2],pose[3],pose[4],pose[5],pose[6],pose[7],pose[8]);
            mark_journal_failure(__FUNCTION__,__LINE__);return;
        }
        for (float value:pose) if (!std::isfinite(value)) { mark_journal_failure(__FUNCTION__,__LINE__); return; }
        if (next.count(life)) { mark_journal_failure(__FUNCTION__,__LINE__); return; }
        if(section==1 && creature && creature->AlreadyDie()) {
            auto* holder=object->cast_physics_shell_holder();
            auto* shell=holder?holder->PPhysicsShell():nullptr;
            auto& watch=mutant_corpse_watch[life];
            if(!watch.seen)watch.seen=now;
            const u32 age=now-watch.seen;
            const bool asleep=age>=300 && shell && shell->isActive() && !shell->isEnabled();
            if(watch.published || (!asleep && age<2000)) {
                const auto kept=journal_poses.find(life);
                if(kept!=journal_poses.end())next.emplace(life,kept->second);
                else next.emplace(life,coop_world::PoseSample{pose,now});
                continue;
            }
            watch.published=true;
            Msg("* coop mutant corpse settled life=%u asleep=%u",life,unsigned(asleep));
        }
        const auto old=journal_poses.find(life);
        if (old!=journal_poses.end() && !old->second.due(pose,now,force)) {
            if (old->second.pose!=pose) ++journal_pose_deferred;
            next.emplace(life,old->second);
            continue;
        }
        std::vector<uint8_t> payload(51);payload[0]=1;payload[1]=3;payload[2]=section;
        for (unsigned n=0;n<12;++n) {
            uint32_t bits=0;std::memcpy(&bits,&pose[n],sizeof(bits));
            coop_world_wire::write32(payload.data()+3+n*4,bits);
        }
        const auto result=authority_journal.append(authority_journal.scope(),coop_world::JournalKind::State,life,0,payload);
        if (result!=coop_world::JournalResult::Ok) { mark_journal_failure(__FUNCTION__,__LINE__); return; }
        ++journal_pose_emitted;
        next.emplace(life,coop_world::PoseSample{pose,now});
    }
    journal_poses.swap(next);
}
static void coop_world_stalker_health(u16 id,u32 life,float health);
void coop_world_committed_dog_health(CGameObject* object,float before,float after)
{
    if (before!=after) coop_world_capture_local_write(object);
    if (before==after || !journal_registry || journal_failed || !object || !g_pGameLevel ||
        Level().Objects.net_Find(object->ID())!=object) return;
    const auto* section=*object->cNameSect();
    if(const u32 watched=coop_stalker_view::watched(object->ID())) {
        if(after>0)coop_world_stalker_health(object->ID(),watched,after);
        return;
    }
    if (coop_world::selected_kind(section)!=1) return;
    auto* server=journal_registry->object(object->ID(),true);
    if (!server || !server->m_bOnline || xr_strcmp(*server->s_name,section)) return;
    uint32_t life=0;
    if (!journal_registry->coop_life_id(object->ID(),life) || !std::isfinite(after)) {
        mark_journal_failure(__FUNCTION__,__LINE__); return;
    }
    // A native hit can cross zero frames before the death callback. Publishing
    // that intermediate value creates a living corpse at a window boundary.
    // Completed death carries its own exact health and attribution.
    if(journal_birth_pending.count(life) || (after<=0 && !journal_dead_lives.count(life)))return;
    // Absolute committed runtime health, not Hit input or a completed death event.
    static_assert(sizeof(float)==sizeof(uint32_t),"health capture requires float32");
    uint32_t bits=0; std::memcpy(&bits,&after,sizeof(bits));
    std::vector<uint8_t> payload(6); payload[0]=1; payload[1]=2;
    coop_world_wire::write32(payload.data()+2,bits);
    const auto result=authority_journal.append(authority_journal.scope(),coop_world::JournalKind::State,life,0,payload);
    if (result!=coop_world::JournalResult::Ok) mark_journal_failure(__FUNCTION__,__LINE__);
}
CoopLifeRemoval coop_world_prepare_life_removal(const CALifeObjectRegistry& registry,CSE_ALifeDynamicObject* object)
{
    CoopLifeRemoval result;
    if (&registry!=journal_registry || journal_failed || !object) return result;
    const uint8_t section=coop_world::selected_kind(*object->s_name);
    if (!section) return result;
    // The whole A-Life registry is in the bootstrap save. Observe these selected
    // lives even when personal/offline/on another map, to invalidate a mixed save.
    // They MUST NOT be interpreted as common-map Spawn/Destroy import commands.
    uint32_t life=0;
    if (registry.object(object->ID,true)!=object || !registry.coop_life_id(object->ID,life)) {
        mark_journal_failure(__FUNCTION__,__LINE__); return result;
    }
    result.life=life; result.section=section;
    return result;
}
CoopBoundRemoval coop_world_prepare_bound_removal(const CALifeObjectRegistry& registry,CSE_ALifeDynamicObject* object)
{
    if(&registry!=journal_registry || journal_failed || !object || parent_catalog.empty())return {};
    u32 life=0;
    if(!registry.coop_life_id(object->ID,life))return {};
    const auto row=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& r){return r.life==life;});
    if(row==parent_catalog.end() || row->local!=object->ID || row->section!=*object->s_name)return {};
    if(row->domain==coop_world::ObjectDomain::OtherMap && !row->online) {
        u32 parent=0;
        if(row->parent!=65535) {
            const auto p=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& e){return e.local==row->parent;});
            if(p==parent_catalog.end() || p->domain!=coop_world::ObjectDomain::OtherMap)return {};
            parent=p->life;
        }
        return {life,parent,object->ID,false,false,false,true};
    }
    if(row->parent==65535 && row->domain==coop_world::ObjectDomain::CommonOther && smart_cast<CSE_ALifeOnlineOfflineGroup*>(object))
        return {life,0,object->ID,row->online,false,true};
    if(row->parent==65535 && ((row->domain==coop_world::ObjectDomain::CommonCreature && smart_cast<CSE_ALifeHumanStalker*>(object)) ||
        (row->domain==coop_world::ObjectDomain::CommonOther && smart_cast<CSE_ALifeInventoryBox*>(object))))
        return {life,0,object->ID,row->online};
    if(row->domain==coop_world::ObjectDomain::Personal && row->online && smart_cast<CSE_ALifeInventoryItem*>(object) &&
        !coop_world::shared_consumable(*object->s_name) && row->parent!=65535 &&
        smart_cast<CSE_ALifeCreatureActor*>(registry.object(row->parent,true))) {
        u32 actor=0;if(registry.coop_life_id(row->parent,actor))return {life,actor,object->ID,true,true};
    }
    if(row->domain!=coop_world::ObjectDomain::CommonItem || !smart_cast<CSE_ALifeInventoryItem*>(object) ||
        ((row->online || row->parent==65535) && coop_world::shared_consumable(*object->s_name)))return {};
    if(row->parent==65535)return {life,0,object->ID,row->online};
    const auto owner=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& r){return r.local==row->parent;});
    if(owner==parent_catalog.end())return {};
    const auto* storage=registry.object(owner->local,true);
    if(!((owner->domain==coop_world::ObjectDomain::CommonCreature && smart_cast<const CSE_ALifeHumanStalker*>(storage)) ||
         (owner->domain==coop_world::ObjectDomain::CommonOther && smart_cast<const CSE_ALifeInventoryBox*>(storage))))return {};
    return {life,owner->life,object->ID,row->online};
}
void coop_world_removed_bound(const CALifeObjectRegistry& registry,const CoopBoundRemoval& r)
{
    if(&registry!=journal_registry || !r.life || journal_failed)return;
    const auto row=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& s){return s.life==r.life;});
    if(r.offmap) {
        if(row==parent_catalog.end() || registry.object(r.id,true) ||
            std::any_of(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& s){return s.parent==r.id;}) ||
            authority_journal.append(authority_journal.scope(),coop_world::JournalKind::BoundRemove,r.life,r.owner,{3,0})!=coop_world::JournalResult::Ok) {
            mark_journal_failure(__FUNCTION__,__LINE__);return;
        }
        watched_squads.erase(r.id);selected_ready_pending.erase(r.life);journal_birth_pending.erase(r.life);journal_poses.erase(r.life);mutant_corpse_watch.erase(r.life);
        parent_catalog.erase(row);return;
    }
    if(r.squad) {
        if(row==parent_catalog.end() || registry.object(r.id,true) ||
            authority_journal.append(authority_journal.scope(),coop_world::JournalKind::Squad,r.life,0,
                {1,u8(coop_world::SquadOp::Retire)})!=coop_world::JournalResult::Ok) {mark_journal_failure(__FUNCTION__,__LINE__);return;}
        watched_squads.erase(r.id);departed_squads.erase(r.life);
        for(auto it=published_memberships.begin();it!=published_memberships.end();)
            if(it->second==r.life)it=published_memberships.erase(it);else ++it;
        parent_catalog.erase(row);return;
    }
    if(row==parent_catalog.end() || registry.object(r.id,true) ||
        std::any_of(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& s){return s.parent==r.id;}) ||
        authority_journal.append(authority_journal.scope(),coop_world::JournalKind::BoundRemove,r.life,r.owner,
            {static_cast<u8>(r.personal?2:1),static_cast<u8>(r.online)})!=coop_world::JournalResult::Ok) {
        mark_journal_failure(__FUNCTION__,__LINE__);return;
    }
    if(!r.owner) {
        coop_stalker_view::unbind_host(r.id,r.life);switched_stalkers.erase(r.id);stalker_corpses.erase(r.id);
    }
    published_box_access.erase(r.life);watched_boxes.erase(r.id);
    published_inventory.erase(r.life);parent_catalog.erase(row);selected_ready_pending.erase(r.life);journal_birth_pending.erase(r.life);journal_poses.erase(r.life);mutant_corpse_watch.erase(r.life);
    Msg("* coop bound removal published life=%u owner=%u online=%u",r.life,r.owner,unsigned(r.online));
}
static void coop_world_watch_new_squad(const CALifeObjectRegistry& registry,CSE_ALifeDynamicObject* object)
{
    if(&registry!=journal_registry || !parent_queue.active() || !smart_cast<CSE_ALifeOnlineOfflineGroup*>(object))return;
    u32 life=0;
    if(registry.coop_life_id(object->ID,life)){watched_squads[object->ID]=life;squads_dirty=true;}
}
void coop_world_registered_life(const CALifeObjectRegistry& registry,CSE_ALifeDynamicObject* object)
{
    coop_world_watch_new_squad(registry,object);
    const auto entry=coop_world_prepare_life_removal(registry,object);
    if (!entry.life) return;
    if(parent_queue.active())journal_birth_pending.insert(entry.life);
    const auto result=authority_journal.append(authority_journal.scope(),coop_world::JournalKind::RegistryAdd,
        entry.life,0,{1,entry.section});
    if (result!=coop_world::JournalResult::Ok) mark_journal_failure(__FUNCTION__,__LINE__);
}
static CoopLifeRemoval tracked_inventory_edge(CSE_ALifeDynamicObject* item)
{
    if(!parent_queue.active() || !item || !item->m_bOnline || !smart_cast<CSE_ALifeInventoryItem*>(item))return {};
    const auto life=coop_world_object_life(item->ID);
    if(!life || smart_cast<CSE_ALifeItemBolt*>(item))return {};
    if(item->ID_Parent!=65535 && smart_cast<CSE_ALifeCreatureActor*>(journal_registry->object(item->ID_Parent,true)))
        return {life,3};
    const auto found=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& r) {
        return r.life==life && r.local==item->ID && r.online && (r.domain==coop_world::ObjectDomain::CommonItem || r.domain==coop_world::ObjectDomain::Personal);
    });
    return found==parent_catalog.end()?CoopLifeRemoval{}:CoopLifeRemoval{life,3};
}
CoopParentChange coop_world_prepare_parent_change(CSE_Abstract* object)
{
    CoopParentChange change;
    if (!journal_registry || journal_failed || !object) return change;
    auto* dynamic=smart_cast<CSE_ALifeDynamicObject*>(object);
    // A runtime-only item may first enter A-Life in OnDetach. Its registration
    // is observed separately; there was no prior registered parent life.
    if (!dynamic || !journal_registry->object(object->ID,true)) return change;
    auto entry=coop_world_prepare_life_removal(*journal_registry,dynamic);
    if(!entry.life)entry=tracked_inventory_edge(dynamic);
    if (!entry.life) return change;
    uint32_t parent_life=0;
    if (object->ID_Parent!=65535 && !journal_registry->coop_life_id(object->ID_Parent,parent_life)) {
        mark_journal_failure(__FUNCTION__,__LINE__); return change;
    }
    const auto& scope=authority_journal.scope();
    change.session=scope.session; change.map=scope.map; change.epoch=scope.authority_epoch;
    change.life=entry.life; change.section=entry.section;
    change.id=object->ID; change.parent=object->ID_Parent; change.parent_life=parent_life;
    return change;
}
bool coop_world_capture_native_ready(CSE_ALifeDynamicObject*,const coop_world::SelectedState&,std::vector<uint8_t>&);
bool coop_world_queue_parent_event(CoopParentChange change,uint32_t parent)
{
    // Only lives already classified by a native snapshot may enter the common stream.
    if(change.section!=2 || parent_catalog.empty())return false;
    auto item=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& r){return r.life==change.life;});
    using coop_world::ObjectDomain;
    if(item==parent_catalog.end() || !item->online || item->local!=change.id || !coop_world::shared_consumable(item->section.c_str()) ||
        (item->domain!=ObjectDomain::CommonItem && item->domain!=ObjectDomain::Personal))return false;
    const auto actor=std::find_if(parent_catalog.begin(),parent_catalog.end(),[](const coop_world::SnapshotID& r){
        return r.domain==ObjectDomain::Actor && r.online && r.parent==65535;
    });
    const bool pickup=actor!=parent_catalog.end() && !change.parent_life && parent==actor->life;
    const bool drop=actor!=parent_catalog.end() && change.parent_life==actor->life && !parent;
    const auto common_owner=[&](uint32_t life) {
        if(!life)return true;
        const auto owner=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& r){return r.life==life;});
        return owner!=parent_catalog.end() && owner->online && coop_world::common_domain(owner->domain);
    };
    if(!pickup && !drop && (!common_owner(change.parent_life) || !common_owner(parent)))return false;
    std::vector<uint8_t> native;
    if(drop) {
        auto* server=journal_registry->object(change.id,true);
        auto* object=smart_cast<CGameObject*>(Level().Objects.net_Find(change.id));
        auto* inventory=object?object->cast_inventory_item():nullptr;
        auto* edible=inventory?inventory->cast_eatable_item():nullptr;
        if(!server || server->ID_Parent!=65535 || !edible){mark_journal_failure(__FUNCTION__,__LINE__);return true;}
        coop_world::SelectedState state;state.life=change.life;state.section=2;
        state.graph=server->m_tGraphID;state.node=server->m_tNodeID;
        state.uses=edible->GetRemainingUses();state.max_uses=edible->GetMaxUses();state.condition=inventory->GetCondition();
        uint32_t previous=0;
        if(!parent_queue.committed_parent(change.life,previous)) {
            state.parent_life=actor->life;
            if(item->domain!=ObjectDomain::Personal || item->parent!=actor->local ||
                !parent_queue.add(authority_journal.scope(),state)){mark_journal_failure(__FUNCTION__,__LINE__);return true;}
            state.parent_life=0;
        }
        // The server already detached the item. Capture this exact top-level
        // native packet before another ownership commit can overwrite its parent.
        state.pose[0]=state.pose[4]=state.pose[8]=1;
        coop_world::JournalRecord record{1,coop_world::JournalKind::SelectedReady,change.life,0,{}};
        coop_world::ClassifiedReady ready;
        if(!coop_world_capture_native_ready(server,state,record.payload) || !coop_world::decode_classified_ready(record,ready) ||
            ready.domain!=ObjectDomain::CommonItem){mark_journal_failure(__FUNCTION__,__LINE__);return true;}
        native=std::move(ready.spawn_bundle);
    }
    // add_offline_impl reattaches saved inventory after destroying the native
    // online tree. Both the snapshot edge and the committed owner are still
    // that same life; the mirror never observed an intervening ground item.
    const auto* entity=journal_registry->object(change.id,true);
    u32 committed=0;
    if(!change.parent_life && parent && entity && !entity->m_bOnline && item->parent==entity->ID_Parent &&
        parent_queue.committed_parent(change.life,committed) && committed==parent) {
        const auto* owner=journal_registry->object(entity->ID_Parent,true);
        if(owner && !owner->m_bOnline && coop_world_object_life(owner->ID)==parent)return true;
    }
    uint64_t ticket=0;
    if(!parent_queue.commit(authority_journal.scope(),change.life,change.parent_life,parent,GetTickCount(),ticket,std::move(native))) {
        Msg("! coop parent queue mismatch id=%u life=%u from=%u to=%u online=%u",change.id,change.life,change.parent_life,parent,entity?unsigned(entity->m_bOnline):2u);
        mark_journal_failure(__FUNCTION__,__LINE__);
    }
    return true;
}
void coop_world_committed_parent_change(CoopParentChange change,bool destroying)
{
    if (!journal_registry || journal_failed || !change.life) return;
    const auto& scope=authority_journal.scope();
    if (scope.session!=change.session || scope.map!=change.map || scope.authority_epoch!=change.epoch) return;
    // Resolve the recorded life after callbacks, without touching the old pointer.
    auto* object=journal_registry->object(change.id,true);
    uint32_t life=0,parent_life=0;
    if (!object || !journal_registry->coop_life_id(change.id,life) || life!=change.life) {
        mark_journal_failure(__FUNCTION__,__LINE__); return;
    }
    if (object->ID_Parent!=65535 && !journal_registry->coop_life_id(object->ID_Parent,parent_life)) {
        mark_journal_failure(__FUNCTION__,__LINE__); return;
    }
    if (object->ID_Parent==change.parent && parent_life==change.parent_life) return;
    if(change.section==3) {
        if(!destroying)moved_inventory[change.id]=life;
        return;
    }
    if (destroying) {
        // GE_DESTROY detaches on the server before unregistering the item.
        // There is no committed ground pose or inventory transfer to replay.
        uint32_t tracked_parent=0;
        if (parent_life || (parent_queue.committed_parent(life,tracked_parent) && tracked_parent!=change.parent_life))
            mark_journal_failure(__FUNCTION__,__LINE__);
        return;
    }
    if(coop_world_queue_parent_event(change,parent_life))return;
    journal_poses.erase(life);mutant_corpse_watch.erase(life); // next root observation is immediate after ownership changes
    const auto result=authority_journal.append(authority_journal.scope(),coop_world::JournalKind::RegistryParent,
        life,parent_life,{1,change.section});
    if (result!=coop_world::JournalResult::Ok) mark_journal_failure(__FUNCTION__,__LINE__);
}
void coop_world_removed_life(const CALifeObjectRegistry& registry,CoopLifeRemoval removal)
{
    // Called only after both object and life mappings have been erased. No
    // pointer or local id is retained or dereferenced after removal.
    if (&registry!=journal_registry || journal_failed || !removal.life) return;
    selected_ready_cancelled+=selected_ready_pending.erase(removal.life);
    journal_birth_pending.erase(removal.life);
    journal_dead_lives.erase(removal.life);
    journal_poses.erase(removal.life);mutant_corpse_watch.erase(removal.life);
    uint32_t previous_owner=0;
    parent_queue.committed_parent(removal.life,previous_owner);
    for(const auto& row:parent_catalog)if(row.life==previous_owner && row.domain==coop_world::ObjectDomain::Actor){previous_owner=0;break;}
    if(parent_queue.active()&&!parent_queue.remove(authority_journal.scope(),removal.life)){mark_journal_failure(__FUNCTION__,__LINE__);return;}
    parent_catalog.erase(std::remove_if(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& row){return row.life==removal.life;}),parent_catalog.end());
    const auto result=authority_journal.append(authority_journal.scope(),coop_world::JournalKind::RegistryRemove,
        removal.life,previous_owner,{1,removal.section});
    if (previous_owner && result==coop_world::JournalResult::Ok)
        Msg("* coop attached removal captured life=%u owner=%u",removal.life,previous_owner);
    if (result!=coop_world::JournalResult::Ok) mark_journal_failure(__FUNCTION__,__LINE__);
}
void coop_world_committed_medkit_uses(CGameObject* object,u8 before,u8 after)
{
    if (before!=after) coop_world_capture_local_write(object);
    if (before==after || !journal_registry || journal_failed || !object ||
        !coop_world::shared_consumable(*object->cNameSect()) || !g_pGameLevel ||
        Level().Objects.net_Find(object->ID())!=object) return;
    auto* server = journal_registry->object(object->ID(),true);
    if (!server || xr_strcmp(*server->s_name,*object->cNameSect())) return;
    uint32_t life=0;
    if (!journal_registry->coop_life_id(object->ID(),life)) { mark_journal_failure(__FUNCTION__,__LINE__); return; }
    if(journal_birth_pending.count(life))return; // completed CRD1 carries the initial value
    if(parent_queue.pending_life(life)) { mark_journal_failure(__FUNCTION__,__LINE__);return; }
    // Personal actor inventory is not a common-world event. Follow server
    // ownership; do not infer a common root from an absent parent or a cycle.
    const CSE_ALifeDynamicObject* root=server;
    std::set<u16> seen;
    while (root) {
        if (!seen.insert(root->ID).second) { mark_journal_failure(__FUNCTION__,__LINE__); return; }
        if (smart_cast<const CSE_ALifeCreatureActor*>(root) || root->s_flags.is(M_SPAWN_OBJECT_ASPLAYER)) return;
        if (root->ID_Parent==65535) break;
        root=journal_registry->object(root->ID_Parent,true);
    }
    if (!root) { mark_journal_failure(__FUNCTION__,__LINE__); return; }
    const auto* actor=ai().alife().graph().actor();
    if (!actor || !ai().game_graph().valid_vertex_id(actor->m_tGraphID) ||
        !ai().game_graph().valid_vertex_id(root->m_tGraphID)) { mark_journal_failure(__FUNCTION__,__LINE__); return; }
    if (ai().game_graph().vertex(actor->m_tGraphID)->level_id()!=
        ai().game_graph().vertex(root->m_tGraphID)->level_id()) return;
    // Private capture payload v1: field 1 (medkit remaining uses), absolute value.
    // No decoder/import is enabled and no wire packet carries this yet.
    const auto result=authority_journal.append(authority_journal.scope(),coop_world::JournalKind::State,life,0,{1,1,after});
    if (result!=coop_world::JournalResult::Ok) mark_journal_failure(__FUNCTION__,__LINE__);
}
void coop_world_committed_medkit_condition(CGameObject* object,float before,float after)
{
    if (before!=after) coop_world_capture_local_write(object);
    if (before==after || !journal_registry || journal_failed || !object || !g_pGameLevel ||
        Level().Objects.net_Find(object->ID())!=object || object->getDestroy()) return;
    const auto* section=*object->cNameSect();
    if (!section || !coop_world::shared_consumable(section)) return;
    auto* server=journal_registry->object(object->ID(),true);
    if (!server || xr_strcmp(*server->s_name,*object->cNameSect())) return;
    uint32_t life=0;
    if (!journal_registry->coop_life_id(object->ID(),life) || !std::isfinite(after)) { mark_journal_failure(__FUNCTION__,__LINE__);return; }
    if(journal_birth_pending.count(life))return; // completed CRD1 carries the initial value
    if(parent_queue.pending_life(life)) { mark_journal_failure(__FUNCTION__,__LINE__);return; }
    // Same ownership/map boundary as remaining uses. Personal inventory is not
    // a common-world State; never infer a root from missing/cyclic ownership.
    const CSE_ALifeDynamicObject* root=server;
    std::set<u16> seen;
    while (root) {
        if (!seen.insert(root->ID).second) { mark_journal_failure(__FUNCTION__,__LINE__);return; }
        if (smart_cast<const CSE_ALifeCreatureActor*>(root) || root->s_flags.is(M_SPAWN_OBJECT_ASPLAYER)) return;
        if (root->ID_Parent==65535) break;
        root=journal_registry->object(root->ID_Parent,true);
    }
    if (!root) { mark_journal_failure(__FUNCTION__,__LINE__);return; }
    const auto* actor=ai().alife().graph().actor();
    if (!actor || !ai().game_graph().valid_vertex_id(actor->m_tGraphID) ||
        !ai().game_graph().valid_vertex_id(root->m_tGraphID)) { mark_journal_failure(__FUNCTION__,__LINE__);return; }
    if (ai().game_graph().vertex(actor->m_tGraphID)->level_id()!=
        ai().game_graph().vertex(root->m_tGraphID)->level_id()) return;
    std::vector<uint8_t> payload(6);payload[0]=1;payload[1]=4;
    coop_world::selected_put_float(payload.data()+2,after);
    if (authority_journal.append(authority_journal.scope(),coop_world::JournalKind::State,life,0,payload)!=
        coop_world::JournalResult::Ok) mark_journal_failure(__FUNCTION__,__LINE__);
}
bool coop_world_native_load_pending()
{
    // The console first queues KERNEL:start, then net_Start queues the level's loading callbacks.
    return started && (!g_loading_events.empty() || Engine.Event.Peek("KERNEL:start"));
}

void coop_world_abort()
{
    offline_gate.cancel_pending();
    mirror_audit.cancel_pending();
    if (started) Engine.Event.Defer("KERNEL:disconnect");
    started = false;
}
bool coop_world_read_selected_state(const coop_world::SnapshotID& row,coop_world::SelectedState& state)
{
    if (!journal_registry || !g_pGameLevel) return false;
    const auto* server=journal_registry->object(row.local,true);uint32_t life=0;
    if (!server || !server->m_bOnline || server->ID_Parent!=row.parent ||
        !journal_registry->coop_life_id(row.local,life) || life!=row.life || row.section!=*server->s_name) return false;
    if (row.parent!=65535) {
        uint32_t parent_life=0;
        if (!journal_registry->coop_life_id(row.parent,parent_life) || parent_life!=state.parent_life) return false;
    }
    auto* object=smart_cast<CGameObject*>(Level().Objects.net_Find(row.local));
    if (!object || object->getDestroy() || !*object->cNameSect() || row.section!=*object->cNameSect()) return false;
    state.graph=server->m_tGraphID;state.node=server->m_tNodeID;
    if (!state.parent_life) {
        const auto& m=object->XFORM();
        state.pose={{m.i.x,m.i.y,m.i.z,m.j.x,m.j.y,m.j.z,m.k.x,m.k.y,m.k.z,m.c.x,m.c.y,m.c.z}};
    }
    if (state.section==1) {
        auto* creature=object->cast_entity_alive();if (!creature) return false;
        state.health=creature->GetfHealth();
        state.dead=creature->AlreadyDie()?1:0;
        state.level_death=creature->GetLevelDeathTime();
        state.game_death=creature->GetGameDeathTime();
    } else if (state.section==2) {
        auto* item=object->cast_inventory_item();
        auto* edible=item?item->cast_eatable_item():nullptr;if (!edible) return false;
        state.condition=item->GetCondition();state.uses=edible->GetRemainingUses();state.max_uses=edible->GetMaxUses();
    } else return false;
    if(state.section==1 && state.dead && !coop_world::canonical_ragdoll_pose(state.pose))return false;
    return state.valid();
}
static void queue_inventory_birth(CSE_ALifeDynamicObject* se)
{
    if(!parent_queue.active() || !se || !smart_cast<CSE_ALifeInventoryItem*>(se) || smart_cast<CSE_ALifeItemBolt*>(se) ||
        coop_world::shared_consumable(*se->s_name))return;
    const auto life=coop_world_object_life(se->ID);
    if(life) {
        spawned_inventory[se->ID]=life;
        if(se->ID_Parent==65535)Msg("* coop inventory root observed section=%s life=%u local=%u",*se->s_name,life,se->ID);
    }
}
CoopRuntimeReady coop_world_prepare_runtime_ready(CGameObject* object)
{
    if (!journal_registry || journal_failed || !g_pGameLevel || !object ||
        Level().Objects.net_Find(object->ID())!=object || object->getDestroy()) return {};
    auto* server=journal_registry->object(object->ID(),true);
    if (!server || !*object->cNameSect() || xr_strcmp(*object->cNameSect(),*server->s_name)) return {};
    coop_world_stalker_switched(object->ID());
    const auto life=coop_world_prepare_life_removal(*journal_registry,server);
    if (!life.life) return {};
    const auto scope=authority_journal.scope();
    return {scope.session,scope.map,scope.authority_epoch,life.life,object->ID(),object};
}
static bool coop_append_killer(u16 id,std::vector<u8>& payload)
{
    luabind::functor<LPCSTR> get;
    if (!ai().script_engine().functor("ui_coop_character_create.killer",get)) return false;
    const char* killer=get(id);
    if (!killer || (*killer && !coop_valid_identity(killer,unsigned(std::strlen(killer))))) return false;
    if (*killer) payload.insert(payload.end(),killer,killer+32);
    return true;
}
static bool read_stalker_vitals(u16 id,u32 life,coop_world::StalkerVitals& event)
{
    if(!journal_registry || !g_pGameLevel || !Level().Server || !life || coop_world_object_life(id)!=life)return false;
    auto* npc=smart_cast<CAI_Stalker*>(Level().Objects.net_Find(id));
    auto* se=journal_registry->object(id,true);
    if(!npc || npc->getDestroy() || !se || !se->m_bOnline || se->ID_Parent!=65535 ||
        Level().Server->ID_to_entity(id)!=se || npc->cNameSect()!=se->s_name)return false;
    event={};event.life=life;event.health=npc->GetfHealth();
    if(npc->AlreadyDie()) {
        event.level_death=npc->GetLevelDeathTime();event.game_death=npc->GetGameDeathTime();
        const auto& p=npc->Position();event.position={p.x,p.y,p.z};
        std::vector<u8> killer;if(!coop_append_killer(id,killer))return false;
        event.killer.assign(killer.begin(),killer.end());
        if(!coop_stalker_view::read_bones(*npc,event))return false;
    }
    return event.valid();
}
static bool coop_publish_stalker(u16 id,u32 life,bool allow_death)
{
    if(coop_stalker_view::watched(id)!=life)return false;
    coop_world::StalkerVitals event;
    if(!read_stalker_vitals(id,life,event))return false;
    if(event.dead() && !allow_death)return true;
    std::vector<u8> payload;
    if(!coop_world::encode_stalker_vitals(event,payload) ||
        authority_journal.append(authority_journal.scope(),coop_world::JournalKind::StalkerVitals,life,0,payload)!=coop_world::JournalResult::Ok)return false;
    if(event.dead())stalker_corpses[id]=std::move(event);
    return true;
}
static bool sample_stalker_corpses()
{
    const u32 now=GetTickCount();
    if(now-corpse_sample_time<100)return true;
    corpse_sample_time=now;
    for(auto it=stalker_corpses.begin();it!=stalker_corpses.end();) {
        const auto id=it->first;const auto& before=it->second;
        if(coop_stalker_view::watched(id)!=before.life || coop_world_object_life(id)!=before.life) {
            stalker_corpse_seen.erase(id);stalker_corpse_settled.erase(id);
            it=stalker_corpses.erase(it);continue;
        }
        if(stalker_corpse_settled.count(id)){++it;continue;}
        coop_world::StalkerVitals after;
        if(!read_stalker_vitals(id,before.life,after) || after.skeleton!=before.skeleton || after.bones.size()!=before.bones.size())return false;
        const auto seen=stalker_corpse_seen.emplace(id,now).first;
        auto* npc=smart_cast<CAI_Stalker*>(Level().Objects.net_Find(id));
        auto* shell=npc?npc->PPhysicsShell():nullptr;
        const u32 age=now-seen->second;
        const bool asleep=age>=300 && shell && shell->isActive() && !shell->isEnabled();
        if(!asleep && age<2000){++it;continue;}
        if(!coop_world::same_corpse_pose(before,after)) {
            std::vector<u8> bytes;
            if(!coop_world::encode_stalker_vitals(after,bytes) || authority_journal.append(authority_journal.scope(),
                coop_world::JournalKind::StalkerVitals,after.life,0,bytes)!=coop_world::JournalResult::Ok)return false;
            it->second=std::move(after);
        }
        stalker_corpse_settled.insert(id);
        Msg("* coop stalker corpse settled life=%u asleep=%u",before.life,unsigned(asleep));
        ++it;
    }
    return true;
}
static void coop_world_stalker_health(u16 id,u32 life,float health)
{
    if(health>0 && coop_world_object_life(id)==life && !coop_publish_stalker(id,life,false))mark_journal_failure(__FUNCTION__,__LINE__);
}
void coop_world_stalker_died(u16 id,u32 life)
{
    // The death callback may release its NPC. Never inspect the old pointer.
    if(journal_registry && !journal_failed && coop_world_object_life(id)==life && !coop_publish_stalker(id,life,true))
        mark_journal_failure(__FUNCTION__,__LINE__);
}
void coop_world_committed_dog_death(CoopRuntimeReady before)
{
    if (!journal_registry || journal_failed || !g_pGameLevel || !before.life) return;
    const auto scope=authority_journal.scope();
    if (before.session!=scope.session || before.map!=scope.map || before.epoch!=scope.authority_epoch) return;
    auto* object=smart_cast<CGameObject*>(Level().Objects.net_Find(before.local));
    const auto* server=journal_registry->object(before.local,true);uint32_t life=0;
    // A callback may remove the object or retire/reuse its local id. Never
    // dereference the saved pointer, nor publish the replacement's death.
    if (!object || object!=before.body || object->getDestroy() || !server || !server->m_bOnline ||
        !journal_registry->coop_life_id(before.local,life) || life!=before.life) return;
    if (coop_world::selected_kind(*object->cNameSect())!=1 || xr_strcmp(*server->s_name,*object->cNameSect())) return;
    auto* creature=object->cast_entity_alive();
    if (!creature) { mark_journal_failure(__FUNCTION__,__LINE__);return; }
    const float health=creature->GetfHealth();
    if (!std::isfinite(health)) { mark_journal_failure(__FUNCTION__,__LINE__);return; }
    // Negative health alone is not a completed Die. Callbacks may also have
    // restored health: that outcome must not be advertised as a dead creature.
    if (!creature->AlreadyDie() || health>0 || journal_dead_lives.count(life) || journal_birth_pending.count(life)) return;
    std::vector<uint8_t> payload(18);payload[0]=1;payload[1]=5;
    coop_world::selected_put_float(payload.data()+2,health);
    coop_world_wire::write32(payload.data()+6,creature->GetLevelDeathTime());
    coop_world_wire::put(payload.data()+10,creature->GetGameDeathTime(),8);
    if (!coop_append_killer(object->ID(),payload)) {mark_journal_failure(__FUNCTION__,__LINE__);return;}
    if (authority_journal.append(scope,coop_world::JournalKind::State,life,0,payload)!=coop_world::JournalResult::Ok) {
        mark_journal_failure(__FUNCTION__,__LINE__);return;
    }
    journal_dead_lives.insert(life);++journal_death_emitted;
}
void coop_world_creature_offline(const CALifeObjectRegistry& registry,u16 id,CoopLifeRemoval before)
{
    if (&registry!=journal_registry || !before.life || journal_failed) return;
    const auto row=std::find_if(parent_catalog.begin(),parent_catalog.end(),
        [&](const coop_world::SnapshotID& r){return r.local==id && r.life==before.life;});
    if(row==parent_catalog.end() || !row->online || !coop_world::selected_common(row->domain,before.section) || row->parent!=65535) return;
    const auto* current=registry.object(id,true);
    u32 life=0;
    if(!current || current->m_bOnline || !registry.coop_life_id(id,life) || life!=before.life)return;
    if(authority_journal.append(authority_journal.scope(),coop_world::JournalKind::CreatureOffline,life,0,{1,before.section})!=coop_world::JournalResult::Ok ||
        (before.section==2 && !parent_queue.remove(authority_journal.scope(),life))){
        mark_journal_failure(__FUNCTION__,__LINE__);return;
    }
    row->online=false;
    // The departing physics object may survive the switch by several frames.
    // Its next publishable runtime state is the completed online spawn.
    journal_birth_pending.insert(life);
    journal_poses.erase(life);mutant_corpse_watch.erase(life);
}
void coop_world_queue_runtime_ready(CoopRuntimeReady ready)
{
    if (!journal_registry || journal_failed || !ready.life || !g_pGameLevel) return;
    const auto scope=authority_journal.scope();
    if (ready.session!=scope.session || ready.map!=scope.map || ready.epoch!=scope.authority_epoch) return;
    uint32_t life=0;
    if (!journal_registry->coop_life_id(ready.local,life) || life!=ready.life ||
        Level().Objects.net_Find(ready.local)!=ready.body) { ++selected_ready_cancelled;return; }
    if (selected_ready_pending.size()>=65535 && !selected_ready_pending.count(life)) { mark_journal_failure(__FUNCTION__,__LINE__);return; }
    selected_ready_pending[life]=ready;
}
CoopParentRuntime coop_world_begin_parent_runtime(uint16_t id,uint16_t parent)
{
    CoopParentRuntime result;
    if(!journal_registry || journal_failed || !g_pGameLevel || !parent_queue.active())return result;
    uint32_t life=0;
    if(!journal_registry->coop_life_id(id,life) || !parent_queue.pending_life(life))return result;
    auto* object=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
    uint32_t previous=0,next=0;uint64_t ticket=0;
    if(!object || object->getDestroy() ||
        (object->H_Parent() && !journal_registry->coop_life_id(object->H_Parent()->ID(),previous)) ||
        (parent!=65535 && !journal_registry->coop_life_id(parent,next)) ||
        !parent_queue.receipt(authority_journal.scope(),life,previous,next,ticket)) {
        mark_journal_failure(__FUNCTION__,__LINE__);return result;
    }
    const auto scope=authority_journal.scope();
    result.ticket=ticket;result.session=scope.session;result.map=scope.map;result.epoch=scope.authority_epoch;
    result.life=life;result.parent_life=next;result.id=id;result.parent=parent;
    return result;
}
void coop_world_capture_parents()
{
    if(!journal_registry || journal_failed || !parent_queue.active())return;
    if(!parent_queue.poll(GetTickCount()) || !parent_queue.drain(authority_journal.scope(),[](uint64_t ticket,const coop_world::ParentEvent& event) {
        u16 parent=65535;
        if(event.state.parent_life) {
            const auto owner=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& r){return r.life==event.state.parent_life;});
            if(owner==parent_catalog.end())return false;
            parent=owner->local;
        }
        auto item=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& r){return r.life==event.state.life;});
        if(item==parent_catalog.end())return false;
        const auto actor=std::find_if(parent_catalog.begin(),parent_catalog.end(),[](const coop_world::SnapshotID& r){return r.domain==coop_world::ObjectDomain::Actor;});
        using coop_world::JournalKind;
        auto kind=JournalKind::Parent;auto owner_life=event.state.parent_life;
        std::vector<uint8_t> bytes;
        if(actor!=parent_catalog.end() && !event.previous && owner_life==actor->life) {
            kind=JournalKind::ActorPickup;
            bytes.resize(2);coop_world_wire::put(bytes.data(),item->local,2);
        } else if(actor!=parent_catalog.end() && !owner_life && event.previous==actor->life) {
            kind=JournalKind::ActorDrop;owner_life=actor->life;
            const auto* native=parent_queue.root_bundle(ticket);
            coop_world::SelectedSpawnBundle bundle;
            if(!native || !coop_world::decode_spawn_bundle(native->data(),native->size(),bundle) ||
                bundle.descriptor.host_id!=item->local || bundle.descriptor.state.life!=item->life)return false;
            auto& state=bundle.descriptor.state;
            state.uses=event.state.uses;state.max_uses=event.state.max_uses;
            state.condition=event.state.condition;state.pose=event.state.pose;
            if(!coop_world::encode_spawn_bundle(bundle,bytes))return false;
        } else if(!coop_world::encode_parent_event(event,bytes))return false;
        if(authority_journal.append(authority_journal.scope(),kind,event.state.life,owner_life,bytes)!=coop_world::JournalResult::Ok)return false;
        item->parent=parent;
        item->domain=kind==JournalKind::ActorPickup?coop_world::ObjectDomain::Personal:coop_world::ObjectDomain::CommonItem;
        journal_poses.erase(event.state.life);mutant_corpse_watch.erase(event.state.life);
        Msg("* coop parent captured life=%u previous=%u parent=%u bytes=%u",event.state.life,event.previous,event.state.parent_life,unsigned(bytes.size()));
        Msg("* coop parent receipt ticket=%llu completed=1",(unsigned long long)ticket);
        return true;
    }))mark_journal_failure(__FUNCTION__,__LINE__);
}
void coop_world_finish_parent_runtime(CoopParentRuntime receipt)
{
    if(!receipt.ticket || !journal_registry || journal_failed || !g_pGameLevel)return;
    const auto scope=authority_journal.scope();
    if(scope.session!=receipt.session || scope.map!=receipt.map || scope.authority_epoch!=receipt.epoch)return;
    uint32_t life=0,server_parent=0,committed=0;
    auto* server=journal_registry->object(receipt.id,true);
    auto* object=smart_cast<CGameObject*>(Level().Objects.net_Find(receipt.id));
    if(!server || !object || object->getDestroy() || !server->m_bOnline ||
        !journal_registry->coop_life_id(receipt.id,life) || life!=receipt.life ||
        xr_strcmp(*server->s_name,*object->cNameSect()) || !coop_world::shared_consumable(*object->cNameSect()) ||
        (object->H_Parent()?object->H_Parent()->ID():65535)!=receipt.parent ||
        (server->ID_Parent!=65535 && !journal_registry->coop_life_id(server->ID_Parent,server_parent)) ||
        !parent_queue.committed_parent(life,committed) || server_parent!=committed) {
        mark_journal_failure(__FUNCTION__,__LINE__);return;
    }
    uint32_t runtime_parent=0;
    if(receipt.parent!=65535 && (!journal_registry->coop_life_id(receipt.parent,runtime_parent) || runtime_parent!=receipt.parent_life)) { mark_journal_failure(__FUNCTION__,__LINE__);return; }
    auto* item=object->cast_inventory_item();auto* edible=item?item->cast_eatable_item():nullptr;
    if(!edible) { mark_journal_failure(__FUNCTION__,__LINE__);return; }
    coop_world::SelectedState state;state.life=life;state.section=2;state.parent_life=receipt.parent_life;
    // The server may already contain the NEXT owner. Read this completed runtime
    // event, including intermediate trade-sell poses without a physical shell.
    state.graph=object->ai_location().game_vertex_id();state.node=object->ai_location().level_vertex_id();
    state.uses=edible->GetRemainingUses();state.max_uses=edible->GetMaxUses();state.condition=item->GetCondition();
    if(!state.parent_life) {
        const auto& m=object->XFORM();state.pose={{m.i.x,m.i.y,m.i.z,m.j.x,m.j.y,m.j.z,m.k.x,m.k.y,m.k.z,m.c.x,m.c.y,m.c.z}};
    }
    if(!parent_queue.complete(scope,receipt.ticket,state)) { mark_journal_failure(__FUNCTION__,__LINE__);return; }
    coop_world_capture_parents();
}
// The serializer indexes physics elements, not all visual bones. Include that
// permutation as well as the names and hierarchy in the layout fingerprint.
bool coop_world_corpse_layout(CPhysicsShellHolder& body,u16 bone_limit,uint32_t& signature)
{
    auto* model=body.Visual()?body.Visual()->dcast_PKinematics():nullptr;
    auto* shell=body.PPhysicsShell();
    const auto count=body.PHGetSyncItemsNumber();
    if(!shell || !shell->isActive() || !model || !model->LL_BoneCount() || model->LL_BoneCount()>bone_limit || bone_limit>256 ||
        !count || count>64 || count>model->LL_BoneCount() || count!=shell->get_ElementsNumber())return false;
    const char* asset=body.cNameVisual().c_str();
    if(!asset || !*asset)return false;
    std::vector<uint8_t> layout(asset,asset+strlen(asset)+1);
    for(u16 i=0;i<model->LL_BoneCount();++i) {
        const char* name=model->LL_BoneName_dbg(i);
        if(!name || !*name)return false;
        layout.insert(layout.end(),name,name+strlen(name)+1);
        const u16 parent=model->LL_GetData(i).GetParentID();
        layout.push_back(u8(parent));layout.push_back(u8(parent>>8));
    }
    for(u16 i=0;i<count;++i) {
        auto* element=shell->get_ElementByStoreOrder(i);
        if(!element || !element->isActive() || !body.PHGetSyncItem(i) || element->m_SelfID>=model->LL_BoneCount())return false;
        layout.push_back(u8(element->m_SelfID));
    }
    signature=coop_world_wire::checksum(layout.data(),layout.size());
    return true;
}
namespace {
bool capture_corpse_bones(CPhysicsShellHolder& body,coop_world::SelectedSpawnBundle& bundle)
{
    if(!coop_world_corpse_layout(body,64,bundle.skeleton_layout))return false;
    for(u16 i=0;i<body.PHGetSyncItemsNumber();++i) {
        SPHNetState element={};body.PHGetSyncItem(i)->get_State(element);
        const float length=element.quaternion.magnitude();
        if(!ph_boundaries().contains(element.position) || !std::isfinite(length) || std::fabs(length-1.f)>.001f)return false;
    }
    NET_Packet packet;packet.B.count=0;body.PHSaveState(packet);
    bundle.corpse_bones.assign(packet.B.data,packet.B.data+packet.B.count);
    return coop_world::validate_native_bone_model(bundle.corpse_bones,0,bundle.corpse_bones.size(),
        body.Visual()->dcast_PKinematics()->LL_BoneCount(),body.PHGetSyncItemsNumber());
}
bool restore_corpse_bones(CPhysicsShellHolder& body,const coop_world::SelectedSpawnBundle& bundle)
{
    uint32_t signature=0;
    if(!coop_world_corpse_layout(body,64,signature) || signature!=bundle.skeleton_layout)return false;
    auto* model=body.Visual()->dcast_PKinematics();
    const auto count=body.PHGetSyncItemsNumber();
    const auto& bytes=bundle.corpse_bones;
    if(bytes.size()!=36+8*size_t(count) || !coop_world::validate_native_bone_model(bytes,0,bytes.size(),model->LL_BoneCount(),count))return false;
    NET_Packet packet;packet.construct(bytes.data(),u32(bytes.size()));packet.r_pos=0;
    SPHBonesData saved;saved.net_Load(packet);
    const u64 used=u64(-1)>>(64-model->LL_BoneCount());
    if(packet.r_pos!=packet.B.count || saved.root_bone!=model->LL_GetBoneRoot() ||
        ((saved.bones_mask^model->LL_GetBonesVisible())&used) || !ph_boundaries().contains(saved.m_min) ||
        !ph_boundaries().contains(saved.m_max))return false;
    for(auto& bone:saved.bones) {
        bone.quaternion.normalize();
        bone.previous_quaternion=bone.quaternion;
    }
    for(u16 i=0;i<count;++i)body.PHGetSyncItem(i)->set_State(saved.bones[i]);
    for(u16 i=0;i<count;++i) {
        SPHNetState actual={};body.PHGetSyncItem(i)->get_State(actual);
        const auto& expected=saved.bones[i];const auto& a=actual.quaternion;const auto& b=expected.quaternion;
        const float dot=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;
        if(!actual.position.similar(expected.position,.002f) || !std::isfinite(dot) ||
            std::fabs(std::fabs(dot)-1.f)>.001f || actual.enabled!=expected.enabled)return false;
    }
    Msg("* coop corpse bones restored life=%u elements=%u verified=1",bundle.descriptor.state.life,unsigned(count));
    return true;
}
}
static bool repair_spawn_node(CSE_ALifeDynamicObject* object)
{
    if (!object || !g_pGameLevel || !ai().get_game_graph() || ai().level_graph().valid_vertex_id(object->m_tNodeID)) return false;
    if (!ai().game_graph().valid_vertex_id(object->m_tGraphID)) return false;
    if (ai().game_graph().vertex(object->m_tGraphID)->level_id() != ai().level_graph().level_id()) return false;
    if (!ai().level_graph().valid_vertex_position(object->o_Position)) return false;
    const u32 node = ai().level_graph().vertex(u32(-1), object->o_Position);
    if (!ai().level_graph().valid_vertex_id(node)) return false;
    object->m_tNodeID = node;
    Msg("* coop spawn node repaired section=%s id=%u node=%u", *object->s_name, unsigned(object->ID), node);
    return true;
}
bool coop_world_capture_native_ready(CSE_ALifeDynamicObject* server,const coop_world::SelectedState& state,
    std::vector<uint8_t>& classified_payload)
{
    if(!server || !state.valid() || !journal_registry)return false;
    const auto* actor=ai().alife().graph().actor();
    if(!actor || !ai().game_graph().valid_vertex_id(actor->m_tGraphID))return false;
    const auto map=ai().game_graph().vertex(actor->m_tGraphID)->level_id();
    coop_world::ObjectDomain domain=coop_world::ObjectDomain::Invalid;
    const bool classified=coop_world::classify_current_domain(server->ID,[&](uint16_t id,coop_world::DomainNode& node) {
        const auto* object=journal_registry->object(id,true);uint32_t life=0;
        if(!object || object->ID!=id || !journal_registry->coop_life_id(id,life) ||
            (id==server->ID && (object!=server || life!=state.life)))return false;
        using namespace coop_world;
        ObjectKind kind=ObjectKind::Other;
        if(smart_cast<const CSE_ALifeCreatureActor*>(object))kind=ObjectKind::Actor;
        else if(object->s_flags.is(M_SPAWN_OBJECT_ASPLAYER))kind=ObjectKind::Invalid;
        else if(smart_cast<const CSE_ALifeCreatureAbstract*>(object))kind=ObjectKind::Creature;
        else if(smart_cast<const CSE_ALifeInventoryItem*>(object))kind=ObjectKind::Item;
        ObjectLocation location=ObjectLocation::Invalid;
        if(ai().game_graph().valid_vertex_id(object->m_tGraphID))
            location=ai().game_graph().vertex(object->m_tGraphID)->level_id()==map?ObjectLocation::CurrentMap:ObjectLocation::OtherMap;
        node={id,object->ID_Parent,kind,location};return true;
    },domain);
    if(!classified || !coop_world::common_domain(domain)) {
        Msg("* coop native_ready life=%u domain=%u classified=%u captured=0 imported=0",state.life,unsigned(domain),classified?1u:0u);
        FlushLog();
        coop_world::ClassifiedReady ready;ready.domain=domain;ready.state=state;
        return classified && coop_world::encode_classified_ready(ready,classified_payload);
    }
    coop_world::SelectedSpawnBundle bundle;
    bundle.descriptor.host_id=server->ID;
    bundle.descriptor.domain=domain;
    bundle.descriptor.state=state;
    bundle.descriptor.concrete_section=*server->s_name;
    if(!coop_world::selected_spawn_valid(bundle.descriptor))return false;
    const auto flags=server->s_flags;
    repair_spawn_node(server);
    NET_Packet packet;server->Spawn_Write(packet,FALSE);
    if(server->s_flags.is(M_SPAWN_UPDATE))server->UPDATE_Write(packet);
    server->s_flags=flags;
    bundle.native.assign(packet.B.data,packet.B.data+packet.B.count);
    coop_world::NativeSpawnIdentity identity;
    const bool valid=coop_world::inspect_native_spawn(bundle,M_SPAWN,SPAWN_VERSION,server->ID_Parent,identity);
    bool class_valid=false;
    if(valid && state.section==2) {
        static_assert(SPAWN_VERSION==128,"Re-audit native item layout for new spawn version");
        const bool state_valid=coop_world::validate_native_item_state(bundle.native,identity.state_offset+2,identity.state_end);
        const bool update_present=(identity.flags&M_SPAWN_UPDATE)!=0;
        const bool update_valid=update_present?coop_world::validate_native_item_update(bundle.native,identity.state_end):identity.state_end==bundle.native.size();
        Msg("* coop native_item life=%u state_bytes=%u state_valid=%u update_bytes=%u update_valid=%u imported=0",
            state.life,unsigned(identity.state_end-identity.state_offset-2),state_valid?1u:0u,
            unsigned(bundle.native.size()-identity.state_end),update_valid?1u:0u);
        class_valid=state_valid&&update_valid;
    }
    if(valid && state.section==1) {
        size_t bones_offset=0;
        coop_world::NativeDogLayout layout;
        const bool state_valid=coop_world::validate_native_dog_state(bundle.native,identity.state_offset+2,identity.state_end,identity.script_version,&bones_offset,&layout);
        if(state_valid)for(const auto& ref:layout.references) {
            if(!coop_world::dog_navigation_reference(ref.kind))continue;
            const auto id=u16(coop_world_wire::get(bundle.native.data()+ref.offset,2));
            if(id==65535)continue;
            uint32_t life=0;
            if(!journal_registry->coop_life_id(id,life))return false;
            bundle.navigation_lives.emplace(id,life);
        }
        bool bones_valid=true;
        if(state_valid && bones_offset && !state.dead) {
            auto* body=smart_cast<CPhysicsShellHolder*>(Level().Objects.net_Find(server->ID));
            auto* model=body && body->Visual()?body->Visual()->dcast_PKinematics():nullptr;
            const bool model_valid=model && coop_world::validate_native_bone_model(bundle.native,bones_offset,identity.state_end,
                model->LL_BoneCount(),body->PHGetSyncItemsNumber());
            bones_valid=model_valid;
            Msg("* coop native_bones life=%u model_valid=%u scope=host_only imported=0",state.life,model_valid?1u:0u);
        }
        const bool update_valid=(identity.flags&M_SPAWN_UPDATE)?coop_world::validate_native_dog_update(bundle.native,identity.state_end):identity.state_end==bundle.native.size();
        Msg("* coop native_dog life=%u script_version=%u state_valid=%u update_valid=%u saved_bones=structural_only imported=0",
            state.life,unsigned(identity.script_version),state_valid?1u:0u,update_valid?1u:0u);
        class_valid=state_valid&&update_valid&&bones_valid;
        if(class_valid && state.dead) {
            auto* body=smart_cast<CPhysicsShellHolder*>(Level().Objects.net_Find(server->ID));
            class_valid=body && capture_corpse_bones(*body,bundle);
            Msg("* coop corpse bones captured life=%u bytes=%u valid=%u",state.life,unsigned(bundle.corpse_bones.size()),unsigned(class_valid));
        }
    }
    Msg("* coop native_ready life=%u id=%u parent=%u bytes=%u identity_valid=%u mode=observe classified=1 imported=0",
        state.life,unsigned(server->ID),unsigned(server->ID_Parent),unsigned(bundle.native.size()),valid?1u:0u);
    FlushLog();
    if(!valid||!class_valid)return false;
    coop_world::ClassifiedReady ready;ready.domain=domain;ready.state=state;
    return coop_world::encode_spawn_bundle(bundle,ready.spawn_bundle)&&
        coop_world::encode_classified_ready(ready,classified_payload);
}
void coop_world_stalker_switched(u16 id)
{
    if(!journal_registry || journal_failed || !parent_queue.active())return;
    auto* se=journal_registry->object(id,true);
    // Publish a returning group's location before any child's online image in this tick.
    auto* member=smart_cast<CSE_ALifeMonsterAbstract*>(se);
    if(watched_squads.count(id) || (member && watched_squads.count(member->m_group_id)))squads_dirty=true;
    if(se && (se->m_bOnline || se->ID_Parent==65535))queue_inventory_birth(se);
    if(se && se->m_bOnline) {
        if(se->ID_Parent==65535 && smart_cast<CSE_ALifeInventoryBox*>(se)) {
            const auto key=coop_world_object_life(id);
            if(key){watched_boxes[id]=key;box_sample_time=GetTickCount()-125;}
        }
    }
    u32 life=0;
    if(se && (smart_cast<const CSE_ALifeHumanStalker*>(se) || smart_cast<const CSE_ALifeInventoryBox*>(se)) && se->ID_Parent==65535 &&
        journal_registry->coop_life_id(id,life))switched_stalkers[id]=life;
}
static bool capture_inventory_seed(CSE_ALifeDynamicObject& server,CGameObject& runtime,u16 owner_id,u32 owner_life,
    coop_world::InventorySeed& seed)
{
    auto* item=smart_cast<CSE_ALifeInventoryItem*>(&server);
    if(!item || !server.children.empty() || !*server.s_name || !*runtime.cNameVisual())return false;
    seed.host_id=server.ID;seed.life=coop_world_object_life(server.ID);
    seed.section=*server.s_name;seed.visual=*runtime.cNameVisual();
    for(const auto& upgrade:item->m_upgrades)seed.upgrades.emplace_back(*upgrade);
    if(auto* pda=smart_cast<CSE_ALifeItemPDA*>(&server)) {
        if(pda->m_original_owner!=65535) {
            if(pda->m_original_owner==owner_id)seed.original_owner=owner_life;
            else {
                seed.original_owner=coop_world_object_life(pda->m_original_owner);
                if(!seed.original_owner || !std::any_of(parent_catalog.begin(),parent_catalog.end(),
                    [&](const coop_world::SnapshotID& row){return row.life==seed.original_owner && row.local==pda->m_original_owner;}))return false;
            }
        }
        if(*pda->m_specific_character)seed.pda_character=*pda->m_specific_character;
        if(*pda->m_info_portion)seed.pda_info=*pda->m_info_portion;
    }
    return coop_world::valid_inventory_seed(seed);
}

static bool waiting_for_squad_location(const CSE_ALifeMonsterAbstract* member)
{
    if(!member || !member->m_bOnline || member->m_group_id==65535)return false;
    const auto group=watched_squads.find(member->m_group_id);
    if(group==watched_squads.end())return false;
    const bool ready=!departed_squads.count(group->second) && std::any_of(parent_catalog.begin(),parent_catalog.end(),
        [&](const coop_world::SnapshotID& row){return row.life==group->second && row.local==group->first &&
            row.domain==coop_world::ObjectDomain::CommonOther;});
    if(!ready)squads_dirty=true;
    return !ready;
}
static bool capture_stalker_birth(CSE_ALifeHumanStalker& human,u32 life,bool& later)
{
    using namespace coop_world;
    const auto reject=[&](const char* field){Msg("! coop stalker birth capture rejected id=%u life=%u field=%s",human.ID,life,field);return false;};
    if(!human.m_bOnline || human.ID_Parent!=65535)return true;
    auto* npc=smart_cast<CAI_Stalker*>(Level().Objects.net_Find(human.ID));
    if(!npc || npc->getDestroy()){later=true;return true;}
    const auto* actor=ai().alife().graph().actor();
    if(!actor || !ai().game_graph().valid_vertex_id(human.m_tGraphID))return reject("graph");
    if(ai().game_graph().vertex(human.m_tGraphID)->level_id()!=ai().game_graph().vertex(actor->m_tGraphID)->level_id())return true;
    const auto string=[](const shared_str& s){return std::string(s.c_str()?s.c_str():"");};
    StalkerBirth birth;birth.life=life;birth.host_id=human.ID;birth.graph=human.m_tGraphID;birth.node=human.m_tNodeID;
    birth.position={human.o_Position.x,human.o_Position.y,human.o_Position.z};
    birth.angles={human.o_Angle.x,human.o_Angle.y,human.o_Angle.z};
    birth.section=string(human.s_name);birth.visual=string(npc->cNameVisual());
    birth.profile=string(human.m_sCharacterProfile);birth.character=string(human.m_SpecificCharacter);
    birth.name=human.m_character_name_str.c_str();birth.translated=human.m_character_name.c_str();
    birth.money=human.m_dwMoney;birth.community=human.m_community_index;
    birth.static_out=string(human.m_out_space_restrictors);birth.static_in=string(human.m_in_space_restrictors);
    birth.rank=human.CSE_ALifeTraderAbstract::m_rank;birth.reputation=human.m_reputation;
    birth.team=human.s_team;birth.squad=human.s_squad;birth.group=human.s_group;
    birth.closed=human.m_deadbody_closed;birth.can_take=human.m_deadbody_can_take;
    const auto reference=[&](u16 id,u32& key) {
        if(id==65535){key=0;return true;}
        if(!journal_registry->coop_life_id(id,key))return false;
        return id==human.ID || std::any_of(parent_catalog.begin(),parent_catalog.end(),
            [&](const SnapshotID& row){return row.local==id && row.life==key;});
    };
    if(!reference(human.m_group_id,birth.squad_life)) {
        if(watched_squads.count(human.m_group_id)){squads_dirty=true;later=true;return true;}
        return reject("squad");
    }
    if(!reference(human.m_smart_terrain_id,birth.terrain_life))return reject("terrain");
    const auto refs=[&](const xr_vector<u16>& ids,std::vector<u32>& target) {
        for(auto id:ids){u32 key=0;if(!reference(id,key) || !key)return false;target.push_back(key);}return true;
    };
    if(!refs(human.m_dynamic_out_restrictions,birth.out_restrictors) ||
        !refs(human.m_dynamic_in_restrictions,birth.in_restrictors))return reject("restrictors");
    for(auto id:human.children) {
        auto* server=journal_registry->object(id,true);
        if(!server) {
            auto* extra=Level().Server->ID_to_entity(id);
            if(extra && !extra->m_bALifeControl && extra->ID_Parent==human.ID && smart_cast<CSE_ALifeItemBolt*>(extra))continue;
            return reject("child_registry");
        }
        auto* item=smart_cast<CSE_ALifeInventoryItem*>(server);
        auto* runtime=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
        if(!item || server->ID_Parent!=human.ID || !server->children.empty())return reject("child_type");
        if(!runtime || runtime->getDestroy() || runtime->H_Parent()!=npc){later=true;return true;}
        InventorySeed seed;
        if(!capture_inventory_seed(*server,*runtime,human.ID,life,seed))return reject("child_seed");
        birth.items.push_back(std::move(seed));
    }
    std::sort(birth.items.begin(),birth.items.end(),[](const InventorySeed& a,const InventorySeed& b){return a.life<b.life;});
    std::vector<u8> bytes;
    if(!encode_stalker_birth(birth,bytes)) {
        Msg("! coop stalker identity section=%s visual=%s profile=%s character=%s name_length=%u community=%d items=%u",
            birth.section.c_str(),birth.visual.c_str(),birth.profile.c_str(),birth.character.c_str(),
            unsigned(birth.name.size()),birth.community,unsigned(birth.items.size()));
        return reject("encoding");
    }
    std::vector<SnapshotID> catalog=parent_catalog;
    const auto tree=stalker_catalog_tree(birth);
    if(!admit_map_stalker(catalog,tree)) {
        for(const auto& incoming:tree)for(const auto& previous:parent_catalog)
            if(previous.life==incoming.life || previous.local==incoming.local)
                Msg("! coop stalker identity collision new=%u/%u/%s existing=%u/%u/%s domain=%u parent=%u",
                    incoming.local,incoming.life,incoming.section.c_str(),previous.local,previous.life,previous.section.c_str(),
                    unsigned(previous.domain),previous.parent);
        return reject("catalog");
    }
    if(authority_journal.append(authority_journal.scope(),JournalKind::StalkerBirth,life,0,bytes)!=JournalResult::Ok)
        return reject("journal");
    parent_catalog=std::move(catalog);
    Msg("* coop stalker birth published life=%u children=%u",life,unsigned(birth.items.size()));return true;
}
static bool publish_stalker_presence(u16 id,u32 life,bool& later)
{
    using namespace coop_world;
    const auto reject=[&](const char* reason){Msg("! coop stalker authority rejected stage=%s id=%u life=%u",reason,id,life);return false;};
    auto* se=journal_registry->object(id,true);
    if(!se || coop_world_object_life(id)!=life)return true;
    auto* human=smart_cast<CSE_ALifeHumanStalker*>(se);
    const bool box=smart_cast<CSE_ALifeInventoryBox*>(se)!=nullptr;
    if(!human && !box)return false;
    if(waiting_for_squad_location(human)){later=true;return true;}
    const auto find_root=[&] {return std::find_if(parent_catalog.begin(),parent_catalog.end(),
        [&](const SnapshotID& r){return r.life==life && r.local==id && r.domain==(box?ObjectDomain::CommonOther:ObjectDomain::CommonCreature);});};
    auto root=find_root();
    if(root==parent_catalog.end()) {
        if(box)return true; // publish_box_access admits a new box before its contents.
        if(!capture_stalker_birth(*human,life,later))return false;
        root=find_root();
        if(root==parent_catalog.end())return true;
    }
    if(root->online==se->m_bOnline)return true;
    StalkerPresence event;event.life=life;event.online=se->m_bOnline;event.storage_box=box;
    event.graph=se->m_tGraphID;event.node=se->m_tNodeID;
    event.position={se->o_Position.x,se->o_Position.y,se->o_Position.z};
    event.angles={se->o_Angle.x,se->o_Angle.y,se->o_Angle.z};
    if(event.online) {
        auto* npc=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
        if(!npc || npc->getDestroy()){later=true;return true;}
        if(!box && !read_stalker_vitals(id,life,event.vitals))return reject("vitals");
        const auto& p=npc->Position();event.position={p.x,p.y,p.z};
    }
    if(!event.online && !box && ai().game_graph().valid_vertex_id(se->m_tGraphID)) {
        const auto* point=ai().game_graph().vertex(se->m_tGraphID);
        if(point->level_id()!=ai().alife().graph().level().level_id()) {
            const auto& p=point->level_point();event.node=point->level_vertex_id();event.position={p.x,p.y,p.z};
        }
    }
    std::map<u16,SnapshotID*> children;
    for(auto& row:parent_catalog)if(row.parent==id)children.emplace(row.local,&row);
    std::set<u16> seen;
    for(const auto child:se->children) {
        auto* item=journal_registry->object(child,true);
        if(!item) {
            if(event.online && smart_cast<CSE_ALifeItemBolt*>(Level().Server->ID_to_entity(child)))continue;
            return reject("unregistered_child");
        }
        const auto found=children.find(child);
        const auto child_life=coop_world_object_life(child);
        if(found==children.end()) {
            // Created by authority while its owner was dormant. Publish the
            // ordinary item birth or classified ready after the owner wakes.
            if(!child_life || item->ID_Parent!=id || !smart_cast<CSE_ALifeInventoryItem*>(item) || !item->children.empty() ||
                std::any_of(parent_catalog.begin(),parent_catalog.end(),
                    [&](const SnapshotID& r){return r.local==child || r.life==child_life;}))return reject("unbound_child");
            if(event.online)queue_inventory_birth(item);
            continue;
        }
        if(found->second->life!=child_life ||
            found->second->domain!=ObjectDomain::CommonItem || item->ID_Parent!=id ||
            found->second->section!=*item->s_name || !seen.insert(child).second) {
            Msg("! coop stalker presence inventory changed owner=%u child=%u",id,child);return false;
        }
        const auto& row=*found->second;
        event.children.push_back(row.life);
        if(event.online) {
            auto* runtime=smart_cast<CGameObject*>(Level().Objects.net_Find(child));
            if(!runtime || runtime->getDestroy()){later=true;return true;}
            InventoryState gear;
            if(!coop_read_inventory(*runtime,row.life,gear))return reject("gear");
            event.gear.push_back(std::move(gear));
        }
        if(event.online && shared_consumable(*item->s_name)) {
            SelectedState state;state.section=2;state.life=row.life;state.parent_life=life;
            if(!coop_world_read_selected_state(row,state))return reject("medical_state");
            event.medicine.push_back(state);
        }
    }
    if(seen.size()!=children.size())return reject("child_count");
    std::sort(event.children.begin(),event.children.end());
    std::sort(event.gear.begin(),event.gear.end(),[](const InventoryState& a,const InventoryState& b){return a.life<b.life;});
    std::sort(event.medicine.begin(),event.medicine.end(),[](const SelectedState& a,const SelectedState& b){return a.life<b.life;});
    std::vector<u8> bytes;
    const auto scope=authority_journal.scope();
    if(!encode_presence(event,bytes) ||
        authority_journal.append(scope,JournalKind::StalkerPresence,life,0,bytes)!=JournalResult::Ok)return reject("append");
    if(event.online) {
        if(!box && !coop_stalker_view::bind_host(id,life))return reject("watch");
        if(event.vitals.dead())stalker_corpses[id]=event.vitals;
        for(const auto& m:event.medicine) {
            u32 owner=0;
            if(parent_queue.committed_parent(m.life,owner)) {if(owner!=life)return reject("medical_owner");}
            else if(!parent_queue.add(scope,m))return reject("medical_add");
            // Presence carries the complete selected state of items already in this inventory.
            selected_ready_pending.erase(m.life);journal_birth_pending.erase(m.life);
        }
    } else {
        if(box)published_box_access.erase(life);
        else {coop_stalker_view::unbind_host(id,life);stalker_corpses.erase(id);}
        for(const auto& child:children)if(shared_consumable(child.second->section.c_str()) &&
            !parent_queue.remove(scope,child.second->life))return reject("medical_park");
    }
    root->online=event.online;
    for(const auto& child:children)child.second->online=event.online;
    Msg("* coop stalker presence published life=%u online=%u children=%u",life,unsigned(event.online),unsigned(children.size()));
    return true;
}
namespace {
std::array<float,12> coop_pose_array(const Fmatrix& m)
{
    return {{m.i.x,m.i.y,m.i.z,m.j.x,m.j.y,m.j.z,m.k.x,m.k.y,m.k.z,m.c.x,m.c.y,m.c.z}};
}
}
static bool publish_inventory_moves()
{
    using namespace coop_world;
    for(auto it=moved_inventory.begin();it!=moved_inventory.end();) {
        const auto current=it++;const auto life=current->second;const auto local=current->first;
        auto* se=journal_registry->object(local,true);
        const auto row=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const SnapshotID& r){return r.life==life && r.local==local;});
        if(!se || !se->m_bOnline || coop_world_object_life(local)!=life){moved_inventory.erase(current);continue;}
        if(row==parent_catalog.end() || (row->domain==ObjectDomain::Personal && se->ID_Parent!=row->parent)) {
            spawned_inventory[local]=life;moved_inventory.erase(current);continue;
        }
        if(!row->online || se->ID_Parent==row->parent){moved_inventory.erase(current);continue;}
        auto* native=smart_cast<CGameObject*>(Level().Objects.net_Find(local));
        if(!native || native->getDestroy() || (native->H_Parent()?native->H_Parent()->ID():65535)!=se->ID_Parent)continue;
        InventoryMove event;event.life=life;event.from=coop_world_object_life(row->parent);event.to=coop_world_object_life(se->ID_Parent);
        if((row->parent!=65535 && !event.from) || (se->ID_Parent!=65535 && !event.to))return false;
        bool host_inventory=false;
        if(se->ID_Parent!=65535) {
            const auto owner=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const SnapshotID& r){return r.life==event.to && r.local==se->ID_Parent;});
            if(owner==parent_catalog.end())continue;
            host_inventory=owner->domain==ObjectDomain::Actor && smart_cast<CActor*>(native->H_Parent());
            if(!host_inventory && !common_domain(owner->domain))continue;
        }
        auto* at=event.to?smart_cast<CGameObject*>(native->H_Parent()):native;
        if(!at)return false;
        event.graph=at->ai_location().game_vertex_id();event.node=at->ai_location().level_vertex_id();
        if(!event.to) {
            auto* holder=native->cast_physics_shell_holder();auto* shell=holder?holder->PPhysicsShell():nullptr;
            if(!shell || !shell->isActive() || !shell->get_ElementsNumber())continue;
            Fmatrix pose;shell->GetGlobalTransformDynamic(&pose);event.pose=coop_pose_array(pose);
            if(!canonical_ragdoll_pose(event.pose))return false;
        }
        std::vector<u8> bytes;
        if(!coop_read_inventory(*native,life,event.contents) || !encode_inventory_move(event,bytes) ||
            authority_journal.append(authority_journal.scope(),JournalKind::InventoryMove,life,event.to,bytes)!=JournalResult::Ok)return false;
        row->parent=se->ID_Parent;
        if(host_inventory){row->domain=ObjectDomain::Personal;published_inventory.erase(life);}
        moved_inventory.erase(current);
        Msg("* coop inventory moved section=%s life=%u from=%u to=%u",*se->s_name,life,event.from,event.to);
    }
    return true;
}
static bool publish_box_access()
{
    using namespace coop_world;
    const auto now=GetTickCount();
    if(now-box_sample_time<125 || !parent_queue.active())return true;
    box_sample_time=now;
    for(auto it=watched_boxes.begin();it!=watched_boxes.end();) {
        const auto current=it++;
        const auto id=current->first;const auto life=current->second;
        auto* se=smart_cast<CSE_ALifeInventoryBox*>(journal_registry->object(id,true));
        if(!se || coop_world_object_life(id)!=life){watched_boxes.erase(current);published_box_access.erase(life);continue;}
        if(!se->m_bOnline || se->ID_Parent!=65535)continue;
        auto* native=smart_cast<CInventoryBox*>(Level().Objects.net_Find(id));
        if(!native || native->getDestroy() || native->H_Parent())continue;
        StorageBox box;box.life=life;box.closed=native->closed();box.can_take=native->can_take();
        const char* tip=native->tip_text();box.tip=tip?tip:"";
        std::vector<u8> access;
        if(!encode_box(box,access))return false;
        auto cached=published_box_access.find(life);
        if(cached!=published_box_access.end() && cached->second==access)continue;
        const auto row=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const SnapshotID& r){return r.life==life;});
        box.birth=row==parent_catalog.end();
        if(!box.birth && (row->domain!=ObjectDomain::CommonOther || row->local!=id || !row->online))continue;
        std::vector<u8> payload=access;
        if(box.birth) {
            if(se->m_story_id!=u32(-1) || se->m_spawn_story_id!=u32(-1))return false;
            box.host_id=id;box.section=*se->s_name;box.visual=*native->cNameVisual()?*native->cNameVisual():"";
            box.graph=native->ai_location().game_vertex_id();box.node=native->ai_location().level_vertex_id();
            const auto& p=native->Position();box.position={p.x,p.y,p.z};
            Fvector angle;native->XFORM().getXYZ(angle);box.angles={angle.x,angle.y,angle.z};
            if(!encode_box(box,payload))return false;
            auto rows=parent_catalog;rows.push_back({id,65535,life,ObjectDomain::CommonOther,box.section,true});
            if(!validate_snapshot_ids(rows))return false;
            parent_catalog=std::move(rows);
        }
        if(authority_journal.append(authority_journal.scope(),JournalKind::StorageBox,life,0,payload)!=JournalResult::Ok)return false;
        published_box_access[life]=std::move(access);
        if(box.birth)Msg("* coop box created life=%u section=%s",life,box.section.c_str());
    }
    return true;
}
static bool publish_inventory_births()
{
    using namespace coop_world;
    for(auto it=spawned_inventory.begin();it!=spawned_inventory.end();) {
        const auto current=it++;
        auto* se=journal_registry->object(current->first,true);
        const auto life=current->second;
        const auto known=[&](u16 id,u32 key) {return std::find_if(parent_catalog.begin(),parent_catalog.end(),
            [&](const SnapshotID& r){return r.local==id && r.life==key;});};
        if(!se || coop_world_object_life(se->ID)!=life){spawned_inventory.erase(current);continue;}
        const auto previous=known(se->ID,life);
        const bool switching=previous!=parent_catalog.end() && previous->domain==ObjectDomain::CommonItem &&
            previous->parent==65535 && se->ID_Parent==65535 && previous->online!=bool(se->m_bOnline);
        if(!se->m_bOnline) {
            if(switching) {
                std::vector<u8> payload={0,u8(se->ID),u8(se->ID>>8)};
                if(authority_journal.append(authority_journal.scope(),JournalKind::GroundPresence,life,0,payload)!=JournalResult::Ok)return false;
                previous->online=false;
            }
            spawned_inventory.erase(current);continue;
        }
        const bool arrival=previous!=parent_catalog.end() && previous->domain==ObjectDomain::OtherMap &&
            !previous->online && previous->parent==65535 && se->ID_Parent==65535 && previous->section==*se->s_name;
        if(!switching && !arrival && previous!=parent_catalog.end() && (previous->domain!=ObjectDomain::Personal || previous->parent==se->ID_Parent)) {
            spawned_inventory.erase(current);continue;
        }
        auto* runtime=smart_cast<CGameObject*>(Level().Objects.net_Find(se->ID));
        if(!runtime || runtime->getDestroy())continue;
        InventoryBirth birth;
        if(!switching && !arrival && previous!=parent_catalog.end()) {
            const auto actor=known(previous->parent,coop_world_object_life(previous->parent));
            if(actor==parent_catalog.end() || actor->domain!=ObjectDomain::Actor){spawned_inventory.erase(current);continue;}
            birth.private_actor=actor->life;
        }
        CGameObject* at=runtime;
        if(se->ID_Parent!=65535) {
            const auto parent=known(se->ID_Parent,coop_world_object_life(se->ID_Parent));
            auto* owner=smart_cast<CGameObject*>(Level().Objects.net_Find(se->ID_Parent));
            if(parent==parent_catalog.end() && smart_cast<CInventoryBox*>(owner) && watched_boxes.count(se->ID_Parent))continue;
            if(parent==parent_catalog.end() || !parent->online || parent->parent!=65535 ||
                !((parent->domain==ObjectDomain::CommonCreature && smart_cast<CAI_Stalker*>(owner)) ||
                  (parent->domain==ObjectDomain::CommonOther && smart_cast<CInventoryBox*>(owner)))) {
                spawned_inventory.erase(current);continue;
            }
            if(runtime->H_Parent()!=owner)continue;
            at=owner;birth.owner=parent->life;
        } else if(runtime->H_Parent())continue;
        birth.graph=at->ai_location().game_vertex_id();birth.node=at->ai_location().level_vertex_id();
        Fmatrix transform=at->XFORM();
        if(!birth.owner) {
            auto* holder=runtime->cast_physics_shell_holder();auto* shell=holder?holder->PPhysicsShell():nullptr;
            // Static or sleeping weapons still have a valid world transform.
            if(shell && shell->isActive() && shell->get_ElementsNumber())shell->GetGlobalTransformDynamic(&transform);
        }
        Fvector angles;transform.getXYZ(angles);birth.angles={angles.x,angles.y,angles.z};
        birth.position={transform.c.x,transform.c.y,transform.c.z};
        if(!coop_pickup::finish_return_state(se->ID))return false;
        if(!capture_inventory_seed(*se,*runtime,se->ID_Parent,birth.owner,birth.item) ||
            !coop_read_inventory(*runtime,life,birth.state))return false;
        std::vector<u8> bytes;
        auto rows=parent_catalog;
        if(previous!=parent_catalog.end())rows.erase(rows.begin()+std::distance(parent_catalog.begin(),previous));
        rows.push_back({se->ID,se->ID_Parent,life,ObjectDomain::CommonItem,*se->s_name,true});
        if(!validate_snapshot_ids(rows) || !encode_inventory_birth(birth,bytes) ||
            authority_journal.append(authority_journal.scope(),switching?JournalKind::GroundPresence:JournalKind::InventoryBirth,life,birth.owner,bytes)!=JournalResult::Ok)return false;
        parent_catalog=std::move(rows);spawned_inventory.erase(current);
        Msg("* coop inventory birth published section=%s life=%u owner=%u",*se->s_name,life,birth.owner);
    }
    return true;
}
// Stock saves encode wear with eight bits. Reconcile from the live inventory at
// every snapshot and whenever its contents change during the session.
static bool publish_ground_poses(bool snapshot)
{
    using namespace coop_world;
    if(!journal_registry || !parent_queue.active())return true;
    const u32 now=GetTickCount();
    if(!snapshot && now-ground_pose_time<70)return true;
    ground_pose_time=now;
    // Only live root shells are cached. Reattachment discards the previous pose
    // so the next drop always publishes, even at the same coordinates.
    std::map<u32,InventoryGroundPose> observed;
    for(const auto& row:parent_catalog) {
        if(!row.online || row.parent!=65535 || row.domain!=ObjectDomain::CommonItem || shared_consumable(row.section.c_str()))continue;
        auto* se=journal_registry->object(row.local,true);
        auto* native=smart_cast<CGameObject*>(Level().Objects.net_Find(row.local));
        if(!se || !se->m_bOnline || se->ID_Parent!=65535 || !native || native->H_Parent() || native->getDestroy() ||
            !native->cast_inventory_item() || coop_world_object_life(row.local)!=row.life)continue;
        auto* holder=native->cast_physics_shell_holder();auto* shell=holder?holder->PPhysicsShell():nullptr;
        if(!shell || !shell->isActive() || !shell->get_ElementsNumber())continue;
        InventoryGroundPose pose;pose.life=row.life;
        pose.graph=native->ai_location().game_vertex_id();pose.node=native->ai_location().level_vertex_id();
        Fmatrix transform;shell->GetGlobalTransformDynamic(&transform);pose.pose=coop_pose_array(transform);
        if(!canonical_ragdoll_pose(pose.pose) || !pose.valid()) {
            Msg("! coop ground pose source rejected section=%s life=%u graph=%u node=%u",row.section.c_str(),row.life,pose.graph,pose.node);
            return false;
        }
        const auto previous=ground_poses.find(row.life);
        if(!snapshot && previous!=ground_poses.end() && previous->second.graph==pose.graph &&
            previous->second.node==pose.node && initial_pose_matches(previous->second.pose,pose.pose)) {
            observed.emplace(row.life,previous->second);continue;
        }
        std::vector<u8> bytes;
        if(!encode_ground_pose(pose,bytes) || authority_journal.append(authority_journal.scope(),JournalKind::InventoryGroundPose,
            row.life,0,bytes)!=JournalResult::Ok)return false;
        observed.emplace(row.life,pose);
    }
    ground_poses.swap(observed);return true;
}
static bool publish_inventory_contents(bool snapshot)
{
    using namespace coop_world;
    if(!journal_registry || !parent_queue.active())return true;
    const u32 now=GetTickCount();
    if(!snapshot && now-inventory_sample_time<250)return true;
    inventory_sample_time=now;
    if(snapshot)published_inventory.clear();
    for(const auto& row:parent_catalog) {
        if(!row.online || row.domain!=ObjectDomain::CommonItem || shared_consumable(row.section.c_str()))continue;
        auto* se=journal_registry->object(row.local,true);
        auto* native=smart_cast<CGameObject*>(Level().Objects.net_Find(row.local));
        if(!se || !se->m_bOnline || !native || native->getDestroy() || se->ID_Parent!=row.parent ||
            coop_world_object_life(row.local)!=row.life || (native->H_Parent()?native->H_Parent()->ID():65535)!=row.parent ||
            !native->cast_inventory_item())continue;
        u32 owner=0;
        if(row.parent!=65535) {
            auto* parent=native->H_Parent();
            if(!smart_cast<CAI_Stalker*>(parent) && !smart_cast<CInventoryBox*>(parent))continue;
            owner=coop_world_object_life(row.parent);
            if(!owner)return false;
        }
        InventoryState state;std::vector<u8> data;
        if(!coop_read_inventory(*native,row.life,state) || !write_inventory_state(state,data)) {
            Msg("! coop inventory sample rejected section=%s life=%u",row.section.c_str(),row.life);return false;
        }
        const auto previous=published_inventory.find(row.life);
        if(previous!=published_inventory.end() && previous->second==data)continue;
        if(authority_journal.append(authority_journal.scope(),JournalKind::InventoryContents,row.life,owner,data)!=JournalResult::Ok)return false;
        published_inventory[row.life]=std::move(data);
    }
    return true;
}
static bool publish_squads(bool members,bool seed=false)
{
    using namespace coop_world;
    if(!journal_registry || !parent_queue.active())return true;
    const u32 now=GetTickCount();
    if(!seed && !squads_dirty && now-squad_sample_time<250)return true;
    const auto* actor=ai().alife().graph().actor();
    if(!actor || !ai().game_graph().valid_vertex_id(actor->m_tGraphID))return false;
    const auto map=ai().game_graph().vertex(actor->m_tGraphID)->level_id();
    std::map<u32,size_t> catalog;
    for(size_t i=0;i<parent_catalog.size();++i)catalog[parent_catalog[i].life]=i;
    auto publish=[&](const SquadChange& event){
        std::vector<u8> data;
        return encode_squad(event,data) && authority_journal.append(authority_journal.scope(),JournalKind::Squad,
            event.life,0,data)==JournalResult::Ok;
    };
    std::map<u32,u32> associations;
    for(auto it=watched_squads.begin();it!=watched_squads.end();) {
        const auto current=it++;const auto life=current->second;
        auto* group=smart_cast<CSE_ALifeOnlineOfflineGroup*>(journal_registry->object(current->first,true));
        if(!group || coop_world_object_life(current->first)!=life){watched_squads.erase(current);continue;}
        auto found=catalog.find(life);
        if(!ai().game_graph().valid_vertex_id(group->m_tGraphID))continue;
        const auto* point=ai().game_graph().vertex(group->m_tGraphID);
        const bool distant=point->level_id()!=map;
        if(distant && (found==catalog.end() || parent_catalog[found->second].domain!=ObjectDomain::CommonOther))continue;
        if(distant && !members)continue;
        if(distant && !seed && !departed_squads.count(life) && !group->m_bOnline) {
            // Native parking is acknowledged before relocating an existing tree.
            bool parked=true;
            for(const auto& edge:group->squad_members()) {
                const auto member=catalog.find(coop_world_object_life(edge.first));
                if(member!=catalog.end() && parent_catalog[member->second].online){parked=false;break;}
            }
            if(parked) {
                SquadChange exit;exit.op=SquadOp::Depart;exit.life=life;exit.host_id=group->ID;exit.section=*group->s_name;
                exit.graph=group->m_tGraphID;exit.node=point->level_vertex_id();
                const auto& pos=point->level_point();exit.position={pos.x,pos.y,pos.z};
                if(!publish(exit))return false;
                departed_squads.insert(life);parent_catalog[found->second].online=false;
            }
        }
        const bool arrival=found!=catalog.end() && parent_catalog[found->second].domain==ObjectDomain::OtherMap;
        if(found!=catalog.end() && !arrival && parent_catalog[found->second].domain!=ObjectDomain::CommonOther)continue;
        if(!members) {
            const bool birth=found==catalog.end() || arrival;
            const bool returning=departed_squads.count(life)!=0;
            if(!birth && !returning && parent_catalog[found->second].online==bool(group->m_bOnline))continue;
            if(group->ID_Parent!=65535 || !ai().level_graph().valid_vertex_id(group->m_tNodeID))continue;
            SquadChange event;event.op=birth?SquadOp::Birth:(returning?SquadOp::Return:SquadOp::Presence);event.life=life;event.section=*group->s_name;event.host_id=group->ID;
            event.online=group->m_bOnline;event.graph=group->m_tGraphID;event.node=group->m_tNodeID;
            event.position={group->o_Position.x,group->o_Position.y,group->o_Position.z};
            if(!publish(event))return false;
            if(returning)departed_squads.erase(life);
            if(arrival) {
                auto& row=parent_catalog[found->second];
                if(row.online || row.parent!=65535 || row.local!=event.host_id || row.section!=event.section)return false;
                row.domain=ObjectDomain::CommonOther;row.online=event.online;
                Msg("* coop squad arrived life=%u host=%u members=%u",life,group->ID,unsigned(group->squad_members().size()));
            } else if(birth) {
                parent_catalog.push_back({group->ID,65535,life,ObjectDomain::CommonOther,event.section,event.online});
                if(!validate_snapshot_ids(parent_catalog))return false;
            } else parent_catalog[found->second].online=event.online;
            continue;
        }
        if(found==catalog.end())continue;
        for(const auto& pair:group->squad_members()) {
            auto* unit=pair.second;
            if(!unit || journal_registry->object(pair.first,true)!=unit || unit->m_group_id!=group->ID)return false;
            const u32 member_life=coop_world_object_life(pair.first);
            auto row=catalog.find(member_life);
            if(row!=catalog.end() && parent_catalog[row->second].domain==ObjectDomain::CommonCreature &&
                !associations.emplace(member_life,life).second)return false;
        }
    }
    if(!members)return true;
    if(!seed) {
        auto changes=associations;
        for(const auto& old:published_memberships)changes.emplace(old.first,0);
        for(const auto& entry:changes) {
            const auto old=published_memberships.find(entry.first);
            const u32 previous=old==published_memberships.end()?0:old->second;
            if(entry.second==previous || !catalog.count(entry.first))continue;
            SquadChange event;event.op=SquadOp::Member;event.life=entry.first;event.from=previous;event.to=entry.second;
            if(!publish(event))return false;
        }
    }
    published_memberships=std::move(associations);squads_dirty=false;squad_sample_time=now;
    return true;
}
void coop_world_capture_ready()
{
    coop_world_capture_parents();
    if (!journal_registry || journal_failed || !g_pGameLevel) return;
    if(!publish_squads(false)){mark_journal_failure(__FUNCTION__,__LINE__);return;}
    for(auto it=switched_stalkers.begin();it!=switched_stalkers.end();) {
        bool later=false;
        if(!publish_stalker_presence(it->first,it->second,later)){mark_journal_failure(__FUNCTION__,__LINE__);return;}
        if(later)++it;else it=switched_stalkers.erase(it);
    }
    if(!publish_box_access() || !publish_inventory_births() || !publish_inventory_moves() || !publish_inventory_contents(false) || !publish_ground_poses(false)){mark_journal_failure(__FUNCTION__,__LINE__);return;}
    if(!sample_stalker_corpses()){mark_journal_failure(__FUNCTION__,__LINE__);return;}
    // Deferred until the session tick: g_sv_Spawn (including Game().OnSpawn)
    // and synchronous script callbacks must have returned. Never dereference
    // the saved pointer: resolve and check the current runtime and registry life.
    std::map<u32,CoopRuntimeReady> deferred;
    while (!selected_ready_pending.empty()) {
        const auto ready=selected_ready_pending.begin()->second;
        selected_ready_pending.erase(selected_ready_pending.begin());
        const auto scope=authority_journal.scope();uint32_t life=0;
        auto* object=smart_cast<CGameObject*>(Level().Objects.net_Find(ready.local));
        const auto* server=journal_registry->object(ready.local,true);
        if (ready.session!=scope.session || ready.map!=scope.map || ready.epoch!=scope.authority_epoch ||
            !object || object!=ready.body || object->getDestroy() || !server || !server->m_bOnline ||
            !journal_registry->coop_life_id(ready.local,life) || life!=ready.life) { ++selected_ready_cancelled;continue; }
        coop_world::SelectedState state;state.life=life;
        state.section=coop_world::selected_kind(*server->s_name);
        if (!state.section) { ++selected_ready_cancelled;continue; }
        if(state.section==1 && waiting_for_squad_location(smart_cast<const CSE_ALifeMonsterAbstract*>(server))) {
            deferred.emplace(life,ready);continue;
        }
        if (state.section==2 && !coop_pickup::finish_return_state(ready.local)) {mark_journal_failure(__FUNCTION__,__LINE__);return;}
        if (server->ID_Parent!=65535 && !journal_registry->coop_life_id(server->ID_Parent,state.parent_life)) { mark_journal_failure(__FUNCTION__,__LINE__);return; }
        // Includes personal objects and repeated online materializations. This
        // observation is NOT authorization for a common-world Spawn/import.
        const coop_world::SnapshotID row{ready.local,server->ID_Parent,life,coop_world::ObjectDomain::Invalid,*server->s_name,true};
        std::vector<uint8_t> classified_payload;
        if (!coop_world_read_selected_state(row,state) ||
            !coop_world_capture_native_ready(journal_registry->object(ready.local,true),state,classified_payload)) {
            mark_journal_failure(__FUNCTION__,__LINE__);return;
        }
        coop_world::ClassifiedReady classified;
        const coop_world::JournalRecord completed{authority_journal.sequence()+1,coop_world::JournalKind::SelectedReady,life,0,classified_payload};
        if(!coop_world::decode_classified_ready(completed,classified)){mark_journal_failure(__FUNCTION__,__LINE__);return;}
        if (state.section==1 && classified.domain==coop_world::ObjectDomain::CommonCreature) {
            const auto previous=std::find_if(parent_catalog.begin(),parent_catalog.end(),
                [&](const coop_world::SnapshotID& r){return r.life==life && r.local==ready.local && r.section==*server->s_name;});
            if(previous!=parent_catalog.end()) {
                if(previous->domain==coop_world::ObjectDomain::OtherMap && !previous->online && previous->parent==65535)
                    previous->domain=coop_world::ObjectDomain::CommonCreature;
                if(previous->domain!=coop_world::ObjectDomain::CommonCreature){mark_journal_failure(__FUNCTION__,__LINE__);return;}
                previous->online=true;
            }
        }
        if(state.section==2 && !state.parent_life && classified.domain==coop_world::ObjectDomain::CommonItem) {
            const auto previous=std::find_if(parent_catalog.begin(),parent_catalog.end(),
                [&](const coop_world::SnapshotID& r){return r.life==life;});
            if(previous!=parent_catalog.end() && !previous->online &&
                (previous->domain==classified.domain || previous->domain==coop_world::ObjectDomain::OtherMap)) {
                if(previous->local!=ready.local || previous->parent!=65535 || previous->section!=*server->s_name ||
                    !parent_queue.add(scope,state)){mark_journal_failure(__FUNCTION__,__LINE__);return;}
                previous->online=true;previous->domain=classified.domain;
            }
        }
        const bool direct_personal=state.section==2 && classified.domain==coop_world::ObjectDomain::Personal &&
            std::any_of(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& r){return r.life==state.parent_life && r.domain==coop_world::ObjectDomain::Actor;});
        if(parent_queue.active()&&(coop_world::common_domain(classified.domain)||direct_personal)&&
            std::none_of(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& r){return r.life==life;})) {
            auto catalog=parent_catalog;catalog.push_back({ready.local,server->ID_Parent,life,classified.domain,*server->s_name,true});
            if(!coop_world::validate_snapshot_ids(catalog)||(state.section==2&&!parent_queue.add(scope,state))){mark_journal_failure(__FUNCTION__,__LINE__);return;}
            parent_catalog=std::move(catalog);
        }
        if(authority_journal.append(scope,coop_world::JournalKind::SelectedReady,life,0,classified_payload)!=coop_world::JournalResult::Ok){mark_journal_failure(__FUNCTION__,__LINE__);return;}
        if(state.dead)journal_dead_lives.insert(life);
        journal_birth_pending.erase(life);
        ++selected_ready_emitted;
        Msg("* coop classified_ready life=%u valid=%u bytes=%u mode=journal imported=0",life,1u,unsigned(classified_payload.size()));
        FlushLog();
    }
    selected_ready_pending.insert(deferred.begin(),deferred.end());
    if(!publish_squads(true))mark_journal_failure(__FUNCTION__,__LINE__);
}
void coop_world_capture_state_write(const CSE_Abstract* object)
{
    if (!capture_registry || !capture_fields_active || !object) return;
    // Ignore a provisional/stale pointer; never assign its write to a different
    // registered object sharing the local id. A changed registered life still
    // invalidates the captured object, even before the next field comparison.
    if (capture_registry->object(object->ID,true)!=object) return;
    for (const auto& row:capture_fields) {
        if (row.identity.local!=object->ID) continue;
        if (capture_write_attempts!=(std::numeric_limits<uint64_t>::max)()) ++capture_write_attempts;
        if (!capture_field_failed)
            Msg("! coop snapshot fields changed phase=%s life=%u; capture rejected","state_write",row.identity.life);
        capture_failed=capture_field_failed=true;
        return;
    }
}
bool coop_world_capture_writes_active()
{
    return capture_registry && capture_fields_active;
}
void coop_world_capture_address_write(const void* address)
{
    if (!coop_world_capture_writes_active() || !address) return;
    for (const auto& row:capture_fields) {
        auto* server=capture_registry->object(row.identity.local,true);
        if (!server) continue;
        bool matches=address==server || address==&server->o_Position || address==&server->o_Angle;
        if (!matches) {
            auto* inventory=smart_cast<CSE_ALifeInventoryItem*>(server);
            matches=address==inventory || address==server->visual();
        }
        if (!matches) {
            auto* creature=smart_cast<CSE_ALifeCreatureAbstract*>(server);
            matches=creature && address==&creature->o_torso;
        }
        if (!matches && g_pGameLevel) {
            auto* runtime=smart_cast<CGameObject*>(Level().Objects.net_Find(row.identity.local));
            if (runtime && runtime==row.runtime) {
                const auto& pose=runtime->XFORM();
                matches=address==&pose.i || address==&pose.j || address==&pose.k || address==&pose.c;
            }
        }
        if (matches) { coop_world_capture_state_write(server); return; }
    }
}
void coop_world_capture_local_write(CGameObject* object)
{
    if (!capture_registry || !capture_fields_active || !g_pGameLevel || !object ||
        Level().Objects.net_Find(object->ID())!=object) return;
    coop_world_capture_state_write(capture_registry->object(object->ID(),true));
}
bool coop_world_begin_capture_fields()
{
    capture_fields_active=false;capture_fields.clear();capture_field_failed=false;
    capture_field_checks=capture_field_reads=capture_write_attempts=0;capture_field_objects=0;
    if (!capture_registry || capture_registry!=journal_registry || !g_pGameLevel) return false;
    for (u32 i=0;i<Level().Objects.o_count();++i) {
        auto* object=smart_cast<CGameObject*>(Level().Objects.o_get_by_iterator(i));
        if (!object || object->getDestroy() || !*object->cNameSect()) continue;
        const uint8_t section=coop_world::selected_kind(*object->cNameSect());
        if (!section && !smart_cast<CAI_Stalker*>(object)) continue;
        const auto* server=journal_registry->object(object->ID(),true);uint32_t life=0;
        if (!server || !journal_registry->coop_life_id(object->ID(),life) || capture_fields.size()>=65535) {
            capture_failed=capture_field_failed=true;return false;
        }
        const auto domain = capture_domains.find(object->ID());
        if (domain == capture_domains.end()) return false;
        if (!section && domain->second!=coop_world::ObjectDomain::CommonCreature) continue;
        coop_world::CapturedFields row;
        row.identity={object->ID(),server->ID_Parent,life,domain->second,*server->s_name,true};
        row.runtime=object;
        if (!section) {
            coop_world::StalkerVitals vitals;
            if (!read_stalker_vitals(object->ID(),life,vitals) ||
                !coop_world::encode_stalker_vitals(vitals,row.stalker_vitals)) return false;
            capture_fields.push_back(std::move(row));
            continue;
        }
        coop_world::SelectedState state;state.life=life;state.section=section;
        if (server->ID_Parent!=65535 && !journal_registry->coop_life_id(server->ID_Parent,state.parent_life)) {
            capture_failed=capture_field_failed=true;return false;
        }
        if (!coop_world_read_selected_state(row.identity,state) || !coop_world::write_selected_state(state,row.bytes.data())) {
            capture_failed=capture_field_failed=true;return false;
        }
        capture_fields.push_back(std::move(row));
    }
    capture_field_objects=static_cast<unsigned>(capture_fields.size());
    capture_fields_active=true;return true;
}
void coop_world_capture_fields_after_export()
{
    if (!capture_registry) return;
    // ClientSend first synchronizes the native server graph/node values. Never
    // replace the reference if a save callback starts a nested save.
    if (capture_fields_started) {
        capture_failed=capture_field_failed=true;
        Msg("! coop snapshot fields changed phase=%s life=%u; capture rejected","nested_prepare",0u);
        return;
    }
    capture_fields_started=true;
    if (!coop_world_begin_capture_fields()) capture_failed=capture_field_failed=true;
}
void coop_world_check_capture_fields(const char* phase)
{
    if (!capture_registry || !capture_fields_active || capture_failed) return;
    ++capture_field_checks;
    bool unchanged=capture_field_boundary.unchanged(authority_journal.scope(),authority_journal.sequence(),
        journal_registry,g_pGameLevel,Device.dwFrame,journal_failed,selected_ready_pending.size());
    uint32_t changed_life=0;
    if (unchanged) for (const auto& row:capture_fields) {
        ++capture_field_reads;
        if (!row.stalker_vitals.empty()) {
            coop_world::StalkerVitals vitals;
            std::vector<u8> bytes;
            if (Level().Objects.net_Find(row.identity.local)!=row.runtime ||
                !read_stalker_vitals(row.identity.local,row.identity.life,vitals) ||
                !coop_world::encode_stalker_vitals(vitals,bytes) || bytes!=row.stalker_vitals) {
                unchanged=false;changed_life=row.identity.life;break;
            }
            continue;
        }
        coop_world::SelectedState state;state.life=row.identity.life;state.section=row.bytes[16];
        state.parent_life=coop_world_wire::read32(row.bytes.data()+4);
        std::array<uint8_t,coop_world::selected_row_bytes> bytes{};
        if (smart_cast<CGameObject*>(Level().Objects.net_Find(row.identity.local))!=row.runtime ||
            !coop_world_read_selected_state(row.identity,state) || !coop_world::write_selected_state(state,bytes.data()) || bytes!=row.bytes) {
            unchanged=false;changed_life=row.identity.life;break;
        }
    }
    if (!unchanged) {
        capture_failed=capture_field_failed=true;
        Msg("! coop snapshot fields changed phase=%s life=%u; capture rejected",phase?phase:"unknown",changed_life);
    }
}
void coop_world_capture_callback_failed(const char* phase)
{
    if (!capture_registry) return; // Ordinary saves keep their existing behavior.
    capture_failed=true;
    if (capture_callback_failures!=(std::numeric_limits<uint32_t>::max)()) ++capture_callback_failures;
    Msg("! coop snapshot callback failed phase=%s; capture rejected",phase?phase:"unknown");
}
bool coop_world_seal_bundle(coop_world_wire::Pair& pair,const char* name)
{
    selected_bundle={};selected_bundle_bytes={};selected_bundle_valid=false;
    // Pair is not returned to the caller until this synchronous function and
    // snapshot succeed. Supply its final name before binding the file bytes.
    if (selected_baseline_valid && name &&
        coop_world_wire::valid_basename(name,strnlen(name,sizeof(pair.basename)))) {
        xr_strcpy(pair.basename,name);
        selected_bundle_valid=selected_bundle.capture(selected_baseline.checkpoint,pair,selected_baseline_bytes) &&
            selected_bundle.encode(selected_bundle_bytes);
    }
    if (!selected_bundle_valid) {
        selected_bundle={};selected_bundle_bytes={};pair.clear();
    }
    return selected_bundle_valid;
}
bool coop_world_snapshot(coop_world_wire::Pair& pair)
{
    // A nested save must not overwrite the outer capture's files or catalog.
    if (capture_registry) return false;
    pair.clear();
    selected_baseline={};selected_baseline_bytes.clear();selected_baseline_valid=false;
    selected_bundle={};selected_bundle_bytes={};selected_bundle_valid=false;
    // Single-player direct-connect sends ClientSave synchronously to this server.
    if (!g_pGameLevel || !psNET_direct_connect || !ai().get_alife() || !Actor() || !Actor()->g_Alive() ||
        journal_failed || !authority_journal.scope().valid() || journal_registry!=&ai().alife().objects()) return false;
    // Finish already returned spawn callbacks BEFORE choosing the cut. A new
    // pending spawn during save is a rejection, not silently moved past base.
    coop_world_capture_ready();
    if(parent_queue.pending()!=0)return false;
    const auto* physics = physics_world();
    u64 first_pass = 0;
    if (!physics || !physics_step_revision(first_pass)) {
        Msg("! coop snapshot refused during physics update");
        return false;
    }
    if (journal_failed || !selected_ready_pending.empty() || !allocate_name()) return false;
    capture_registry = &ai().alife().objects(); capture_domains.clear(); capture_ids.clear(); capture_failed = false;
    capture_callback_failures=0;
    audit_snapshot_domains();
    string_path previous, report;
    xr_strcpy(previous, g_last_saved_game); xr_strcpy(report, g_bug_report_file);
    NET_Packet packet; packet.write_start(); packet.w_stringZ(basename); packet.w_u8(0); packet.r_pos = 0;
    coop_world_sample_poses(true);
    const coop_world::CaptureBoundary boundary{authority_journal.scope(),authority_journal.sequence(),
        journal_registry,g_pGameLevel,Device.dwFrame};
    capture_field_boundary=boundary;
    capture_fields_started=capture_fields_active=capture_field_failed=false;
    capture_fields.clear();capture_field_checks=capture_field_reads=capture_write_attempts=0;capture_field_objects=0;
    try {
        const_cast<CALifeSimulator&>(ai().alife()).save(packet);
    } catch (...) {
        // Keep the normal cleanup path, restore global save names, and never
        // publish partly serialized native/Lua files after an exception.
        coop_world_capture_callback_failed("alife_save");
    }
    if (!capture_fields_started) capture_failed=capture_field_failed=true;
    coop_world_check_capture_fields("save_return");
    capture_fields_active=false;
    coop_world_sample_poses(true);
    // Necessary invariants only: unobserved/ABA callback mutations and the
    // complete native/Lua save still require a separate consistency proof.
    const bool journal_changed=!boundary.unchanged(authority_journal.scope(),authority_journal.sequence(),
        journal_registry,g_pGameLevel,Device.dwFrame,journal_failed,selected_ready_pending.size());
    u64 last_pass = 0;
    const bool physics_unchanged = physics_world() == physics && physics_step_revision(last_pass) && first_pass == last_pass;
    Msg("* coop capture physics first=%llu last=%llu unchanged=%u",first_pass,last_pass,physics_unchanged?1u:0u);
    if (!physics_unchanged) capture_failed = true;
    const bool boundary_unchanged = !journal_changed && physics_unchanged && !capture_callback_failures && !capture_field_failed;
    if (!boundary_unchanged) {
        ++journal_save_rejected;
        Msg("! coop snapshot rejected: boundary or callback failure (scope/world/frame/physics/sequence/failure/pending)");
    }
    capture_registry = nullptr;
    xr_strcpy(g_last_saved_game, previous); xr_strcpy(g_bug_report_file, report);
    std::vector<uint32_t> planned;
    bool ok = !capture_failed && !journal_changed && coop_world::materialization_order(capture_ids,planned) &&
        coop_world::encode_snapshot_ids(capture_ids,pair.files[2]) &&
        read_file(paths[0], pair.files[0]) && read_file(paths[1], pair.files[1]);
    // Publish the exact selected bytes sampled after ClientSend and checked across save callbacks.
    if (ok && selected_baseline_serial!=(std::numeric_limits<uint64_t>::max)()) {
        const coop_world_wire::SnapshotCheckpoint checkpoint{boundary.scope,++selected_baseline_serial,boundary.sequence};
        selected_baseline_valid=coop_world::build_captured_baseline(checkpoint,capture_ids,capture_fields,selected_baseline) &&
            coop_world::encode_selected_baseline(selected_baseline,selected_baseline_bytes);
        if (!selected_baseline_valid) { selected_baseline={};selected_baseline_bytes.clear(); }
    }
    ok=ok && selected_baseline_valid;
    if (ok) ok=coop_world_seal_bundle(pair,basename);
    if (ok) {
        parent_queue.clear();
        ok=parent_queue.begin(authority_journal.scope(),selected_baseline.rows);
        if(ok) {
            parent_catalog=capture_ids;watched_boxes.clear();published_box_access.clear();box_sample_time=0;
            for(const auto& row:capture_ids)if(row.online && row.domain==coop_world::ObjectDomain::CommonOther &&
                row.parent==65535 && smart_cast<CSE_ALifeInventoryBox*>(journal_registry->object(row.local,true)))
                watched_boxes[row.local]=row.life;
            watched_squads.clear();published_memberships.clear();departed_squads.clear();squads_dirty=true;
            for(const auto& row:capture_ids)if((row.domain==coop_world::ObjectDomain::CommonOther || row.domain==coop_world::ObjectDomain::OtherMap) && row.parent==65535 &&
                smart_cast<CSE_ALifeOnlineOfflineGroup*>(journal_registry->object(row.local,true)))watched_squads[row.local]=row.life;
            if(!publish_squads(true,true))ok=false;
            switched_stalkers.clear();stalker_corpses.clear();stalker_corpse_seen.clear();stalker_corpse_settled.clear();
            coop_stalker_view::clear();snapshot_stalkers.clear();
            std::map<u32,const coop_world::CapturedFields*> humans;
            for (const auto& row:capture_fields)
                if (!row.stalker_vitals.empty() && !humans.emplace(row.identity.life,&row).second) ok=false;
            for (const auto& row:capture_ids) {
                if (!row.online || row.domain!=coop_world::ObjectDomain::CommonCreature || row.parent!=65535 ||
                    !coop_stalker_view::bind_host(row.local,row.life)) continue;
                auto it=humans.find(row.life);
                coop_world::StalkerVitals event;
                if (it==humans.end() || it->second->identity.local!=row.local ||
                    it->second->identity.section!=row.section ||
                    !coop_world::decode_stalker_vitals(row.life,it->second->stalker_vitals,event)) {
                    ok=false;break;
                }
                if(event.dead())stalker_corpses.emplace(row.local,event);
                snapshot_stalkers.push_back(std::move(event));
                humans.erase(it);
            }
            if (!humans.empty()) ok=false;
            for(const auto& row:capture_ids)
                if(!row.online && row.domain==coop_world::ObjectDomain::CommonCreature && coop_world::selected_kind(row.section.c_str())==1)
                    journal_birth_pending.insert(row.life);
        }
    }
    Msg("* coop bundle captured valid=%u bytes=%u snapshot=%llu base=%llu mode=host_snapshot atomic=0",
        selected_bundle_valid?1:0,selected_bundle_valid?static_cast<unsigned>(selected_bundle_bytes.size()):0,
        static_cast<unsigned long long>(selected_bundle.checkpoint().snapshot_id),
        static_cast<unsigned long long>(selected_bundle.checkpoint().base_sequence));
    Msg("* coop capture boundary unchanged=%u baseline_required=1 baseline_valid=%u accepted=%u atomic=0",
        boundary_unchanged?1:0,selected_baseline_valid?1:0,ok?1:0);
    unsigned baseline_dogs=0,baseline_medkits=0,baseline_dead=0;
    for (const auto& row:selected_baseline.rows) { if (row.section==1) { ++baseline_dogs;if(row.dead) ++baseline_dead; } else ++baseline_medkits; }
    Msg("* coop baseline captured valid=%u dogs=%u medkits=%u dead_dogs=%u format=CSB2 bytes=%u crc=%08x source=after_client_send fields_only=1",
        selected_baseline_valid?1:0,baseline_dogs,baseline_medkits,baseline_dead,static_cast<unsigned>(selected_baseline_bytes.size()),
        coop_world_wire::checksum(selected_baseline_bytes.data(),selected_baseline_bytes.size()));
    Msg("* coop snapshot identities records=%u bytes=%u valid=%u", static_cast<unsigned>(capture_ids.size()),
        static_cast<unsigned>(pair.files[2].size()),ok ? 1 : 0);
    Msg("* coop materialization snapshot planned=%u valid=%u applied=0",static_cast<unsigned>(planned.size()),ok?1:0);
    capture_domains.clear(); capture_ids.clear();
    if (ok) xr_strcpy(pair.basename, basename);
    else pair.clear();
    coop_world_cleanup();
    Msg(ok ? "* coop world snapshot complete" : "! coop world snapshot pair missing or oversized");
    return ok;
}
bool coop_world_export_bundle(const coop_world_wire::Pair& pair,const coop_world::Scope& scope,
    std::array<uint8_t,coop_world_wire::SnapshotBundleManifest::wire_bytes>& manifest,std::vector<uint8_t>& baseline)
{
    if (!selected_bundle_valid || !(selected_bundle.checkpoint().scope==scope) ||
        !selected_bundle.matches(selected_baseline.checkpoint,pair,selected_baseline_bytes)) return false;
    manifest=selected_bundle_bytes;baseline=selected_baseline_bytes;return true;
}
bool coop_world_window_begin(const coop_world::Scope& scope)
{
    if(!selected_bundle_valid || journal_failed || !journal_registry || !(selected_bundle.checkpoint().scope==scope) ||
        !window_cursor.begin(authority_journal,selected_bundle.checkpoint()))return false;
    // Pin the cut first. These values were read at that cut, and are the first
    // records a new mirror must apply before accepting later live changes.
    for(const auto& event:snapshot_stalkers) {
        std::vector<u8> payload;
        if(!coop_world::encode_stalker_vitals(event,payload) ||
            authority_journal.append(scope,coop_world::JournalKind::StalkerVitals,event.life,0,payload)!=coop_world::JournalResult::Ok) {
            window_cursor.release(authority_journal);mark_journal_failure(__FUNCTION__,__LINE__);return false;
        }
    }
    snapshot_stalkers.clear();
    if(!publish_inventory_contents(true) || !publish_ground_poses(true)) {
        window_cursor.release(authority_journal);mark_journal_failure(__FUNCTION__,__LINE__);return false;
    }
    return true;
}
bool coop_world_window_ok()
{
    return !window_cursor.active() || (!journal_failed && window_cursor.valid(authority_journal));
}
void coop_world_window_release()
{
    if(window_cursor.active()) {
        Msg("* coop window released snapshot=%llu applied=%llu journal=%llu retained=%u",
            (unsigned long long)window_cursor.checkpoint().snapshot_id,(unsigned long long)window_cursor.applied(),
            (unsigned long long)authority_journal.sequence(),coop_world_window_ok()?1:0);
        window_cursor.release(authority_journal);
    }
}
bool coop_world_window_changed()
{
    return window_cursor.active() && authority_journal.sequence()>window_cursor.applied();
}
bool coop_world_window_sent(const coop_world_wire::SnapshotCheckpoint& cp,uint64_t after,uint64_t head)
{
    return !journal_failed && window_cursor.sent(authority_journal,cp,after,head);
}
bool coop_world_window_ack(const coop_world_wire::SnapshotCheckpoint& cp,uint64_t after,uint64_t head)
{
    return !journal_failed && window_cursor.acknowledge(authority_journal,cp,after,head);
}
bool coop_world_export_window(const coop_world_wire::SnapshotCheckpoint& cp,std::vector<uint8_t>& bytes,uint64_t& after,uint64_t& head)
{
    coop_world_capture_parents();
    coop_world_wire::JournalWindow window;
    if(journal_failed || !(window_cursor.checkpoint()==cp) || !window_cursor.capture(authority_journal,window) ||
        !coop_world_wire::encode_journal_window(window,bytes))return false;
    after=window.after;head=window.head;
    return true;
}
bool coop_world_bootstrap_tail_begin(const coop_world::Scope& scope)
{
    if (!selected_bundle_valid || journal_failed || !journal_registry ||
        !(selected_bundle.checkpoint().scope==scope) || !bootstrap_tail.begin(authority_journal,selected_bundle.checkpoint())) return false;
    Msg("* coop bootstrap_tail pinned snapshot=%llu base=%llu applied=0",
        (unsigned long long)bootstrap_tail.checkpoint().snapshot_id,(unsigned long long)bootstrap_tail.checkpoint().base_sequence);
    return true;
}
bool coop_world_bootstrap_tail_ok()
{
    return !bootstrap_tail.active() || (!journal_failed && bootstrap_tail.valid(authority_journal));
}
void coop_world_bootstrap_tail_release()
{
    if (bootstrap_tail.active()) {
        Msg("* coop bootstrap_tail released snapshot=%llu base=%llu head=%llu retained=%u applied_head=%llu continuous=0",
            (unsigned long long)bootstrap_tail.checkpoint().snapshot_id,(unsigned long long)bootstrap_tail.checkpoint().base_sequence,
            (unsigned long long)authority_journal.sequence(),coop_world_bootstrap_tail_ok()?1:0,(unsigned long long)bootstrap_tail.applied());
        bootstrap_tail.release(authority_journal);
    }
}
bool coop_world_tail_sent(const coop_world_wire::SnapshotCheckpoint& expected,uint64_t head)
{
    return !journal_failed && bootstrap_tail.checkpoint()==expected && bootstrap_tail.sent(authority_journal,head);
}
bool coop_world_tail_ack(const coop_world_wire::SnapshotCheckpoint& expected,uint64_t head)
{
    return !journal_failed && bootstrap_tail.checkpoint()==expected && bootstrap_tail.acknowledge(authority_journal,head);
}
bool coop_world_export_tail(const coop_world_wire::SnapshotCheckpoint& expected,std::vector<uint8_t>& bytes,uint64_t& head)
{
    if (journal_failed || !bootstrap_tail.active() || !(bootstrap_tail.checkpoint()==expected)) return false;
    coop_world_wire::JournalRange range;range.checkpoint=expected;
    if (!bootstrap_tail.copy(authority_journal,range.head,range.records) || !coop_world_wire::encode_journal_range(range,bytes)) return false;
    head=range.head;
    Msg("* coop tail captured snapshot=%llu base=%llu head=%llu records=%u bytes=%u applied=0",
        (unsigned long long)expected.snapshot_id,(unsigned long long)expected.base_sequence,(unsigned long long)head,
        unsigned(range.records.size()),unsigned(bytes.size()));
    return true;
}
bool coop_world_install(const coop_world_wire::Pair& pair, const coop_world::Scope& scope)
{
    if (!pair.complete || pair.files[0].size() < 13 ||
        !coop_world_wire::valid_basename(pair.basename, strnlen(pair.basename, sizeof(pair.basename)))) return false;
    std::vector<coop_world::SnapshotID> identities;
    if (!scope.valid() || !coop_world::decode_snapshot_ids(pair.files[2].data(),pair.files[2].size(),identities)) return false;
    std::vector<uint32_t> planned;
    if (!coop_world::materialization_order(identities,planned)) return false;
    const auto& save = pair.files[0];
    const u32 unpacked = coop_world_wire::read32(save.data() + 8);
    if (coop_world_wire::read32(save.data()) != u32(-1) ||
        coop_world_wire::read32(save.data() + 4) != ALIFE_VERSION || !unpacked || unpacked > 256 * 1024 * 1024) return false;
    std::vector<u8> scratch(unpacked);
    if (!rtc_decompress_checked(scratch.data(), unpacked, save.data() + 12, u32(save.size() - 12))) return false;
    // Use the basename received from the host instead of generating a new one.
    if (allocated) return false;
    xr_strcpy(basename, pair.basename);
    string_path save_directory_path;
    const char* save_directory = FS.update_path(save_directory_path, "$game_saves$", "");
    if (!CreateDirectoryA(save_directory, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    const char* extensions[] = { ".scop", ".scoc", ".scop.part", ".scoc.part", ".lock" };
    for (unsigned i = 0; i != 5; ++i) {
        string_path relative; xr_sprintf(relative, "%s%s", basename, extensions[i]);
        FS.update_path(paths[i], "$game_saves$", relative);
        if (GetFileAttributesA(paths[i]) != INVALID_FILE_ATTRIBUTES) return false;
    }
    HANDLE h = CreateFileA(paths[4], GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h); allocated = true;
    // No visible .scop until the entire received pair has passed validation.
    if (!write_file(paths[3], pair.files[1]) || !write_file(paths[2], pair.files[0]) ||
        !MoveFileExA(paths[3], paths[1], MOVEFILE_WRITE_THROUGH) ||
        !MoveFileExA(paths[2], paths[0], MOVEFILE_WRITE_THROUGH)) { coop_world_cleanup(); return false; }
    // Force engine to rescan $game_saves$ so it sees the new files before load attempts.
    FS_Path* saves_path = FS.get_path("$game_saves$");
    if (saves_path) {
        saves_path->m_Flags.set(FS_Path::flNeedRescan, TRUE);
        FS.m_Flags.set(CLocatorAPI::flNeedRescan, TRUE);
    }
    if (!loaded_bindings.begin(scope,identities)) { coop_world_cleanup(); return false; }
    return true;
}
void coop_world_saved_object(const CALifeObjectRegistry& registry, CSE_ALifeDynamicObject* object)
{
    if (&registry != capture_registry) return;
    uint32_t life = 0; const auto domain = capture_domains.find(object->ID);
    if (!registry.coop_life_id(object->ID,life) || domain == capture_domains.end() || capture_ids.size() >= 65535) {
        capture_failed = true; return;
    }
    capture_ids.push_back({object->ID,object->ID_Parent,life,domain->second,*object->s_name,object->m_bOnline});
}
void coop_world_loaded_object(const CALifeObjectRegistry& registry, CSE_ALifeDynamicObject* object)
{
    if (!started || !loaded_bindings.active()) return;
    if (!loaded_registry) loaded_registry = &registry;
    uint32_t life = 0;
    if (loaded_registry != &registry || !registry.coop_life_id(object->ID,life)) life = 0;
    loaded_bindings.observe(object->ID,object->ID_Parent,*object->s_name,life);
}
bool coop_world_bindings_ready()
{
    bool ok = loaded_bindings.complete() && ai().get_alife() && loaded_registry == &ai().alife().objects() &&
        !offline_gate.allowed(loaded_registry) && !materialization_failed;
    unsigned online=0;
    const auto planned=loaded_bindings.online_keys();
    if (ok) for(auto key:planned) {
        uint16_t local=65535;uint32_t life=0;
        // Initial materialization must preserve every host life.
        if (!loaded_bindings.candidate(loaded_bindings.scope(),key,local,life)) { ok=false; break; }
        uint32_t current=0; auto* object=loaded_registry->object(local,true);
        if (!object || !loaded_registry->coop_life_id(local,current) || current!=life || !object->m_bOnline) { ok=false; break; }
        ++online;
    }
    if (ok) materialization_sealed=true;
    Msg("%s coop materialization initial online=%u planned=%u applied=%u",ok?"*":"!",online,static_cast<unsigned>(planned.size()),ok?1:0);
    Msg("%s coop snapshot bindings observed=%u expected=%u complete=%u", ok ? "*" : "!",
        static_cast<unsigned>(loaded_bindings.observed()),static_cast<unsigned>(loaded_bindings.size()),ok ? 1 : 0);
    FlushLog();return ok;
}
bool coop_world_bind_stalker_tree(const CALifeObjectRegistry& registry,const coop_world::Scope& scope,
    const std::vector<std::pair<CSE_ALifeDynamicObject*,u32>>& tree,bool commit)
{
    using namespace coop_world;
    if(!g_pGameLevel || !Level().Server || &registry!=loaded_registry || offline_gate.allowed(&registry) ||
        !materialization_sealed || tree.empty() || !tree.front().first)return false;
    auto* owner=tree.front().first;
    if(!smart_cast<CSE_ALifeHumanStalker*>(owner) || owner->children.size()!=tree.size()-1)return false;
    std::vector<SnapshotID> rows;std::vector<u32> lives;
    for(size_t i=0;i<tree.size();++i) {
        auto* se=tree[i].first;
        u16 existing=65535;u32 saved_life=0;
        const bool dormant=loaded_bindings.dormant_map_entity(scope,tree[i].second,existing,saved_life);
        if(dormant && (!se || existing!=se->ID || coop_world_object_life(existing)!=saved_life))return false;
        if(!se || !se->m_bALifeControl || se->m_bOnline || se->ID==65535 || se->ID_Phantom!=65535 ||
            se->RespawnTime || se->s_flags.is(M_SPAWN_OBJECT_ASPLAYER) || !*se->s_name ||
            (!dormant && (se->m_story_id!=u32(-1) || se->m_spawn_story_id!=u32(-1))) ||
            Level().Objects.net_Find(se->ID) || Level().Server->ID_to_entity(se->ID) ||
            registry.object(se->ID,true)!=((commit || dormant)?se:nullptr) ||
            se->ID_Parent!=(i?owner->ID:65535))return false;
        if(i && (!smart_cast<CSE_ALifeInventoryItem*>(se) || !se->children.empty() || owner->children[i-1]!=se->ID))return false;
        rows.push_back({se->ID,se->ID_Parent,tree[i].second,i?ObjectDomain::CommonItem:ObjectDomain::CommonCreature,*se->s_name,false});
        if(commit) {u32 life=0;if(!registry.coop_life_id(se->ID,life))return false;lives.push_back(life);}
    }
    return loaded_bindings.admit_stalker(scope,rows,lives,commit);
}
bool coop_world_bind_mirror_root(const CALifeObjectRegistry& registry,CSE_ALifeDynamicObject* object,
    const coop_world::Scope& scope,u32 host_life,u32 parent_life,bool commit,bool inventory_birth)
{
    const auto reject=[&](const char* reason) {
        Msg("! coop bind refused reason=%s host_life=%u local=%u section=%s graph=%u node=%u commit=%u",reason,host_life,
            object?unsigned(object->ID):65535,object?*object->s_name:"none",object?unsigned(object->m_tGraphID):0,
            object?unsigned(object->m_tNodeID):0,unsigned(commit));
        return false;
    };
    if(&registry!=loaded_registry || !loaded_bindings.complete() || !(scope==loaded_bindings.scope()) ||
        offline_gate.allowed(&registry) || !materialization_sealed || !object || !host_life ||
        object->ID==65535 || !object->m_bOnline || !object->m_bALifeControl)return reject("context");
    if(object->RespawnTime || object->ID_Phantom!=65535 || !object->children.empty())return reject("native_flags");
    const bool box=inventory_birth && !parent_life && smart_cast<CSE_ALifeInventoryBox*>(object);
    const bool gear=inventory_birth && smart_cast<CSE_ALifeInventoryItem*>(object) && !coop_world::shared_consumable(*object->s_name);
    if(!(box || (smart_cast<CSE_ALifeItem*>(object) && (gear || coop_world::shared_consumable(*object->s_name))) ||
          (smart_cast<CSE_ALifeMonsterBase*>(object) && coop_world::selected_kind(*object->s_name)==1)) || object->m_story_id!=u32(-1) || object->m_spawn_story_id!=u32(-1))return reject("section_or_story");
    if(object->s_flags.is(M_SPAWN_OBJECT_ASPLAYER) || !g_pGameLevel || Level().Objects.net_Find(object->ID))return reject("runtime_occupied");
    if(!ai().level_graph().valid_vertex_id(object->m_tNodeID))repair_spawn_node(object);
    if(!ai().game_graph().valid_vertex_id(object->m_tGraphID) || !ai().level_graph().valid_vertex_id(object->m_tNodeID))return reject("navigation");
    const auto* actor=ai().alife().graph().actor();
    if(!actor || !ai().game_graph().valid_vertex_id(actor->m_tGraphID) ||
        ai().game_graph().vertex(actor->m_tGraphID)->level_id()!=ai().game_graph().vertex(object->m_tGraphID)->level_id())return reject("map");
    const auto* present=registry.object(object->ID,true);uint32_t life=0;
    if(commit) {
        if(present!=object || !registry.coop_life_id(object->ID,life))return false;
    } else {
        if(present)return reject("registry_occupied");
    }
    u16 parent=65535;
    if(parent_life && (!coop_world_resolve(scope,parent_life,parent) || (!gear && !coop_world::shared_consumable(*object->s_name))))return false;
    if(object->ID_Parent!=parent)return reject("parent");
    const coop_world::SnapshotID row{object->ID,parent,host_life,box?coop_world::ObjectDomain::CommonOther:!gear && !coop_world::shared_consumable(*object->s_name) ? coop_world::ObjectDomain::CommonCreature : coop_world::ObjectDomain::CommonItem,*object->s_name,true};
    if(commit)return loaded_bindings.append_materialized(scope,row,life,parent_life);
    return loaded_bindings.preflight_materialized(scope,row,parent_life) || reject("catalog");
}
namespace {
bool resolve_dog_navigation(const coop_world::Scope& scope,uint32_t life,coop_world::NativeDogReferenceKind kind,u16& local)
{
    u16 candidate=65535;
    if(!coop_world_resolve(scope,life,candidate)) {
        u32 expected=0;
        // An arriving squad can still be assigned to a terrain on its old map.
        if(kind!=coop_world::NativeDogReferenceKind::SmartTerrain || !loaded_registry ||
            !loaded_bindings.dormant_map_entity(scope,life,candidate,expected) || coop_world_object_life(candidate)!=expected)return false;
    }
    auto* target=loaded_registry->object(candidate,true);
    if(!target || target->ID_Parent!=65535 || !smart_cast<CSE_ALifeSpaceRestrictor*>(target))return false;
    if(kind==coop_world::NativeDogReferenceKind::SmartTerrain && !target->cast_smart_zone())return false;
    local=candidate;
    return true;
}

bool dog_navigation_matches(const CSE_ALifeMonsterBase& dog,const coop_world::DogNavigation& expected)
{
    return dog.m_smart_terrain_id==expected.terrain &&
        std::equal(expected.out.begin(),expected.out.end(),dog.m_dynamic_out_restrictions.begin(),dog.m_dynamic_out_restrictions.end()) &&
        std::equal(expected.in.begin(),expected.in.end(),dog.m_dynamic_in_restrictions.begin(),dog.m_dynamic_in_restrictions.end());
}
bool dog_restrictions_fit(const CSE_ALifeMonsterAbstract& dog)
{
    auto& manager=Level().space_restriction_manager();
    const auto check=[](coop_world::DogRestrictionNames& names,const shared_str& base,
        const xr_vector<u16>& dynamic,const shared_str& defaults) {
        if(!names.append(base.c_str()))return false;
        for(const auto id:dynamic) {
            auto* target=loaded_registry->object(id,true);
            if(!target || !names.append(target->name_replace()))return false;
        }
        return names.append(defaults.c_str());
    };
    coop_world::DogRestrictionNames out,in;
    return check(out,dog.m_out_space_restrictors,dog.m_dynamic_out_restrictions,manager.default_out_restrictions()) &&
        check(in,dog.m_in_space_restrictors,dog.m_dynamic_in_restrictions,manager.default_in_restrictions()) &&
        out.bytes+1+in.bytes<sizeof(string4096);
}
}
static bool coop_world_storage(CGameObject* object)
{
    return object && !object->getDestroy() && !smart_cast<CActor*>(object) &&
        (smart_cast<CInventoryOwner*>(object) || smart_cast<CInventoryBox*>(object));
}
bool coop_world_prepare_mirror_root(const coop_world::Scope& scope,const coop_world::SelectedSpawnBundle& bundle,
    u16 host_parent,CSE_ALifeDynamicObject*& out,CSE_ALifeDynamicObject* existing)
{
    const auto reject=[&](const char* stage){Msg("! coop native_import rejected stage=%s life=%u host_id=%u bytes=%u",stage,bundle.descriptor.state.life,unsigned(bundle.descriptor.host_id),unsigned(bundle.native.size()));FlushLog();return false;};
    if(!loaded_registry || !loaded_bindings.complete() || !(scope==loaded_bindings.scope()) ||
        offline_gate.allowed(loaded_registry) || !materialization_sealed || !g_pGameLevel || !Level().Server ||
        (bundle.descriptor.state.section!=1 && bundle.descriptor.state.section!=2))return reject("context");
    const u32 parent_life=bundle.descriptor.state.parent_life;
    u16 local_parent=65535;
    if(parent_life) {
        if(bundle.descriptor.state.section!=2 || !coop_world_resolve(scope,parent_life,local_parent))return reject("owner_binding");
        auto* owner=smart_cast<CGameObject*>(Level().Objects.net_Find(local_parent));
        auto* server_owner=loaded_registry->object(local_parent,true);
        if(!coop_world_storage(owner) ||
            !server_owner || !server_owner->m_bOnline || server_owner->ID_Parent!=65535 ||
            Level().Server->ID_to_entity(local_parent)!=server_owner)return reject("owner_runtime");
    }
    const bool dog=bundle.descriptor.state.section==1;
    const bool corpse=dog && bundle.descriptor.state.dead;
    if(corpse) {
        size_t end=0;
        if(!coop_world::inspect_native_bones(bundle.corpse_bones,0,bundle.corpse_bones.size(),end) ||
            end!=bundle.corpse_bones.size())return reject("corpse_wire");
    }
    coop_world::NativeSpawnIdentity identity;
    if(!coop_world::inspect_native_spawn(bundle,M_SPAWN,SPAWN_VERSION,host_parent,identity))return reject("wire_header");
    if(dog) {
        if(!coop_world::validate_native_dog_state(bundle.native,identity.state_offset+2,identity.state_end,identity.script_version) ||
            ((identity.flags&M_SPAWN_UPDATE)?!coop_world::validate_native_dog_update(bundle.native,identity.state_end):identity.state_end!=bundle.native.size()))return reject("dog_wire");
    } else if(!coop_world::validate_native_item_state(bundle.native,identity.state_offset+2,identity.state_end) ||
        ((identity.flags&M_SPAWN_UPDATE)?!coop_world::validate_native_item_update(bundle.native,identity.state_end):identity.state_end!=bundle.native.size()))return reject("wire_validation");
    u16 id=65535;
    if(existing) {
        u32 saved_life=0;
        const bool dormant=loaded_bindings.dormant_map_entity(scope,bundle.descriptor.state.life,id,saved_life);
        if(parent_life || (dormant?coop_world_object_life(id)!=saved_life:!coop_world_resolve(scope,bundle.descriptor.state.life,id)) || id!=existing->ID ||
            existing!=loaded_registry->object(id,true) || existing->m_bOnline || existing->ID_Parent!=65535 ||
            !existing->children.empty() || !existing->m_bALifeControl || Level().Objects.net_Find(id) ||
            (dog?!smart_cast<CSE_ALifeMonsterBase*>(existing):!smart_cast<CSE_ALifeItem*>(existing)) || !*existing->s_name ||
            xr_strcmp(*existing->s_name,bundle.descriptor.section_name()))return reject("offline_identity");
        const auto* bound=loaded_bindings.section_for_life(scope,id,bundle.descriptor.state.life);
        if(!bound || xr_strcmp(bound,*existing->s_name))return reject("offline_binding");
    } else if(!Level().Server->CoopIDs().TryGenerateWhere(id,[](u16 candidate){return !loaded_bindings.contains_local(candidate);}))return reject("allocate_id");
    // Keep ownership local until all native readback and registration preflight pass.
    struct Temporary {
        xrServer* server;u16 id;CSE_ALifeDynamicObject* item=nullptr;
        ~Temporary(){xr_delete(item);if(id!=65535)server->FreeID(id,0);}
    } temporary{Level().Server,existing?u16(65535):id};
    std::vector<uint8_t> bytes;
    if(!coop_world::remap_native_spawn(bundle,M_SPAWN,SPAWN_VERSION,host_parent,id,
        [&](uint32_t life,uint16_t& owner){owner=local_parent;return life==parent_life && owner!=65535;},[&](uint16_t local){
            if(existing) return local==existing->ID && (!Level().Server->ID_to_entity(local) || Level().Server->ID_to_entity(local)==existing);
            return !loaded_registry->object(local,true) &&
            !Level().Objects.net_Find(local) && !Level().Server->ID_to_entity(local);},bytes))return reject("remap");
    // Exact native item class; avoid Lua factory constructors and registration
    // callbacks while preparing a mirror. Native server class id comes from config.
    coop_world::DogNavigation navigation;
    if(dog) {
        std::vector<uint8_t> native;size_t native_end=0;
        const auto resolve=[&](uint32_t life,coop_world::NativeDogReferenceKind kind,u16& local){
            return resolve_dog_navigation(scope,life,kind,local);
        };
        if(!coop_world::prepare_native_dog(bytes,identity,bundle.descriptor.host_id,id,bundle.navigation_lives,
            resolve,navigation,native,native_end,corpse))return reject("dog_references_or_bones");
        bytes=std::move(native);identity.state_end=native_end;
        temporary.item=xr_new<CSE_ALifeMonsterBase>(bundle.descriptor.section_name());
    } else temporary.item=xr_new<CSE_ALifeItem>(bundle.descriptor.section_name());
    temporary.item->init();
    // NET_Packet's constructor does not initialize B.count. This is a complete
    // validated packet, not an append to an existing message.
    NET_Packet packet;packet.construct(bytes.data(),unsigned(bytes.size()));packet.r_pos=0;
    const bool decoded=temporary.item->Spawn_Read(packet)!=FALSE;
    Msg("* coop native_import read life=%u local=%u ok=%u pos=%u state_end=%u total=%u flags=%u",
        bundle.descriptor.state.life,unsigned(id),decoded?1u:0u,unsigned(packet.r_pos),unsigned(identity.state_end),unsigned(packet.B.count),unsigned(identity.flags));FlushLog();
    if(!decoded || packet.r_pos!=identity.state_end)return reject("spawn_read");
    if(identity.flags&M_SPAWN_UPDATE)temporary.item->UPDATE_Read(packet);
    auto* item=temporary.item;
    if(packet.r_pos!=packet.B.count || !*item->s_name || xr_strcmp(*item->s_name,bundle.descriptor.section_name()) ||
        item->ID!=id || item->ID_Parent!=local_parent ||
        item->m_tGraphID!=bundle.descriptor.state.graph || item->m_tNodeID!=bundle.descriptor.state.node)return reject("readback");
    if(dog) {
        auto* creature=smart_cast<CSE_ALifeMonsterBase*>(item);
        if(!creature || !std::isfinite(creature->get_health()))return reject("dog_health");
        if(corpse) {
            // A-Life's last UPDATE may predate the runtime death. Choose corpse
            // physics before net_Spawn using the completed host observation.
            creature->set_health(bundle.descriptor.state.health);
            creature->m_game_death_time=bundle.descriptor.state.game_death;
        } else if(creature->get_health()<=0)return reject("dog_health");
        if(!dog_navigation_matches(*creature,navigation))return reject("dog_navigation_readback");
        if(!dog_restrictions_fit(*creature))return reject("dog_restriction_names");
        if(!bundle.navigation_lives.empty())Msg("* coop dog navigation verified life=%u terrain=%u restrictions=%u/%u",
            bundle.descriptor.state.life,unsigned(navigation.terrain),unsigned(navigation.out.size()),unsigned(navigation.in.size()));
    } else {
        auto* inventory=smart_cast<CSE_ALifeItem*>(item);
        if(!inventory || !std::isfinite(inventory->m_fCondition) || inventory->m_fCondition<0 || inventory->m_fCondition>1)return reject("item_condition");
    }
    item->m_bOnline=true;item->m_bALifeControl=true;
    if(!existing && !coop_world_bind_mirror_root(*loaded_registry,item,scope,bundle.descriptor.state.life,parent_life,false))return reject("binding_preflight");
    out=item;temporary.item=nullptr;temporary.id=65535;return true;
}
// Registry maintenance can finish after a parked squad leaves the playable map.
static bool resolve_registered_mirror(const coop_world::Scope& scope,u32 host_life,u16& local)
{
    return ai().get_alife() && loaded_registry==&ai().alife().objects() &&
        loaded_bindings.resolve(scope,host_life,[](u16 id,u32& life){return loaded_registry->coop_life_id(id,life);},local);
}
bool coop_world_resolve(const coop_world::Scope& scope, u32 host_life, u16& local)
{
    uint16_t candidate=65535;
    if(!resolve_registered_mirror(scope,host_life,candidate))return false;
    // Never resolve a common key into the actor or an item now owned by the actor.
    auto* object = loaded_registry->object(candidate,true);
    std::set<uint16_t> visited;
    while (object) {
        if (!visited.insert(object->ID).second || smart_cast<CSE_ALifeCreatureActor*>(object)) return false;
        if (object->ID_Parent == 65535) break;
        object = loaded_registry->object(object->ID_Parent,true);
    }
    if (!object) return false;
    const auto* actor = ai().alife().graph().actor();
    if (!actor || !ai().game_graph().valid_vertex_id(actor->m_tGraphID) ||
        !ai().game_graph().valid_vertex_id(object->m_tGraphID) ||
        ai().game_graph().vertex(actor->m_tGraphID)->level_id() !=
        ai().game_graph().vertex(object->m_tGraphID)->level_id()) return false;
    local = candidate; return true;
}
bool coop_world_external_terrain(const coop_world::SelectedSpawnBundle& bundle,uint16_t id)
{
    using namespace coop_world;
    NativeSpawnIdentity identity;NativeDogLayout layout;
    if(id==65535 || bundle.descriptor.state.section!=1 || !inspect_native_spawn(bundle,M_SPAWN,SPAWN_VERSION,65535,identity) ||
        !validate_native_dog_state(bundle.native,identity.state_offset+2,identity.state_end,identity.script_version,nullptr,&layout))return false;
    bool terrain=false;
    for(const auto& ref:layout.references) {
        if(!dog_navigation_reference(ref.kind) || coop_world_wire::get(bundle.native.data()+ref.offset,2)!=id)continue;
        if(ref.kind!=NativeDogReferenceKind::SmartTerrain)return false;
        terrain=true;
    }
    return terrain;
}
bool coop_world_is_bound_mirror_entity(const CSE_Abstract* object)
{
    return object && loaded_registry && loaded_registry->object(object->ID,true)==object &&
        coop_world_is_mirror_object(object->ID);
}
u32 coop_world_tracked_medkit_life(u16 id)
{
    if(!journal_registry || !parent_queue.active() || !g_pGameLevel || id==65535)return 0;
    const auto* item=journal_registry->object(id,true);
    u32 life=0,parent=0;
    if(!item || !item->m_bOnline || !coop_world::shared_consumable(*item->s_name) ||
        !journal_registry->coop_life_id(id,life) || !parent_queue.committed_parent(life,parent))return 0;
    return life;
}
u32 coop_world_object_life(u16 id)
{
    if(!ai().get_alife()||id==65535)return 0;
    const auto& registry=ai().alife().objects();u32 life=0;
    if(!registry.object(id,true)||!registry.coop_life_id(id,life))return 0;
    return life;
}
static bool coop_world_verify_dog_navigation(const coop_world::Scope&,const coop_world::SelectedSpawnBundle&);
static bool coop_world_place_spawned_item(const coop_world::Scope&,const coop_world::SelectedState&);
bool coop_world_navigation_valid(uint32_t graph,uint32_t node);
// Keep the registered A-Life object and its local lifetime. The validated
// native image supplies current runtime spawn data without replacing pointers
// held by a squad, script, or the offline graph.
static bool coop_activate_existing(const coop_world::Scope& scope,u32 life,CSE_ALifeDynamicObject* existing,CSE_ALifeDynamicObject* image)
{
    auto* current=existing;auto* incoming=image;
    if(!current || !incoming || !coop_world_navigation_valid(incoming->m_tGraphID,incoming->m_tNodeID) ||
        !ai().game_graph().valid_vertex_id(current->m_tGraphID))return false;
    auto& sim=const_cast<CALifeSimulator&>(ai().alife());
    auto& graph=sim.graph();
    const auto& point=graph.objects()[current->m_tGraphID].objects().objects();
    const auto found=point.find(current->ID);
    auto* indexed=graph.level().object(current->ID,true);
    if((found!=point.end() && found->second!=current) || (indexed && indexed!=current))return false;
    const u32 local_life=coop_world_object_life(current->ID);
    if(auto* creature=smart_cast<CSE_ALifeMonsterBase*>(current)) {
        auto* source=smart_cast<CSE_ALifeMonsterBase*>(incoming);
        if(!source || (!loaded_bindings.set_creature_online(scope,current->ID,life,local_life,true) &&
            !loaded_bindings.arrive_mutant(scope,current->ID,life,local_life,*current->s_name)))return false;
        creature->m_smart_terrain_id=source->m_smart_terrain_id;
        creature->m_dynamic_in_restrictions=source->m_dynamic_in_restrictions;
        creature->m_dynamic_out_restrictions=source->m_dynamic_out_restrictions;
        creature->m_in_space_restrictors=source->m_in_space_restrictors;
        creature->m_out_space_restrictors=source->m_out_space_restrictors;
        creature->set_health(source->get_health());creature->m_game_death_time=source->m_game_death_time;
    } else {
        auto* item=smart_cast<CSE_ALifeItem*>(current);auto* source=smart_cast<CSE_ALifeItem*>(incoming);
        if(!item || !source || !coop_world::shared_consumable(*item->s_name) ||
            (!loaded_bindings.set_ground_inventory_online(scope,item->ID,life,local_life,true) &&
             !loaded_bindings.arrive_ground_item(scope,item->ID,life,local_life,*item->s_name)))return false;
        item->m_fCondition=source->m_fCondition;
    }
    if(found!=point.end())graph.remove(current,current->m_tGraphID,false);
    sim.scheduled().remove(current,true);
    current->m_bOnline=true;
    current->m_tGraphID=incoming->m_tGraphID;current->m_tNodeID=incoming->m_tNodeID;
    current->o_Position=incoming->o_Position;current->o_Angle=incoming->o_Angle;
    if(!indexed)graph.level().add(current);
    return Level().Server->ID_to_entity(current->ID)==current || Level().Server->InsertBoundMirrorEntity(current);
}
bool coop_world_materialize_mirror_root(const coop_world_wire::SnapshotCheckpoint& checkpoint,
    const coop_world::SelectedSpawnBundle& bundle,u16 host_parent,bool activate)
{
    const auto reject=[&](const char* stage){Msg("! coop materialize rejected stage=%s life=%u",stage,bundle.descriptor.state.life);FlushLog();return false;};
    if(!checkpoint.valid())return false;
    u16 bound_id=65535;
    CSE_ALifeDynamicObject* existing=nullptr;
    if(activate) {
        u32 expected=0;
        if(!loaded_registry || (!coop_world_resolve(checkpoint.scope,bundle.descriptor.state.life,bound_id) &&
            (!loaded_bindings.dormant_map_entity(checkpoint.scope,bundle.descriptor.state.life,bound_id,expected) ||
             coop_world_object_life(bound_id)!=expected)) || !(existing=loaded_registry->object(bound_id,true)))return reject("offline_life");
    }
    CSE_ALifeDynamicObject* object=nullptr;
    if(!coop_world_prepare_mirror_root(checkpoint.scope,bundle,host_parent,object,existing))return false;
    auto* visual=object->visual();
    if(!visual || !visual->get_visual() || !*visual->get_visual() || !Render->models_Exists(visual->get_visual())) {
        if(!existing)Level().Server->FreeID(object->ID,0);
        xr_delete(object);return reject("visual");
    }
    if(existing) {
        if(!coop_activate_existing(checkpoint.scope,bundle.descriptor.state.life,existing,object)) {
            xr_delete(object);return reject("activate_existing");
        }
    } else if(!const_cast<CALifeSimulator&>(ai().alife()).register_mirror_root(object,checkpoint.scope,bundle.descriptor.state.life,bundle.descriptor.state.parent_life)) {
        Level().Server->FreeID(object->ID,0);xr_delete(object);return reject("registration");
    }
    // From here the mirror registry owns the object; failure unloads the world.
    // Direct insertion retains the allocated ID instead of free/reacquire.
    if(!existing && !Level().Server->InsertBoundMirrorEntity(object))return reject("server_insert");
    const u16 local_id=object->ID;
    const auto& state=bundle.descriptor.state;
    Level().g_sv_Spawn(object,!state.parent_life);
    if(existing) {xr_delete(object);object=existing;}
    if(!loaded_registry || !(loaded_bindings.scope()==checkpoint.scope) || loaded_registry->object(local_id,true)!=object)return reject("post_spawn_identity");
    auto* runtime=smart_cast<CGameObject*>(Level().Objects.net_Find(local_id));
    if(!runtime || runtime->getDestroy() || !coop_world_is_bound_mirror_entity(object))return reject("runtime");
    if(state.parent_life) {
        if(!coop_world_place_spawned_item(checkpoint.scope,state))return reject("initial_inventory");
        Msg("* coop attached medkit life=%u local=%u owner_life=%u local_owner=%u verified=1",
            state.life,unsigned(local_id),state.parent_life,unsigned(object->ID_Parent));
    }
    if(bundle.descriptor.state.section==1 && !coop_world_verify_dog_navigation(checkpoint.scope,bundle))
        return reject("post_spawn_navigation");
    if(bundle.descriptor.state.dead) {
        auto* dog=runtime->cast_entity_alive();
        auto* body=runtime->cast_physics_shell_holder();
        if(!dog || !dog->AlreadyDie() || dog->g_Alive() || !body ||
            !restore_corpse_bones(*body,bundle))return reject("corpse_physics");
    }
    coop_world::SelectedBaseline baseline;baseline.checkpoint=checkpoint;baseline.rows={bundle.descriptor.state};
    std::vector<uint8_t> bytes;
    if(!coop_world::encode_selected_baseline(baseline,bytes) ||
        !coop_world_apply_loaded_scalars(checkpoint.scope,bytes,true) ||
        !coop_world_apply_loaded_poses(checkpoint.scope,bytes,true) ||
        !coop_world_apply_loaded_scalars(checkpoint.scope,bytes,false) ||
        !coop_world_apply_loaded_poses(checkpoint.scope,bytes,false))return reject("initial_state");
    if (state.parent_life) {
        if (runtime->H_Parent()) coop_refresh_loot(runtime->H_Parent()->ID());
    }
    Msg("* coop mirror root materialized life=%u local=%u verified=1",bundle.descriptor.state.life,unsigned(object->ID));
    FlushLog();return true;
}
// Resolve the host life through the loaded binding, never treat it as a local life.
bool coop_world_read_loaded_state(const coop_world::Scope& scope,
    const coop_world::SelectedState& expected,coop_world::SelectedState& state)
{
    u16 local=65535,parent=65535;
    if (!loaded_registry || !g_pGameLevel || !coop_world_resolve(scope,expected.life,local)) return false;
    if (expected.parent_life && !coop_world_resolve(scope,expected.parent_life,parent)) return false;
    const auto* server=loaded_registry->object(local,true);
    const char* section=loaded_bindings.section_for_life(scope,local,expected.life);
    if (!section || coop_world::selected_kind(section)!=expected.section || !server || !server->m_bOnline || server->ID_Parent!=parent ||
        !*server->s_name || std::strcmp(*server->s_name,section)) return false;
    auto* object=smart_cast<CGameObject*>(Level().Objects.net_Find(local));
    if (!object || object->getDestroy() || !*object->cNameSect() || std::strcmp(*object->cNameSect(),section)) return false;
    coop_world::SelectedState result;
    result.life=expected.life;result.parent_life=expected.parent_life;result.section=expected.section;
    result.graph=server->m_tGraphID;result.node=server->m_tNodeID;
    if (!expected.parent_life) {
        const auto& m=object->XFORM();
        result.pose={{m.i.x,m.i.y,m.i.z,m.j.x,m.j.y,m.j.z,m.k.x,m.k.y,m.k.z,m.c.x,m.c.y,m.c.z}};
    }
    if (expected.section==1) {
        auto* creature=object->cast_entity_alive();if (!creature) return false;
        result.health=creature->GetfHealth();result.dead=creature->AlreadyDie()?1:0;
        result.level_death=creature->GetLevelDeathTime();result.game_death=creature->GetGameDeathTime();
    } else {
        auto* item=object->cast_inventory_item();
        auto* edible=item?item->cast_eatable_item():nullptr;if (!edible) return false;
        result.condition=item->GetCondition();result.uses=edible->GetRemainingUses();result.max_uses=edible->GetMaxUses();
    }
    if(result.section==1 && result.dead && !coop_world::canonical_ragdoll_pose(result.pose))return false;
    state=result;return true; // Invalid numeric values must appear in diagnostics too.
}
void coop_world_compare_loaded(const coop_world::Scope& scope,const std::vector<uint8_t>& bytes)
{
    coop_world::SelectedBaseline baseline;
    if (!coop_world::decode_selected_baseline(bytes.data(),bytes.size(),baseline) || !(baseline.checkpoint.scope==scope)) {
        Msg("! coop load_compare invalid_baseline=1 applied=0");return;
    }
    unsigned read=0,unresolved=0,different=0,mask=0,examples=0;
    unsigned counts[10]={};
    for (const auto& expected:baseline.rows) {
        coop_world::SelectedState actual;
        if (!coop_world_read_loaded_state(scope,expected,actual)) { ++unresolved;continue; }
        ++read;
        const unsigned diff=coop_world::compare_loaded_state(expected,actual);
        mask|=diff;
        for (unsigned bit=0;bit<10;++bit) if (diff&(1u<<bit)) ++counts[bit];
        if (!diff) continue;
        ++different;
        if (examples++<4) {
            Msg("* coop load_compare row life=%u section=%u mask=%u health=%f/%f condition=%f/%f uses=%u/%u max=%u/%u",
                expected.life,unsigned(expected.section),diff,expected.health,actual.health,expected.condition,actual.condition,
                unsigned(expected.uses),unsigned(actual.uses),unsigned(expected.max_uses),unsigned(actual.max_uses));
        }
    }
    Msg("* coop load_compare snapshot=%llu rows=%u read=%u unresolved=%u different=%u mask=%u applied=0 phase=before_character",
        (unsigned long long)baseline.checkpoint.snapshot_id,unsigned(baseline.rows.size()),read,unresolved,different,mask);
    Msg("* coop load_compare fields identity=%u navigation=%u pose=%u health=%u death=%u local_clock=%u game_clock=%u uses=%u condition=%u invalid=%u",
        counts[0],counts[1],counts[2],counts[3],counts[4],counts[5],counts[6],counts[7],counts[8],counts[9]);
    FlushLog();
}
// Only this translation unit can use the friend writer. No callbacks, journal
// entries, runtime spawn or general-purpose disabling of mirror guards.
struct CoopInitialScalarAccess {
    static void restore(CEatableItem& item,const coop_world::SelectedState& state) {
        item.m_iRemainingUses=state.uses;
        item.m_fCondition=state.condition;
    }
};
bool coop_world_navigation_valid(uint32_t graph,uint32_t node)
{
    const auto* actor=ai().alife().graph().actor();
    return actor && graph<=65535 && ai().game_graph().valid_vertex_id(actor->m_tGraphID) &&
        ai().game_graph().valid_vertex_id(GameGraph::_GRAPH_ID(graph)) && ai().level_graph().valid_vertex_id(node) &&
        ai().game_graph().vertex(actor->m_tGraphID)->level_id()==ai().game_graph().vertex(GameGraph::_GRAPH_ID(graph))->level_id();
}
// Native attached-item materialization can inherit owner navigation. Restore
// only that recognized normalization, never accept arbitrary navigation drift.
bool coop_world_restore_attached_navigation(const coop_world::Scope& scope,const coop_world::SelectedState& expected,bool preflight)
{
    if(expected.section!=2 || !expected.parent_life)return true;
    coop_world::SelectedState actual;
    if(!coop_world_read_loaded_state(scope,expected,actual))return false;
    if(expected.graph==actual.graph && expected.node==actual.node)return true;
    u16 local=65535,parent=65535;
    if(!coop_world_resolve(scope,expected.life,local) || !coop_world_resolve(scope,expected.parent_life,parent))return false;
    auto* server=loaded_registry->object(local,true);const auto* owner=loaded_registry->object(parent,true);
    auto* object=smart_cast<CGameObject*>(Level().Objects.net_Find(local));
    if(!server || !owner || !object || !coop_world_is_mirror_object(local) ||
        (actual.graph!=expected.graph && actual.graph!=owner->m_tGraphID) ||
        (actual.node!=expected.node && actual.node!=owner->m_tNodeID) ||
        !coop_world_navigation_valid(expected.graph,expected.node))return false;
    if(preflight)return true;
    server->m_tGraphID=GameGraph::_GRAPH_ID(expected.graph);server->m_tNodeID=expected.node;
    object->ai_location().game_vertex(GameGraph::_GRAPH_ID(expected.graph));object->ai_location().level_vertex(expected.node);
    if(object->ai_location().game_vertex_id()!=expected.graph || object->ai_location().level_vertex_id()!=expected.node)return false;
    Msg("* coop attached_navigation restored life=%u graph=%u/%u node=%u/%u",expected.life,actual.graph,expected.graph,actual.node,expected.node);
    return true;
}
bool coop_world_apply_loaded_scalars(const coop_world::Scope& scope,const std::vector<uint8_t>& bytes,bool preflight_only,bool report)
{
    if (!offline_gate.active() || !materialization_sealed || !loaded_registry || !g_pGameLevel) return false;
    coop_world::SelectedBaseline baseline;
    coop_world::InitialScalarPlan plan;
    if (!coop_world::decode_selected_baseline(bytes.data(),bytes.size(),baseline) ||
        !coop_world::prepare_initial_scalars(baseline,scope,[&](const coop_world::SelectedState& expected,coop_world::SelectedState& actual) {
            return coop_world_read_loaded_state(scope,expected,actual);
        },plan,true)) {
        Msg("! coop initial_scalars preflight=0 applied=0");return false;
    }
    struct Target { CEntityAlive* creature;CEatableItem* edible;CSE_ALifeCreatureAbstract* server_creature;CSE_ALifeInventoryItem* server_item; };
    std::vector<Target> targets;
    // Resolve every write target before the first mutation; boot runs synchronously.
    for (const auto& expected:plan.expected) {
        u16 local=65535;
        if (!coop_world_resolve(scope,expected.life,local)) return false;
        auto* server=loaded_registry->object(local,true);
        auto* object=smart_cast<CGameObject*>(Level().Objects.net_Find(local));
        if (!server || !object || !coop_world_is_mirror_object(local)) return false;
        Target target={};
        if (expected.section==1) {
            target.creature=object->cast_entity_alive();
            target.server_creature=smart_cast<CSE_ALifeCreatureAbstract*>(server);
            if (!target.creature || !target.server_creature ||
                (expected.health>0 && target.server_creature->get_killer_id()!=u16(-1))) return false;
        } else {
            auto* item=object->cast_inventory_item();
            target.edible=item?item->cast_eatable_item():nullptr;
            target.server_item=smart_cast<CSE_ALifeInventoryItem*>(server);
            if (!target.edible || !target.server_item) return false;
        }
        if(!coop_world_restore_attached_navigation(scope,expected,true))return false;
        targets.push_back(target);
    }
    if (preflight_only) return true;
    unsigned restored_items=0,restored_dead=0,restored_health=0;
    for (size_t n=0;n<targets.size();++n) {
        const auto& expected=plan.expected[n];const auto& target=targets[n];
        if(!coop_world_restore_attached_navigation(scope,expected,false))return false;
        if (target.edible) {
            CoopInitialScalarAccess::restore(*target.edible,expected);
            target.server_item->m_fCondition=expected.condition;
            ++restored_items;
        } else {
            if (target.creature->GetfHealth()!=expected.health || target.server_creature->get_health()!=expected.health) ++restored_health;
            // Same lifecycle only: plain health assignment, never Hit/KillEntity/Die.
            target.creature->SetfHealth(expected.health);
            target.server_creature->set_health(expected.health);
            if (expected.dead) {
                target.creature->m_game_death_time=expected.game_death;
                target.server_creature->m_game_death_time=expected.game_death;
                ++restored_dead;
            }
        }
    }
    for (const auto& expected:plan.expected) {
        coop_world::SelectedState actual;
        if (!coop_world_read_loaded_state(scope,expected,actual) || !coop_world::initial_scalars_match(expected,actual)) {
            Msg("! coop initial_scalars verify=0 life=%u applied=0",expected.life);return false;
        }
    }
    if(report) {
        Msg("* coop initial_scalars preflight=1 verified=1 rows=%u items=%u dead=%u health_restored=%u scalar_applied=1 full_applied=0 pose=deferred local_clock=preserved",
        unsigned(plan.expected.size()),restored_items,restored_dead,restored_health);
        FlushLog();
    }
    return true;
}
namespace {
Fmatrix coop_pose_matrix(const coop_world::SelectedState& state)
{
    Fmatrix result;result.identity();const auto& p=state.pose;
    result.i.set(p[0],p[1],p[2]);result.j.set(p[3],p[4],p[5]);result.k.set(p[6],p[7],p[8]);result.c.set(p[9],p[10],p[11]);return result;
}

}
bool coop_world_apply_loaded_poses(const coop_world::Scope& scope,const std::vector<uint8_t>& bytes,bool preflight_only,bool report)
{
    const auto reject=[](const char* reason,u32 life=0) { Msg("! coop initial_poses rejected reason=%s life=%u",reason,life);FlushLog();return false; };
    if (!offline_gate.active() || !materialization_sealed || !loaded_registry || !g_pGameLevel) return reject("phase");
    coop_world::SelectedBaseline baseline;
    coop_world::InitialScalarPlan plan;
    if (!coop_world::decode_selected_baseline(bytes.data(),bytes.size(),baseline) ||
        !coop_world::prepare_initial_scalars(baseline,scope,[&](const coop_world::SelectedState& expected,coop_world::SelectedState& actual) {
            return coop_world_read_loaded_state(scope,expected,actual) && (preflight_only || coop_world::initial_scalars_match(expected,actual));
        },plan)) return reject("scalar_preflight");
    struct Target { uint32_t life;CGameObject* object;CSE_ALifeDynamicObject* server;CPhysicsShell* shell;CPHMovementControl* movement;Fmatrix pose;bool ragdoll;CPoltergeist* flying; };
    std::vector<Target> targets;
    // Prepare all root targets before moving any body. Attached items keep their parent's transform.
    for (const auto& expected:plan.expected) {
        if (expected.parent_life) continue;
        // This mirror already dropped the body. Do not drag that shell to the host root.
        if (expected.section==1 && expected.dead && local_mutant_ragdoll.count(expected.life)) continue;
        if (!coop_world::initial_pose_rigid(expected.pose)) return reject("matrix",expected.life);
        u16 local=65535;if (!coop_world_resolve(scope,expected.life,local)) return reject("binding",expected.life);
        Target target={};target.life=expected.life;target.pose=coop_pose_matrix(expected);target.ragdoll=expected.section==1&&expected.dead;
        if (!ph_boundaries().contains(target.pose.c)) return reject("bounds",expected.life);
        target.server=loaded_registry->object(local,true);
        target.object=smart_cast<CGameObject*>(Level().Objects.net_Find(local));
        if (!target.server || !target.object || !coop_world_is_mirror_object(local)) return reject("mirror",expected.life);
        auto* holder=target.object->cast_physics_shell_holder();if (!holder) return reject("holder",expected.life);
        target.shell=holder->PPhysicsShell();
        if (expected.section==1 && !expected.dead) {
            auto* support=holder->character_physics_support();
            target.movement=support?support->movement():nullptr;
            if(!target.movement || target.shell)return reject("character",expected.life);
            if(!target.movement->CharacterExist()) {
                target.flying=smart_cast<CPoltergeist*>(target.object);
                if(!target.flying || !target.flying->is_hidden())return reject("character",expected.life);
            }
        } else {
            // A missing/deferred shell is not proof that writing XFORM is sufficient.
            if (!target.shell || !target.shell->isActive() || !target.shell->get_ElementsNumber()) return reject("shell",expected.life);
            Fmatrix current;target.shell->GetGlobalTransformDynamic(&current);
            auto current_pose=coop_pose_array(current);
            if (!(target.ragdoll?coop_world::canonical_ragdoll_pose(current_pose):coop_world::initial_pose_rigid(current_pose))) return reject("shell_matrix",expected.life);
        }
        targets.push_back(target);
    }
    if (preflight_only) return true;
    unsigned characters=0,shells=0;
    for (auto& target:targets) {
        if(target.flying)target.flying->m_current_position=target.pose.c;
        else if (target.movement) {
            target.movement->SetPosition(target.pose.c);
            target.movement->SetVelocity(0,0,0);++characters;
        } else {
            if(target.ragdoll) {
                Fmatrix current;target.shell->GetGlobalTransformDynamic(&current);
                coop_world::SelectedState rigid;rigid.pose=coop_pose_array(current);
                if(!coop_world::canonical_ragdoll_pose(rigid.pose))return reject("shell_rigid");
                Fmatrix inverse,delta;inverse.invert(coop_pose_matrix(rigid));delta.mul(target.pose,inverse);
                target.shell->TransformPosition(delta,mh_clear);
            } else target.shell->SetGlTransformDynamic(target.pose);
            ++shells;
        }
        target.object->XFORM().set(target.pose);
        target.server->o_Position=target.pose.c;
        target.pose.getXYZ(target.server->o_Angle);
    }
    for (auto& target:targets) {
        if (!coop_world::initial_pose_matches(coop_pose_array(target.pose),coop_pose_array(target.object->XFORM()))) return reject("verify_runtime");
        if(target.flying) {
            if(!target.flying->m_current_position.similar(target.pose.c,.002f))return reject("verify_flying",target.life);
        } else if (target.movement) {
            Fvector actual;target.movement->GetPosition(actual);
            if (!actual.similar(target.pose.c,.002f)) return reject("verify_character");
        } else {
            Fmatrix actual;target.shell->GetGlobalTransformDynamic(&actual);
            auto actual_pose=coop_pose_array(actual);
            if(target.ragdoll && !coop_world::canonical_ragdoll_pose(actual_pose))return reject("verify_shell_rigid");
            if (!coop_world::initial_pose_matches(coop_pose_array(target.pose),actual_pose)) {
                const auto wanted=coop_pose_array(target.pose),observed=coop_pose_array(actual);
                float rotation_error=0,position_error=0;
                for(unsigned n=0;n<12;++n) {
                    const float delta=std::fabs(wanted[n]-observed[n]);
                    if(n<9)rotation_error=(std::max)(rotation_error,delta);else position_error=(std::max)(position_error,delta);
                }
                Msg("! coop pose_readback life=%u rotation_error=%.9g position_error=%.9g rigid=%u/%u elements=%u",
                    target.life,rotation_error,position_error,coop_world::initial_pose_rigid(wanted)?1u:0u,
                    coop_world::initial_pose_rigid(observed)?1u:0u,unsigned(target.shell->get_ElementsNumber()));
                Msg("! coop pose_expected i=%.9g,%.9g,%.9g j=%.9g,%.9g,%.9g k=%.9g,%.9g,%.9g c=%.9g,%.9g,%.9g",
                    wanted[0],wanted[1],wanted[2],wanted[3],wanted[4],wanted[5],wanted[6],wanted[7],wanted[8],wanted[9],wanted[10],wanted[11]);
                Msg("! coop pose_observed i=%.9g,%.9g,%.9g j=%.9g,%.9g,%.9g k=%.9g,%.9g,%.9g c=%.9g,%.9g,%.9g",
                    observed[0],observed[1],observed[2],observed[3],observed[4],observed[5],observed[6],observed[7],observed[8],observed[9],observed[10],observed[11]);
                return reject("verify_shell",target.life);
            }
        }
    }
    if(report) {
        Msg("* coop initial_poses verified=1 roots=%u characters=%u shells=%u root_applied=1 full_applied=0 ragdoll=native",
        unsigned(targets.size()),characters,shells);
        FlushLog();
    }
    return true;
}
// Online A-Life indexes ground items in the level registry, attached items in the owner's children.
static bool coop_world_sync_item_level(CSE_ALifeDynamicObject* item,u16 parent)
{
    auto& level=const_cast<CALifeSimulator&>(ai().alife()).graph().level();
    const auto* indexed=level.object(item->ID,true);
    if(indexed && indexed!=item)return false;
    if(parent==65535 && !indexed)level.add(item);
    if(parent!=65535 && indexed)level.remove(item,false);
    return level.object(item->ID,true)==(parent==65535?item:nullptr);
}
static bool coop_world_in_ruck(const CInventory& inv,const CInventoryItem* item,const CSE_ALifeDynamicObject* owner,u16 id)
{
    for(u16 slot=inv.FirstSlot();slot<=inv.LastSlot();++slot)
        if(inv.ItemFromSlot(slot)==item)return false;
    return item->m_pInventory==&inv && item->m_ItemCurrPlace.type==eItemPlaceRuck &&
        std::count(inv.m_all.begin(),inv.m_all.end(),item)==1 && std::count(inv.m_ruck.begin(),inv.m_ruck.end(),item)==1 &&
        std::find(inv.m_belt.begin(),inv.m_belt.end(),item)==inv.m_belt.end() &&
        std::count(owner->children.begin(),owner->children.end(),id)==1;
}
// Membership is verified before entering this operation. Suppress the ground
// physics shell for direct moves and final destruction.
static void coop_world_detach_ruck(CGameObject* object,CInventoryItem* item,CInventory& inv,CSE_ALifeDynamicObject* owner,u16 id,bool no_shell)
{
    inv.m_ruck.erase(std::find(inv.m_ruck.begin(),inv.m_ruck.end(),item));
    inv.m_all.erase(std::find(inv.m_all.begin(),inv.m_all.end(),item));
    item->m_pInventory=nullptr;
    object->processing_activate();
    object->H_SetParent(nullptr,no_shell);
    owner->children.erase(std::find(owner->children.begin(),owner->children.end(),id));
    inv.CalcTotalWeight();inv.InvalidateState();
}
static bool coop_world_stored(CGameObject* parent,CInventoryItem* item,const CSE_ALifeDynamicObject* server,u16 id)
{
    if (auto* owner=smart_cast<CInventoryOwner*>(parent))
        return coop_world_in_ruck(owner->inventory(),item,server,id);
    auto* box=smart_cast<CInventoryBox*>(parent);
    return box && !item->m_pInventory && std::count(box->m_items.begin(),box->m_items.end(),id)==1 &&
        std::count(server->children.begin(),server->children.end(),id)==1;
}
static void coop_world_detach_item(CGameObject* parent,CGameObject* object,CInventoryItem* item,CSE_ALifeDynamicObject* server,u16 id,bool no_shell)
{
    if (auto* owner=smart_cast<CInventoryOwner*>(parent)) {
        coop_world_detach_ruck(object,item,owner->inventory(),server,id,no_shell);
        return;
    }
    auto& items=smart_cast<CInventoryBox*>(parent)->m_items;
    items.erase(std::find(items.begin(),items.end(),id));
    server->children.erase(std::find(server->children.begin(),server->children.end(),id));
    object->H_SetParent(nullptr,no_shell);
}
// Mirror writes omit the authoritative loot callbacks on the owner.
static bool stalker_item_stored(CAI_Stalker& npc,u16 id);
static bool equipment_stored(CGameObject* owner,CSE_ALifeDynamicObject* server,CInventoryItem* item,u16 id)
{
    auto* npc=smart_cast<CAI_Stalker*>(owner);
    if(!npc)return coop_world_stored(owner,item,server,id);
    return server && std::count(server->children.begin(),server->children.end(),id)==1 && stalker_item_stored(*npc,id);
}
static bool detach_equipment(CGameObject* owner,CGameObject* object,CInventoryItem* item,CSE_ALifeDynamicObject* server,u16 id,bool no_shell)
{
    if(auto* npc=smart_cast<CAI_Stalker*>(owner)) {
        if(!npc->inventory().DropItem(object,true,no_shell))return false;
        auto found=std::find(server->children.begin(),server->children.end(),id);
        if(found==server->children.end())return false;
        server->children.erase(found);return true;
    }
    coop_world_detach_item(owner,object,item,server,id,no_shell);return true;
}
bool coop_world_parent_runtime(const coop_world::Scope& scope,const coop_world::SelectedParentTransition& t,bool apply,bool initial_placement=false,const coop_world::InventoryState* gear=nullptr)
{
    u16 local=65535,old_id=65535,new_id=65535;
    if(!coop_world_resolve(scope,t.before.life,local) ||
        (t.before.parent_life && !coop_world_resolve(scope,t.before.parent_life,old_id)) ||
        (t.after.parent_life && !coop_world_resolve(scope,t.after.parent_life,new_id)))return false;
    auto* server=loaded_registry->object(local,true);
    auto* object=smart_cast<CGameObject*>(Level().Objects.net_Find(local));
    auto* item=object?object->cast_inventory_item():nullptr;
    auto* edible=item?item->cast_eatable_item():nullptr;
    auto* old_object=old_id==65535?nullptr:smart_cast<CGameObject*>(Level().Objects.net_Find(old_id));
    auto* new_object=new_id==65535?nullptr:smart_cast<CGameObject*>(Level().Objects.net_Find(new_id));
    auto* old_owner=smart_cast<CInventoryOwner*>(old_object);
    auto* new_owner=smart_cast<CInventoryOwner*>(new_object);
    auto* new_box=smart_cast<CInventoryBox*>(new_object);
    auto* old_server=old_id==65535?nullptr:loaded_registry->object(old_id,true);
    auto* new_server=new_id==65535?nullptr:loaded_registry->object(new_id,true);
    if(!server || !object || !item || object->getDestroy() ||
        (gear ? (gear->life!=t.before.life || coop_world::shared_consumable(*object->cNameSect()) || !coop_apply_inventory(*object,*gear,true)) :
            (!edible || !coop_world::shared_consumable(*object->cNameSect()) || !edible->Useful() || !t.after.uses || edible->GetMaxUses()!=t.after.max_uses)) ||
        !coop_world_is_mirror_object(local) || server->ID_Parent!=(initial_placement?new_id:old_id) || object->H_Parent()!=old_object ||
        (old_id!=65535 && (!coop_world_storage(old_object) || !old_server)) ||
        (new_id!=65535 && (!coop_world_storage(new_object) || !new_server)))return false;
    auto* old_inv=old_owner?&old_owner->inventory():nullptr;
    auto* new_inv=new_owner?&new_owner->inventory():nullptr;
    if(item->m_pInventory!=old_inv)return false;
    if(old_object && !(gear ? equipment_stored(old_object,old_server,item,local) : coop_world_stored(old_object,item,old_server,local)))return false;
    if(new_inv && (std::count(new_inv->m_all.begin(),new_inv->m_all.end(),item) ||
        std::count(new_inv->m_ruck.begin(),new_inv->m_ruck.end(),item)))return false;
    if(new_box && std::count(new_box->m_items.begin(),new_box->m_items.end(),local))return false;
    if(new_server && std::count(new_server->children.begin(),new_server->children.end(),local))return false;
    if(!apply)return true;
    // Uses affect item weight: restore before recalculating the destination inventory.
    if(gear) {
        if(!coop_apply_inventory(*object,*gear,false))return false;
        if(old_object && !detach_equipment(old_object,object,item,old_server,local,new_object!=nullptr))return false;
    } else {
        CoopInitialScalarAccess::restore(*edible,t.after);
        if(old_object)coop_world_detach_item(old_object,object,item,old_server,local,new_object!=nullptr);
    }
    if(new_inv) {
        object->H_SetParent(new_object);
        item->m_pInventory=new_inv;item->m_ItemCurrPlace.type=eItemPlaceRuck;
        item->SetDropManual(FALSE);
        new_inv->m_all.push_back(item);new_inv->m_ruck.push_back(item);
        object->processing_deactivate();
        new_inv->CalcTotalWeight();new_inv->InvalidateState();
    } else if(new_box) {
        new_box->m_items.push_back(local);
        object->H_SetParent(new_box);
        object->setVisible(FALSE);object->setEnabled(FALSE);
    }
    if(new_server)new_server->children.push_back(local);
    server->ID_Parent=new_id;
    server->m_tGraphID=GameGraph::_GRAPH_ID(t.after.graph);server->m_tNodeID=t.after.node;
    object->ai_location().game_vertex(GameGraph::_GRAPH_ID(t.after.graph));
    object->ai_location().level_vertex(t.after.node);
    if(!initial_placement && !loaded_bindings.reparent(t.after.life,t.before.parent_life,t.after.parent_life))return false;
    if(!coop_world_sync_item_level(server,new_id))return false;
    if(object->H_Parent()!=new_object || item->m_pInventory!=new_inv || object->getDestroy())return false;
    if(new_object) {
        if(!coop_world_stored(new_object,item,new_server,local) ||
            object->cast_physics_shell_holder()->PPhysicsShell())return false;
    } else {
        auto* shell=object->cast_physics_shell_holder()->PPhysicsShell();
        if(!shell || !shell->isActive() || !shell->get_ElementsNumber())return false;
        const auto pose=coop_pose_matrix(t.after);
        shell->SetGlTransformDynamic(pose);object->XFORM().set(pose);
        server->o_Position=pose.c;pose.getXYZ(server->o_Angle);
        Fmatrix actual;shell->GetGlobalTransformDynamic(&actual);
        if(!coop_world::initial_pose_matches(t.after.pose,coop_pose_array(actual)))return false;
    }
    return true;
}
static bool coop_world_place_spawned_item(const coop_world::Scope& scope,const coop_world::SelectedState& state)
{
    coop_world::SelectedParentTransition placement;
    placement.before=state;placement.before.parent_life=0;placement.after=state;
    return coop_world_parent_runtime(scope,placement,true,true);
}
bool coop_world_parent_preflight(const coop_world::Scope& scope,const std::vector<coop_world::SelectedParentTransition>& transitions)
{
    if(transitions.empty())return true;
    if(!loaded_registry || !materialization_sealed || !offline_gate.active() || !loaded_bindings.complete())return false;
    auto catalog=loaded_bindings.catalog();std::set<uint32_t> seen;uint64_t sequence=0;
    for(const auto& t:transitions) {
        if(t.sequence<=sequence || !t.before.valid() || !t.after.valid() || t.before.life!=t.after.life ||
            t.before.section!=2 || t.after.section!=2 || t.before.max_uses!=t.after.max_uses || !t.after.uses ||
            t.after.graph>65535 || !ai().game_graph().valid_vertex_id(GameGraph::_GRAPH_ID(t.after.graph)) ||
            !ai().level_graph().valid_vertex_id(t.after.node))return false;
        sequence=t.sequence;
        const auto* actor=ai().alife().graph().actor();
        if(!actor || !ai().game_graph().valid_vertex_id(actor->m_tGraphID) ||
            ai().game_graph().vertex(actor->m_tGraphID)->level_id()!=ai().game_graph().vertex(GameGraph::_GRAPH_ID(t.after.graph))->level_id())return false;
        if(!t.after.parent_life && !ph_boundaries().contains(coop_pose_matrix(t.after).c))return false;
        const auto can_own=[&](uint32_t life) {
            u16 id=65535;if(!coop_world_resolve(scope,life,id))return false;
            auto* object=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
            return coop_world_storage(object);
        };
        coop_world::JournalRecord intent{t.sequence,coop_world::JournalKind::RegistryParent,t.after.life,t.after.parent_life,{1,2}};
        coop_world::ParentTransitionPlan plan;coop_world::ParentPlanError error;
        if(!coop_world::plan_common_medkit_parent(catalog,t.before,intent,&t.after.pose,can_own,plan,error))return false;
        catalog=std::move(plan.catalog);
        if(seen.insert(t.before.life).second && !coop_world_parent_runtime(scope,t,false))return false;
    }
    return true;
}
// Resolve the original NPC again at completion. A reused local ID cannot
// certify that the previous owner's inventory was cleared.
static CGameObject* coop_world_removal_owner(const coop_world::Scope& scope,u32 life,u16& id,CSE_ALifeDynamicObject*& server)
{
    if(!coop_world_resolve(scope,life,id))return nullptr;
    server=loaded_registry->object(id,true);
    auto* object=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
    if(!server || Level().Server->ID_to_entity(id)!=server || !server->m_bOnline || server->ID_Parent!=65535 ||
        !object || object->getDestroy() || smart_cast<CActor*>(object))return nullptr;
    return coop_world_storage(object) ? object : nullptr;
}
bool coop_world_queue_root_removals(const coop_world::Scope& scope,const std::vector<coop_world::SelectedState>& rows,bool preflight,
    const coop_world::RootSpawnReplayPlan::ActorItems& pickups={},bool offline=false)
{
    if(!mirror_root_removals.empty()||!loaded_registry||!g_pGameLevel||!Level().Server||
        !(scope==loaded_bindings.scope())||!loaded_bindings.complete()||offline_gate.allowed(loaded_registry))return false;
    std::vector<CoopRootRemoval> pending;std::set<u32> lives;
    auto bindings=loaded_bindings;
    for(const auto& row:rows) {
        u16 id=65535;u32 local_life=0;
        if((row.section!=1&&row.section!=2)||(row.parent_life&&row.section!=2)||!lives.insert(row.life).second||
            !loaded_bindings.candidate(scope,row.life,id,local_life))return false;
        auto* server=loaded_registry->object(id,true);u32 current=0;
        auto* runtime=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
        const char* section=loaded_bindings.section_for_life(scope,id,row.life);
        if(!server || !section || coop_world::selected_kind(section)!=row.section ||
            !loaded_registry->coop_life_id(id,current)||current!=local_life||
            Level().Server->ID_to_entity(id)!=server||!server->m_bOnline||!server->m_bALifeControl||
            !server->children.empty()||xr_strcmp(*server->s_name,section)||
            server->m_story_id!=u32(-1)||server->m_spawn_story_id!=u32(-1)||!runtime||runtime->getDestroy()||
            !coop_world_is_bound_mirror_entity(server))return false;
        if(offline) {
            if(row.parent_life || !(row.section==1?bindings.set_creature_online(scope,id,row.life,local_life,false):
                bindings.set_ground_inventory_online(scope,id,row.life,local_life,false)))return false;
        } else if(!bindings.retire_materialized(scope,row.life,local_life,pickups.count(row.life)!=0))return false;
        if(row.parent_life) {
            u16 owner_id=65535;CSE_ALifeDynamicObject* owner_server=nullptr;
            auto* owner=coop_world_removal_owner(scope,row.parent_life,owner_id,owner_server);
            auto* item=runtime->cast_inventory_item();
            if(!owner || server->ID_Parent!=owner_id || runtime->H_Parent()!=Level().Objects.net_Find(owner_id) ||
                !item || !item->cast_eatable_item() || !coop_world::shared_consumable(*runtime->cNameSect()) ||
                !coop_world_stored(owner,item,owner_server,id))return false;
        } else if(server->ID_Parent!=65535 || runtime->H_Parent())return false;
        pending.push_back({id,row.life,local_life,server,row.parent_life,pickups.count(row.life)!=0,offline,offline && row.section==2});
    }
    if(preflight)return true;
    mirror_root_removals=std::move(pending);mirror_removal_scope=scope;
    for(const auto& row:mirror_root_removals) {
        auto* runtime=smart_cast<CGameObject*>(Level().Objects.net_Find(row.local));
        if(!runtime)return false;
        if(!row.owner_life) {runtime->setDestroy(TRUE);continue;}
        u16 owner_id=65535;CSE_ALifeDynamicObject* owner_server=nullptr;
        auto* owner=coop_world_removal_owner(scope,row.owner_life,owner_id,owner_server);
        auto* item=runtime->cast_inventory_item();
        if(!owner || !item || !coop_world_stored(owner,item,owner_server,row.local) ||
            !loaded_bindings.reparent(row.host_life,row.owner_life,0))return false;
        // An exhausted medkit's independence callback can request destruction.
        // Mark it first so it cannot generate a second GE_DESTROY on the mirror.
        runtime->setDestroy(TRUE);
        coop_world_detach_item(owner,runtime,item,owner_server,row.local,true);
        coop_refresh_loot(owner_id);
        row.server->ID_Parent=65535;
        if(runtime->H_Parent() || item->m_pInventory || runtime->cast_physics_shell_holder()->PPhysicsShell() ||
            !runtime->getDestroy())return false;
        runtime->setVisible(FALSE);runtime->setEnabled(FALSE);
    }
    return true;
}
static bool coop_world_release_squad_member(CSE_ALifeDynamicObject* object,bool preflight)
{
    auto* creature=smart_cast<CSE_ALifeMonsterAbstract*>(object);
    if(!creature || creature->m_group_id==65535)return true;
    auto* group=smart_cast<CSE_ALifeOnlineOfflineGroup*>(loaded_registry->object(creature->m_group_id,true));
    return group && group->member(object->ID,true)==creature && (preflight || group->forget_mirror_member(creature));
}
static bool coop_world_retire_offline(const coop_world::Scope& scope,u32 life,bool preflight)
{
    if(!loaded_registry || !g_pGameLevel || !Level().Server || !ai().get_alife() ||
        loaded_registry!=&ai().alife().objects() || offline_gate.allowed(loaded_registry))return false;
    u16 id=65535;u32 local_life=0,current=0;
    if(!loaded_bindings.candidate(scope,life,id,local_life) || !loaded_registry->coop_life_id(id,current) ||
        current!=local_life)return false;
    auto* object=loaded_registry->object(id,true);
    const char* section=loaded_bindings.section_for_life(scope,id,life);
    if(!object || !section || xr_strcmp(*object->s_name,section) ||
        !(coop_world::selected_kind(section)==1?bool(smart_cast<CSE_ALifeMonsterBase*>(object)):
          (coop_world::shared_consumable(section) && smart_cast<CSE_ALifeItem*>(object))) || object->m_bOnline || !object->m_bALifeControl ||
        object->ID_Parent!=65535 || !object->children.empty() || object->m_story_id!=u32(-1) ||
        object->m_spawn_story_id!=u32(-1) || Level().Objects.net_Find(id) || Level().Server->ID_to_entity(id) ||
        !coop_world_is_bound_mirror_entity(object) || !ai().game_graph().valid_vertex_id(object->m_tGraphID))return false;
    auto& sim=const_cast<CALifeSimulator&>(ai().alife());
    auto& graph=sim.graph();
    const auto& point=graph.objects()[object->m_tGraphID].objects().objects();
    const auto found=point.find(id);
    auto* indexed=graph.level().object(id,true);
    if((found!=point.end() && (found->second!=object || !object->used_ai_locations())) ||
        (indexed && indexed!=object) || !coop_world_release_squad_member(object,true))return false;
    auto bindings=loaded_bindings;
    if(!bindings.retire_materialized(scope,life,local_life))return false;
    if(preflight)return true;
    if(!coop_world_release_squad_member(object,false))return false;
    if(found!=point.end())graph.remove(object,object->m_tGraphID,false);
    if(indexed)graph.level().remove(object,false);
    sim.scheduled().remove(object,true);
    const_cast<CALifeObjectRegistry*>(loaded_registry)->remove(id);
    object->m_bALifeControl=false;
    CSE_Abstract* abstract=object;
    Level().Server->entity_Destroy(abstract);
    loaded_bindings=std::move(bindings);
    return !loaded_registry->object(id,true) && !graph.level().object(id,true) && !Level().Server->ID_to_entity(id);
}
static bool coop_world_finish_offline(CSE_ALifeDynamicObject* object)
{
    if(!object || !object->m_bOnline || !ai().game_graph().valid_vertex_id(object->m_tGraphID))return false;
    auto& graph=const_cast<CALifeSimulator&>(ai().alife()).graph();
    // Squad members may be kept only by the squad and have no independent graph entry.
    const bool independent=object->m_bDirectControl && object->used_ai_locations();
    const auto& point=graph.objects()[object->m_tGraphID].objects().objects();
    const auto found=point.find(object->ID);
    if(found!=point.end() && found->second!=object)return false;
    if(!Level().Server->RemoveOfflineMirrorEntity(object))return false;
    object->m_bOnline=false;
    if(independent && found==point.end())graph.add(object,object->m_tGraphID,false);
    return loaded_registry->object(object->ID,true)==object && !Level().Server->ID_to_entity(object->ID);
}
// Resolve the complete persistent inventory against both processes' life IDs.
static bool stalker_inventory(const coop_world::Scope& scope,const coop_world::StalkerPresence& event,
    CSE_ALifeDynamicObject*& owner,std::vector<CSE_ALifeDynamicObject*>& items)
{
    u16 id=65535;
    if(!loaded_registry || !materialization_sealed || !offline_gate.active() || !Level().Server ||
        !coop_world_resolve(scope,event.life,id))return false;
    if(!coop_world_navigation_valid(event.graph,event.node)) {
        if(event.online || event.storage_box || !ai().game_graph().valid_vertex_id(GameGraph::_GRAPH_ID(event.graph)))return false;
        const auto* point=ai().game_graph().vertex(GameGraph::_GRAPH_ID(event.graph));const auto& p=point->level_point();
        if(point->level_id()==ai().alife().graph().level().level_id() || point->level_vertex_id()!=event.node ||
            event.position!=std::array<float,3>{p.x,p.y,p.z})return false;
    }
    owner=loaded_registry->object(id,true);
    if(!owner || (event.storage_box?!smart_cast<CSE_ALifeInventoryBox*>(owner):!smart_cast<CSE_ALifeHumanStalker*>(owner)) ||
        owner->ID_Parent!=65535 || !coop_world_is_bound_mirror_entity(owner) ||
        owner->s_flags.is(M_SPAWN_OBJECT_ASPLAYER) || owner->m_bOnline==event.online)return false;
    std::set<u16> expected,seen;
    for(auto life:event.children) {
        u16 child=65535;
        if(!coop_world_resolve(scope,life,child) || !expected.insert(child).second)return false;
        auto* item=loaded_registry->object(child,true);
        if(!item || item->ID_Parent!=id || !item->children.empty() || item->m_bOnline==event.online ||
            !smart_cast<CSE_ALifeInventoryItem*>(item) || !coop_world_is_bound_mirror_entity(item) ||
            item->s_flags.is(M_SPAWN_OBJECT_ASPLAYER))return false;
        items.push_back(item);
    }
    for(auto child:owner->children) {
        if(!seen.insert(child).second)return false;
        if(expected.erase(child))continue;
        auto* extra=Level().Server->ID_to_entity(child);
        if(event.storage_box || event.online || !extra || extra->m_bALifeControl || !smart_cast<CSE_ALifeItemBolt*>(extra) ||
            extra->ID_Parent!=id || !extra->children.empty() || loaded_registry->object(child,true))return false;
    }
    return expected.empty();
}
static bool switch_stalker_bindings(const coop_world::Scope& scope,const coop_world::StalkerPresence& event,
    CSE_ALifeDynamicObject& owner,const std::vector<CSE_ALifeDynamicObject*>& items)
{
    auto bindings=loaded_bindings;
    const auto local_life=coop_world_object_life(owner.ID);
    if(!(event.storage_box?bindings.set_squad_online(scope,owner.ID,event.life,local_life,event.online):
        bindings.set_creature_online(scope,owner.ID,event.life,local_life,event.online)))return false;
    for(size_t i=0;i<items.size();++i) {
        auto* item=items[i];
        if(!bindings.set_inventory_online(scope,item->ID,event.children[i],coop_world_object_life(item->ID),owner.ID,event.online,event.storage_box))return false;
    }
    loaded_bindings=std::move(bindings);return true;
}
static bool stalker_item_stored(CAI_Stalker& npc,u16 id)
{
    auto* obj=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
    auto* item=obj?obj->cast_inventory_item():nullptr;
    if(!item || obj->getDestroy() || obj->H_Parent()!=&npc || item->m_pInventory!=&npc.inventory())return false;
    const auto& inv=npc.inventory();
    if(std::count(inv.m_all.begin(),inv.m_all.end(),item)!=1)return false;
    switch(item->CurrPlace()) {
    case eItemPlaceRuck:return inv.InRuck(item);
    case eItemPlaceBelt:return inv.InBelt(item);
    case eItemPlaceSlot:return item->CurrSlot()>=inv.FirstSlot() && item->CurrSlot()<=inv.LastSlot() && inv.ItemFromSlot(item->CurrSlot())==item;
    default:return false;
    }
}
// Use the native server type registered for the local section. Running the Lua
// constructor here would also run the authority's registration and loot hooks.
static CSE_ALifeDynamicObject* mirror_stalker_item(const char* section,const char* cls)
{
    const auto is=[&](std::initializer_list<const char*> ids) {
        return std::any_of(ids.begin(),ids.end(),[&](const char* id){return !xr_strcmp(id,cls);});
    };
    if(is({"D_CUSTOM", "D_DSMETR", "D_FLALIT", "D_FLARE", "EQ_BAKPK", "EQ_HLMET", "II_ANTIR", "II_ATTCH",
        "II_BANDG", "II_BOTTL", "II_FOOD", "II_MEDKI", "S_FOOD", "WP_GLAUN", "WP_SCOPE", "WP_SILEN",
        "W_GLAUNC", "W_SCOPE", "W_SILENC"}))return xr_new<CSE_ALifeItem>(section);
    if(is({"AMMO", "AMMO_S", "A_M209", "A_OG7B", "A_VOG25", "S_M209", "S_OG7B", "S_VOG25"}))return xr_new<CSE_ALifeItemAmmo>(section);
    if(is({"AF_BAST", "AF_BDROP", "AF_BGRAV", "AF_CTA", "AF_DUMMY", "AF_EBALL", "AF_FBALL", "AF_GALAN",
        "AF_GRAVI", "AF_MBALL", "AF_NEEDL", "AF_RHAIR", "AF_THORN", "AF_ZUDA", "ARTEFACT", "SCRPTART"}))return xr_new<CSE_ALifeItemArtefact>(section);
    if(is({"EQU_EXO", "EQU_MLTR", "EQU_SCIE", "EQU_STLK", "E_STLK"}))return xr_new<CSE_ALifeItemCustomOutfit>(section);
    if(is({"DET_ADVA", "DET_ELIT", "DET_SCIE", "DET_SIMP", "D_ADVANC", "D_ELITE", "D_SCIENT", "D_SIMDET"}))return xr_new<CSE_ALifeItemDetector>(section);
    if(is({"II_DOC"}))return xr_new<CSE_ALifeItemDocument>(section);
    if(is({"II_EXPLO", "S_EXPLO"}))return xr_new<CSE_ALifeItemExplosive>(section);
    if(is({"G_F1", "G_F1_S", "G_RGD5", "G_RGD5_S"}))return xr_new<CSE_ALifeItemGrenade>(section);
    if(is({"E_HLMET"}))return xr_new<CSE_ALifeItemHelmet>(section);
    if(is({"D_PDA", "S_PDA"}))return xr_new<CSE_ALifeItemPDA>(section);
    if(is({"D_TORCH", "TORCH_S"}))return xr_new<CSE_ALifeItemTorch>(section);
    if(is({"WP_KNIFE", "W_KNIFE"}))return xr_new<CSE_ALifeItemWeapon>(section);
    if(is({"WP_ASHTG"}))return xr_new<CSE_ALifeItemWeaponAutoShotGun>(section);
    if(is({"WP_BINOC", "WP_HPSA", "WP_LR300", "WP_PM", "WP_RPG7", "WP_SVD", "WP_SVU", "WP_USP45", "WP_VAL",
        "WP_VINT", "WP_WALTH", "W_BINOC", "W_FORT", "W_HPSA", "W_LR300", "W_PM", "W_RPG7", "W_SVD",
        "W_SVU", "W_USP45", "W_VAL", "W_VINT", "W_WALTHR", "W_WMAGAZ", "_WP_SSRS", "_W_SSRS"}))return xr_new<CSE_ALifeItemWeaponMagazined>(section);
    if(is({"WP_AK74", "WP_GROZA", "W_AK74", "W_FN2000", "W_GROZA", "W_WMAGGL"}))return xr_new<CSE_ALifeItemWeaponMagazinedWGL>(section);
    if(is({"WP_BM16", "WP_RG6", "WP_SHOTG", "W_BM16", "W_RG6", "W_SHOTGN"}))return xr_new<CSE_ALifeItemWeaponShotGun>(section);
    return nullptr;
}

static const char* inventory_section_class(const std::string& section)
{
    return pSettings->section_exist(section.c_str()) && pSettings->line_exist(section.c_str(),"class") ?
        pSettings->r_string(section.c_str(),"class") : "";
}
struct MirrorBirthObjects {
    std::vector<std::pair<CSE_ALifeDynamicObject*,u32>> members;
    ~MirrorBirthObjects(){for(auto& member:members){Level().Server->FreeID(member.first->ID,0);xr_delete(member.first);}}
    bool prepare(CSE_ALifeDynamicObject* se,u32 life,const std::string& section,const std::string& visual,u16 parent,
        u32 graph,u32 node,const std::array<float,3>& position,const std::array<float,3>& angles) {
        u16 id=65535;
        if(!Level().Server->CoopIDs().TryGenerateWhere(id,[](u16 candidate){return !loaded_bindings.contains_local(candidate);})){xr_delete(se);return false;}
        se->init();se->s_name=section.c_str();se->ID=id;se->ID_Parent=parent;se->ID_Phantom=65535;
        members.emplace_back(se,life);
        if(!se->visual() || !Render->models_Exists(visual.c_str()))return false;
        se->s_RP=0xff;se->m_wVersion=SPAWN_VERSION;se->m_tSpawnID=65535;se->RespawnTime=0;
        se->m_bOnline=false;se->m_bALifeControl=true;se->o_Position.set(position[0],position[1],position[2]);
        se->o_Angle.set(angles[0],angles[1],angles[2]);
        se->m_tGraphID=GameGraph::_GRAPH_ID(graph);se->m_tNodeID=node;
        se->visual()->set_visual(visual.c_str());
        string128 name;xr_sprintf(name,"%s%04u",section.c_str(),unsigned(id));se->set_name_replace(name);
        return true;
    }
};
static bool restore_inventory_seed(CSE_ALifeDynamicObject* item,const coop_world::InventorySeed& seed,
    const coop_world::Scope& scope,u32 owner_life,u16 owner_id)
{
    if(auto* pda=smart_cast<CSE_ALifeItemPDA*>(item)) {
        pda->m_original_owner=65535;pda->m_specific_character=nullptr;pda->m_info_portion=nullptr;
        if(owner_life && seed.original_owner==owner_life)pda->m_original_owner=owner_id;
        else if(seed.original_owner && !coop_world_resolve(scope,seed.original_owner,pda->m_original_owner))return false;
        if(!seed.pda_character.empty()) {
            if(!CSpecificCharacter::GetById(shared_str(seed.pda_character.c_str()),true))return false;
            pda->m_specific_character=seed.pda_character.c_str();
        }
        if(!seed.pda_info.empty())pda->m_info_portion=seed.pda_info.c_str();
    } else if(seed.original_owner || !seed.pda_character.empty() || !seed.pda_info.empty())return false;
    auto* inv=smart_cast<CSE_ALifeInventoryItem*>(item);
    if(!inv)return false;
    decltype(inv->m_upgrades) upgrades;
    for(const auto& upgrade:seed.upgrades) {
        auto& manager=ai().alife().inventory_upgrade_manager();
        auto* root=manager.get_root(item->s_name);shared_str name(upgrade.c_str());
        if(!root || !manager.get_upgrade(name) || !root->contain_upgrade(name))return false;
        upgrades.push_back(name);
    }
    inv->m_upgrades.swap(upgrades);return true;
}

static bool prepare_inventory_addons(CSE_ALifeDynamicObject& item,const coop_world::InventoryState& gear)
{
    auto* weapon=smart_cast<CSE_ALifeItemWeapon*>(&item);
    if(!weapon)return gear.form!=coop_world::InventoryForm::Weapon;
    if(gear.form!=coop_world::InventoryForm::Weapon)return false;
    // Stock NPC loadouts retain raw bits even for disabled slots. CWeapon
    // resolves attachment availability from the upgraded runtime definition.
    if(gear.addons & ~7u)return false;
    weapon->m_addon_flags.assign(gear.addons);
    return true;
}
static bool apply_inventory_contents(const coop_world::Scope& scope,u32 parent,const coop_world::InventoryState& gear,bool preflight)
{
        
    u16 local=65535,owner=65535;
    if(!coop_world_resolve(scope,gear.life,local) || (parent && !coop_world_resolve(scope,parent,owner)))return false;
    auto* native=smart_cast<CGameObject*>(Level().Objects.net_Find(local));
    auto* entity=loaded_registry->object(local,true);
    if(!native || !entity || entity->ID_Parent!=owner || (native->H_Parent()?native->H_Parent()->ID():65535)!=owner ||
        !coop_apply_inventory(*native,gear,preflight)) {
        Msg("! coop inventory contents rejected section=%s owner=%u life=%u preflight=%u",
            entity?*entity->s_name:"?",parent,gear.life,unsigned(preflight));FlushLog();return false;
    }
    return true;
}
static bool apply_ground_pose(const coop_world::Scope& scope,const coop_world::InventoryGroundPose& pose,bool preflight)
{
    u16 local=65535;
    if(!loaded_registry || !materialization_sealed || !g_pGameLevel || !Level().Server ||
        !coop_world_resolve(scope,pose.life,local) || !coop_world_navigation_valid(pose.graph,pose.node))return false;
    auto* se=loaded_registry->object(local,true);
    auto* native=smart_cast<CGameObject*>(Level().Objects.net_Find(local));
    if(!se || !se->m_bOnline || se->ID_Parent!=65535 || !coop_world_is_bound_mirror_entity(se) ||
        Level().Server->ID_to_entity(local)!=se || !native || native->getDestroy() || native->H_Parent() || !native->cast_inventory_item())return false;
    coop_world::SelectedState state;state.pose=pose.pose;
    const auto transform=coop_pose_matrix(state);
    auto* holder=native->cast_physics_shell_holder();auto* shell=holder?holder->PPhysicsShell():nullptr;
    if(!ph_boundaries().contains(transform.c) || !shell || !shell->isActive() || !shell->get_ElementsNumber())return false;
    if(preflight)return true;
    shell->SetGlTransformDynamic(transform);
    Fvector zero;zero.set(0,0,0);shell->set_LinearVel(zero);shell->set_AngularVel(zero);
    auto* element=shell->get_ElementByStoreOrder(0);
    if(!element->isFixed())element->Fix();
    native->XFORM().set(transform);native->spatial_move();se->o_Position=transform.c;transform.getXYZ(se->o_Angle);
    se->m_tGraphID=GameGraph::_GRAPH_ID(pose.graph);se->m_tNodeID=pose.node;
    native->ai_location().game_vertex(se->m_tGraphID);native->ai_location().level_vertex(se->m_tNodeID);
    return true;
}
static bool apply_inventory_move(const coop_world::Scope& scope,const coop_world::InventoryMove& move)
{
    if(!move.valid() || !coop_world_navigation_valid(move.graph,move.node))return false;
    coop_world::SelectedParentTransition t;t.before.life=move.life;t.after.life=move.life;
    t.before.parent_life=move.from;t.after.parent_life=move.to;t.after.graph=move.graph;t.after.node=move.node;t.after.pose=move.pose;
    if(!move.to && !ph_boundaries().contains(coop_pose_matrix(t.after).c))return false;
    if(!coop_world_parent_runtime(scope,t,false,false,&move.contents) || !coop_world_parent_runtime(scope,t,true,false,&move.contents)) {
        Msg("! coop inventory move rejected life=%u from=%u to=%u",move.life,move.from,move.to);FlushLog();return false;
    }
    for(auto owner:{move.from,move.to}) {
        u16 id=65535;if(owner && coop_world_resolve(scope,owner,id))coop_refresh_loot(id);
    }
    Msg("* coop inventory move applied life=%u from=%u to=%u",move.life,move.from,move.to);return true;
}
static bool apply_squad_change(const coop_world::Scope& scope,const coop_world::SquadChange& change)
{
    using namespace coop_world;
    const auto reject=[&](const char* phase){Msg("! coop squad rejected stage=%s op=%u life=%u from=%u to=%u",
        phase,unsigned(change.op),change.life,change.from,change.to);FlushLog();return false;};
    if(!materialization_sealed || !loaded_registry || offline_gate.allowed(loaded_registry) || !(scope==loaded_bindings.scope()) ||
        !g_pGameLevel || !Level().Server || !ai().get_alife() || loaded_registry!=&ai().alife().objects())return reject("scope");
    auto& sim=const_cast<CALifeSimulator&>(ai().alife());
    const auto& groups=ai().alife().groups().objects();
    const auto squad=[&](u32 key)->CSE_ALifeOnlineOfflineGroup* {
        u16 id=65535;
        // A departed squad retains its authenticated binding on the remote graph.
        if(!resolve_registered_mirror(scope,key,id))return nullptr;
        auto* group=smart_cast<CSE_ALifeOnlineOfflineGroup*>(loaded_registry->object(id,true));
        const auto found=groups.find(id);
        return group && group->ID_Parent==65535 && found!=groups.end() && found->second==group &&
            !Level().Objects.net_Find(id) && !Level().Server->ID_to_entity(id)?group:nullptr;
    };
    const auto board=[](u16 id,bool add) {
        luabind::functor<bool> fn;
        return ai().script_engine().functor("sim_board.mirror_squad_registry",fn) && fn(unsigned(id),add);
    };
    if(change.op==SquadOp::Member) {
        u16 id=65535;
        if(!(change.to?coop_world_resolve(scope,change.life,id):resolve_registered_mirror(scope,change.life,id)))return reject("member_binding");
        auto* unit=smart_cast<CSE_ALifeMonsterAbstract*>(loaded_registry->object(id,true));
        auto* previous=squad(change.from);auto* next=squad(change.to);
        if(!unit || unit->ID_Parent!=65535 || (change.from && !previous) || (change.to && !next) ||
            !coop_world_is_bound_mirror_entity(unit))return reject("member_type");
        const u16 target=next?next->ID:65535;
        if(unit->m_group_id==target && (!next || next->member(id,true)==unit) &&
            (!previous || !previous->member(id,true)))return true;
        if(unit->m_group_id!=(previous?previous->ID:65535) || (previous && previous->member(id,true)!=unit) ||
            (next && next->member(id,true)) || !sim.graph().unlink_mirror_squad_object(unit))return reject("member_edge");
        if(previous && !previous->forget_mirror_member(unit))return reject("detach");
        sim.scheduled().remove(unit,true);
        if(next) {
            unit->m_group_id=next->ID;
            if(!next->remember_mirror_member(unit))return reject("attach");
        } else sim.graph().update(unit);
        return true;
    }
    const auto relocate_parked_tree=[&](CSE_ALifeOnlineOfflineGroup* group,const Fvector& pos) {
        std::vector<CSE_ALifeDynamicObject*> tree;
        tree.push_back(group);
        for(const auto& edge:group->squad_members()) {
            auto* unit=edge.second;
            if(!unit || loaded_registry->object(edge.first,true)!=unit || unit->m_group_id!=group->ID ||
                unit->m_bOnline || Level().Objects.net_Find(edge.first) || !coop_world_is_bound_mirror_entity(unit))return false;
            tree.push_back(unit);
            for(auto child:unit->children) {
                auto* item=loaded_registry->object(child,true);
                if(!item || item->ID_Parent!=unit->ID || item->m_bOnline || !coop_world_is_bound_mirror_entity(item) ||
                    !smart_cast<CSE_ALifeInventoryItem*>(item) || !item->children.empty())return false;
                tree.push_back(item);
            }
        }
        for(auto* se:tree) {
            if(!sim.graph().unlink_mirror_squad_object(se))return false;
            se->o_Position=pos;se->m_tNodeID=change.node;se->m_tGraphID=GameGraph::_GRAPH_ID(change.graph);
        }
        return true;
    };
    if(change.op==SquadOp::Depart) {
        auto* group=squad(change.life);auto* actor=sim.graph().actor();
        if(!group || !actor || group->s_name!=change.section.c_str() || change.online ||
            !ai().game_graph().valid_vertex_id(GameGraph::_GRAPH_ID(change.graph)))return reject("depart_identity");
        const auto* point=ai().game_graph().vertex(GameGraph::_GRAPH_ID(change.graph));
        const auto& pos=point->level_point();
        if(point->level_id()==ai().game_graph().vertex(actor->m_tGraphID)->level_id() || change.node!=point->level_vertex_id() ||
            change.position!=std::array<float,3>{pos.x,pos.y,pos.z})return reject("depart_destination");
        if(group->m_bOnline && !loaded_bindings.set_squad_online(scope,group->ID,change.life,coop_world_object_life(group->ID),false))
            return reject("depart_binding");
        if(!relocate_parked_tree(group,pos))return reject("depart_tree");
        group->m_bOnline=false;
        Msg("* coop squad departed life=%u graph=%u members=%u",change.life,change.graph,unsigned(group->squad_members().size()));
        return true;
    }
    if(change.op==SquadOp::Birth || change.op==SquadOp::Presence || change.op==SquadOp::Return) {
        Fvector pos;pos.set(change.position[0],change.position[1],change.position[2]);
        if(!coop_pickup::is_squad_section(change.section) || !coop_world_navigation_valid(change.graph,change.node) ||
            !ph_boundaries().contains(pos))return reject("squad_location");
        if(change.op==SquadOp::Birth) {
            u16 local=65535;u32 original=0;
            if(loaded_bindings.dormant_map_entity(scope,change.life,local,original)) {
                auto* group=smart_cast<CSE_ALifeOnlineOfflineGroup*>(loaded_registry->object(local,true));
                auto found=groups.find(local);
                if(!group || found==groups.end() || found->second!=group || group->m_bOnline || group->ID_Parent!=65535 ||
                    Level().Server->ID_to_entity(local) || Level().Objects.net_Find(local) || original!=coop_world_object_life(local) ||
                    !sim.graph().unlink_mirror_squad_object(group) || !loaded_bindings.arrive_squad(scope,local,change.life,original,change.section,change.online) ||
                    !board(local,true))return reject("arrival");
                group->m_bOnline=change.online;group->o_Position=pos;group->m_tGraphID=GameGraph::_GRAPH_ID(change.graph);group->m_tNodeID=change.node;
                Msg("* coop squad arrival applied life=%u local=%u members=%u",change.life,local,unsigned(group->squad_members().size()));return true;
            }
            if(!Level().Server->CoopIDs().TryGenerateWhere(local,[](u16 id){return !loaded_bindings.contains_local(id);}))return reject("allocate");
            const SnapshotID row{local,65535,change.life,ObjectDomain::CommonOther,change.section,change.online};
            if(!loaded_bindings.preflight_materialized(scope,row,0,true) || loaded_registry->object(local,true) ||
                Level().Server->ID_to_entity(local) || Level().Objects.net_Find(local) || groups.count(local)) {
                Level().Server->FreeID(local,0);return reject("occupied");
            }
            auto* native=F_entity_Create(change.section.c_str());
            auto* group=smart_cast<CSE_ALifeOnlineOfflineGroup*>(native);
            if(!group || !group->squad_members().empty() || group->m_story_id!=u32(-1) || group->m_spawn_story_id!=u32(-1)) {
                if(native)F_entity_Destroy(native);
                Level().Server->FreeID(local,0);return reject("factory");
            }
            group->s_name=change.section.c_str();group->ID=local;group->ID_Parent=group->ID_Phantom=65535;
            group->s_RP=0xff;group->m_wVersion=SPAWN_VERSION;group->m_tSpawnID=65535;group->RespawnTime=0;
            string128 name;xr_sprintf(name,"%s%04u",change.section.c_str(),unsigned(local));group->set_name_replace(name);
            group->m_bALifeControl=true;group->m_bOnline=change.online;group->o_Position=pos;group->o_Angle.set(0,0,0);
            group->m_tGraphID=GameGraph::_GRAPH_ID(change.graph);group->m_tNodeID=change.node;
            sim.register_mirror_squad(group);
            if(!loaded_bindings.append_materialized(scope,row,coop_world_object_life(local),0,true) || !board(local,true))
                return reject("registration");
            Msg("* coop squad created life=%u local=%u section=%s",change.life,unsigned(local),change.section.c_str());return true;
        }
        auto* group=squad(change.life);
        if(!group || xr_strcmp(*group->s_name,change.section.c_str()))return reject("presence_identity");
        if(change.op==SquadOp::Return) {
            if(group->m_bOnline || !relocate_parked_tree(group,pos))return reject("return_tree");
        } else if(!sim.graph().unlink_mirror_squad_object(group))return reject("presence_graph");
        if((change.op!=SquadOp::Return || bool(group->m_bOnline)!=change.online) &&
            !loaded_bindings.set_squad_online(scope,group->ID,change.life,coop_world_object_life(group->ID),change.online))
            return reject("presence");
        group->m_bOnline=change.online;group->o_Position=pos;group->m_tNodeID=change.node;group->m_tGraphID=GameGraph::_GRAPH_ID(change.graph);
        if(change.op==SquadOp::Return)Msg("* coop squad returned life=%u graph=%u",change.life,change.graph);
        return true;
    }
    auto* group=squad(change.life);
    if(!group || !group->children.empty())return reject("retire_binding");
    const u16 id=group->ID;
    std::vector<CSE_ALifeMonsterAbstract*> members;
    for(const auto& edge:group->squad_members()) {
        auto* unit=edge.second;
        if(!unit || loaded_registry->object(edge.first,true)!=unit || unit->m_group_id!=id ||
            !coop_world_is_bound_mirror_entity(unit))return reject("retire_members");
        members.push_back(unit);
    }
    auto bindings=loaded_bindings;
    if(!bindings.retire_materialized(scope,change.life,coop_world_object_life(id)) || !board(id,false) ||
        !sim.graph().unlink_mirror_squad_object(group))return reject("retire");
    for(auto* unit:members) {
        if(!sim.graph().unlink_mirror_squad_object(unit) || !group->forget_mirror_member(unit))return reject("retire_edge");
        sim.graph().update(unit);
    }
    sim.unregister_mirror_squad(group);group->m_bALifeControl=false;
    CSE_Abstract* native=group;Level().Server->entity_Destroy(native);
    loaded_bindings=std::move(bindings);
    Msg("* coop squad retired life=%u local=%u",change.life,unsigned(id));return true;
}
static bool apply_storage_box(const coop_world::Scope& scope,const coop_world::StorageBox& box)
{
    if(!loaded_registry || !materialization_sealed || !(scope==loaded_bindings.scope()) || !g_pGameLevel ||
        !Level().Server || !ai().get_alife() || offline_gate.allowed(loaded_registry))return false;
    u16 id=65535;
    if(box.birth) {
        const char* cls=inventory_section_class(box.section);
        if((xr_strcmp(cls,"S_INVBOX") && xr_strcmp(cls,"O_INVBOX")) || !coop_world_navigation_valid(box.graph,box.node))return false;
        Fvector p;p.set(box.position[0],box.position[1],box.position[2]);if(!ph_boundaries().contains(p))return false;
        auto* se=xr_new<CSE_ALifeInventoryBox>(box.section.c_str());
        MirrorBirthObjects staged;
        if(!staged.prepare(se,box.life,box.section,box.visual,65535,box.graph,box.node,box.position,box.angles))return false;
        se->m_can_take=box.can_take;se->m_closed=box.closed;se->m_tip_text=box.tip.c_str();
        se->m_bOnline=true;se->s_flags.or(M_SPAWN_OBJECT_LOCAL);
        if(!const_cast<CALifeSimulator&>(ai().alife()).register_mirror_root(se,scope,box.life,0,true))return false;
        staged.members.clear();id=se->ID;
        if(!Level().Server->InsertBoundMirrorEntity(se))return false;
        Level().g_sv_Spawn(se,false);
        if(!coop_world_sync_item_level(se,65535))return false;
    } else if(!coop_world_resolve(scope,box.life,id))return false;
    auto* native=smart_cast<CInventoryBox*>(Level().Objects.net_Find(id));
    auto* se=smart_cast<CSE_ALifeInventoryBox*>(loaded_registry->object(id,true));
    if(!native || native->getDestroy() || !se || !se->m_bOnline || se->ID_Parent!=65535 || native->H_Parent() ||
        !coop_world_is_bound_mirror_entity(se) || Level().Server->ID_to_entity(id)!=se)return false;
    if(box.birth && (box.section!=*se->s_name || !native->m_items.empty() || !se->children.empty()))return false;
    se->m_can_take=box.can_take;se->m_closed=box.closed;se->m_tip_text=box.tip.c_str();
    native->apply_mirror_access(box.can_take,box.closed,box.tip.c_str());coop_refresh_loot(id);
    return native->can_take()==box.can_take && native->closed()==box.closed;
}
static bool create_inventory_birth(const coop_world::Scope& scope,const coop_world::InventoryBirth& birth,bool wake=false)
{
    const auto reject=[&](const char* stage){Msg("! coop inventory birth rejected stage=%s section=%s life=%u owner=%u",
        stage,birth.item.section.c_str(),birth.item.life,birth.owner);FlushLog();return false;};
    if(!coop_world::valid_inventory_birth(birth) || !loaded_registry || !g_pGameLevel || !Level().Server ||
        !ai().get_alife() || loaded_registry!=&ai().alife().objects() || !materialization_sealed || offline_gate.allowed(loaded_registry) ||
        !coop_world_navigation_valid(birth.graph,birth.node))return reject("context");
    Fvector p;p.set(birth.position[0],birth.position[1],birth.position[2]);if(!ph_boundaries().contains(p))return reject("position");
    u16 owner=65535;
    CSE_ALifeDynamicObject* parent=nullptr;CAI_Stalker* npc=nullptr;
    if(birth.owner) {
        if(!coop_world_resolve(scope,birth.owner,owner))return reject("owner_binding");
        parent=loaded_registry->object(owner,true);
        auto* live=smart_cast<CGameObject*>(Level().Objects.net_Find(owner));npc=smart_cast<CAI_Stalker*>(live);
        if(!parent || !live || live->getDestroy() || !parent->m_bOnline || parent->ID_Parent!=65535 ||
            Level().Server->ID_to_entity(owner)!=parent || (!npc && !smart_cast<CInventoryBox*>(live)))return reject("owner_runtime");
    }
    const auto& seed=birth.item;
    if(birth.private_actor && !loaded_bindings.release_private_item(scope,seed.life,birth.private_actor,false,seed.section.c_str()))
        return reject("private_binding");
    MirrorBirthObjects staged;
    CSE_ALifeDynamicObject* se=nullptr;
    u16 id=65535;u32 local_life=0;
    const bool arriving=loaded_bindings.dormant_map_entity(scope,seed.life,id,local_life);
    if(wake || arriving) {
        if(birth.owner || birth.private_actor || (arriving? (wake || seed.host_id!=id) :
            !loaded_bindings.candidate(scope,seed.life,id,local_life)) || coop_world_object_life(id)!=local_life)
            return reject("wake_binding");
        se=loaded_registry->object(id,true);
        if(!se || se->m_bOnline || !se->m_bALifeControl || se->ID_Parent!=65535 || !se->children.empty() ||
            se->s_name!=seed.section.c_str() || !se->visual() || !Render->models_Exists(seed.visual.c_str()) ||
            Level().Objects.net_Find(id) || (Level().Server->ID_to_entity(id) && Level().Server->ID_to_entity(id)!=se) ||
            !ai().game_graph().valid_vertex_id(se->m_tGraphID))return reject("wake_native");
        auto& sim=const_cast<CALifeSimulator&>(ai().alife());auto& graph=sim.graph();
        const auto& point=graph.objects()[se->m_tGraphID].objects().objects();
        const auto found=point.find(id);
        if((found!=point.end() && found->second!=se) ||
            (graph.level().object(id,true) && graph.level().object(id,true)!=se) ||
            !(arriving?loaded_bindings.arrive_ground_item(scope,id,seed.life,local_life,seed.section):
              loaded_bindings.set_ground_inventory_online(scope,id,seed.life,local_life,true)))return reject("wake_graph");
        if(found!=point.end())graph.remove(se,se->m_tGraphID,false);
        sim.scheduled().remove(se,true);
        se->m_tGraphID=GameGraph::_GRAPH_ID(birth.graph);se->m_tNodeID=birth.node;se->o_Position=p;
        se->o_Angle.set(birth.angles[0],birth.angles[1],birth.angles[2]);se->visual()->set_visual(seed.visual.c_str());
    } else {
        se=mirror_stalker_item(seed.section.c_str(),inventory_section_class(seed.section));
        if(!se || !staged.prepare(se,seed.life,seed.section,seed.visual,owner,birth.graph,birth.node,birth.position,birth.angles))
            return reject("section_prepare");
    }
    if(!restore_inventory_seed(se,seed,scope,birth.owner,owner) || !prepare_inventory_addons(*se,birth.state))return reject("prepare");
    if(parent && std::find(parent->children.begin(),parent->children.end(),se->ID)!=parent->children.end())return reject("duplicate");
    se->m_bOnline=true;se->s_flags.or(M_SPAWN_OBJECT_LOCAL);
    if(!wake && !arriving && !const_cast<CALifeSimulator&>(ai().alife()).register_mirror_root(se,scope,seed.life,birth.owner,true))return reject("registration");
    staged.members.clear();
    if(!Level().Server->ID_to_entity(se->ID) && !Level().Server->InsertBoundMirrorEntity(se))return reject("server_insert");
    if(npc)parent->children.push_back(se->ID);
    Level().g_sv_Spawn(se,npc!=nullptr);
    auto* runtime=smart_cast<CGameObject*>(Level().Objects.net_Find(se->ID));
    if(!runtime || !coop_apply_inventory(*runtime,birth.state,true))return reject("inventory_type");
    if(npc) {
        if(!stalker_item_stored(*npc,se->ID))return reject("npc_inventory");
    } else if(parent) {
        coop_world::SelectedParentTransition placement;
        placement.before.life=placement.after.life=seed.life;placement.after.parent_life=birth.owner;
        placement.after.graph=birth.graph;placement.after.node=birth.node;
        if(!coop_world_parent_runtime(scope,placement,true,true,&birth.state))return reject("box_inventory");
    } else {
        auto* holder=runtime->cast_physics_shell_holder();auto* shell=holder?holder->PPhysicsShell():nullptr;
        if(runtime->H_Parent())return reject("ground_parent");
        Fmatrix transform;transform.setXYZ(se->o_Angle);transform.c=p;
        if(shell && shell->isActive() && shell->get_ElementsNumber())shell->SetGlTransformDynamic(transform);
        runtime->XFORM().set(transform);
        if(!coop_world_sync_item_level(se,65535))return reject("ground_index");
    }
    if(!coop_apply_inventory(*runtime,birth.state,false))return reject("inventory_state");
    if(parent)coop_refresh_loot(owner);
    Msg("* coop inventory birth applied section=%s life=%u owner=%u local=%u",seed.section.c_str(),seed.life,birth.owner,se->ID);
    return true;
}

static bool apply_ground_presence(const coop_world::Scope& scope,const coop_world::GroundPresence& event)
{
    if(!loaded_registry || !materialization_sealed || !(scope==loaded_bindings.scope()) || !g_pGameLevel ||
        !Level().Server || !ai().get_alife() || offline_gate.allowed(loaded_registry) || !mirror_root_removals.empty())return false;
    if(event.online)return create_inventory_birth(scope,event.wake,true);
    u16 id=65535;u32 local_life=0;
    if(!loaded_bindings.candidate(scope,event.life,id,local_life) || coop_world_object_life(id)!=local_life)return false;
    auto* se=loaded_registry->object(id,true);
    auto* runtime=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
    const auto* section=loaded_bindings.section_for_life(scope,id,event.life);
    if(!se || !section || se->s_name!=section || !se->m_bOnline || se->ID_Parent!=65535 || !se->children.empty() ||
        !coop_world_is_bound_mirror_entity(se) || !runtime || !runtime->cast_inventory_item() || runtime->H_Parent() ||
        runtime->getDestroy() || Level().Server->ID_to_entity(id)!=se)return false;
    auto bindings=loaded_bindings;
    if(!bindings.set_ground_inventory_online(scope,id,event.life,local_life,false))return false;
    mirror_root_removals.push_back({id,event.life,local_life,se,0,false,true,true});
    mirror_removal_scope=scope;runtime->setDestroy(TRUE);return true;
}

static bool create_stalker_birth(const coop_world::Scope& scope,const coop_world::StalkerBirth& birth)
{
    using namespace coop_world;
    const auto reject=[&](const char* stage){Msg("! coop stalker birth rejected stage=%s life=%u",stage,birth.life);FlushLog();return false;};
    if(!valid_stalker_birth(birth) || !loaded_registry || !g_pGameLevel || !Level().Server || !ai().get_alife() ||
        loaded_registry!=&ai().alife().objects() || !(scope==loaded_bindings.scope()) || offline_gate.allowed(loaded_registry) ||
        !materialization_sealed)return reject("context");
    if(!ai().game_graph().valid_vertex_id(GameGraph::_GRAPH_ID(birth.graph)) || !ai().level_graph().valid_vertex_id(birth.node) ||
        !ai().alife().graph().actor() || ai().game_graph().vertex(GameGraph::_GRAPH_ID(birth.graph))->level_id()!=
        ai().game_graph().vertex(ai().alife().graph().actor()->m_tGraphID)->level_id())return reject("navigation");
    Fvector position;position.set(birth.position[0],birth.position[1],birth.position[2]);
    if(!ph_boundaries().contains(position))return reject("position");
    const auto* cls=inventory_section_class(birth.section);
    if((xr_strcmp(cls,"AI_STL_S") && xr_strcmp(cls,"AI_STL")) || !Render->models_Exists(birth.visual.c_str()) ||
        !CCharacterInfo::GetById(shared_str(birth.profile.c_str()),true) || !CSpecificCharacter::GetById(shared_str(birth.character.c_str()),true) ||
        !CHARACTER_COMMUNITY::GetByIndex(CHARACTER_COMMUNITY_INDEX(birth.community),true))return reject("identity_assets");
    MirrorBirthObjects staged;
    const auto dormant=[&](u32 life,const std::string& section,u16 parent,CSE_ALifeDynamicObject*& object) {
        u16 id=65535;u32 original=0;object=nullptr;
        if(!loaded_bindings.dormant_map_entity(scope,life,id,original))return true;
        object=loaded_registry->object(id,true);
        return object && coop_world_object_life(id)==original && object->s_name==section.c_str() &&
            !object->m_bOnline && object->ID_Parent==parent && !Level().Server->ID_to_entity(id) && !Level().Objects.net_Find(id);
    };
    CSE_ALifeDynamicObject* existing=nullptr;
    if(!dormant(birth.life,birth.section,65535,existing))return reject("arrival_owner");
    auto* human=existing?smart_cast<CSE_ALifeHumanStalker*>(existing):xr_new<CSE_ALifeHumanStalker>(birth.section.c_str());
    if(!human || (!existing && !staged.prepare(human,birth.life,birth.section,birth.visual,65535,birth.graph,birth.node,birth.position,birth.angles)))return reject("prepare_owner");
    if(existing)human->visual()->set_visual(birth.visual.c_str());
    std::vector<std::pair<CSE_ALifeDynamicObject*,u32>> tree{{human,birth.life}};
    human->m_sCharacterProfile=birth.profile.c_str();human->m_SpecificCharacter=birth.character.c_str();
    human->m_character_name_str=birth.name.c_str();human->m_character_name=birth.translated.c_str();
    human->m_community_index=CHARACTER_COMMUNITY_INDEX(birth.community);human->CSE_ALifeTraderAbstract::m_rank=birth.rank;
    human->m_reputation=birth.reputation;human->m_dwMoney=birth.money;human->s_team=birth.team;human->s_squad=birth.squad;human->s_group=birth.group;
    human->m_deadbody_closed=birth.closed;human->m_deadbody_can_take=birth.can_take;
    CSE_ALifeOnlineOfflineGroup* group=nullptr;
    if(birth.squad_life) {
        u16 id=65535;
        if(!coop_world_resolve(scope,birth.squad_life,id) || !(group=smart_cast<CSE_ALifeOnlineOfflineGroup*>(loaded_registry->object(id,true))) ||
            (group->member(human->ID,true) && group->member(human->ID,true)!=human))return reject("squad");
    }
    CSE_ALifeOnlineOfflineGroup* previous_group=nullptr;
    if(existing && human->m_group_id!=65535) {
        previous_group=smart_cast<CSE_ALifeOnlineOfflineGroup*>(loaded_registry->object(human->m_group_id,true));
        if(!previous_group || previous_group->member(human->ID,true)!=human)return reject("previous_squad");
    }
    human->m_smart_terrain_id=65535;
    if(birth.terrain_life && !resolve_dog_navigation(scope,birth.terrain_life,NativeDogReferenceKind::SmartTerrain,human->m_smart_terrain_id))return reject("terrain");
    const auto restrictors=[&](const std::vector<u32>& refs,NativeDogReferenceKind kind,xr_vector<u16>& target) {
        target.clear();
        for(auto life:refs){u16 id=65535;if(!resolve_dog_navigation(scope,life,kind,id))return false;target.push_back(id);}
        return true;
    };
    human->m_out_space_restrictors=birth.static_out.c_str();human->m_in_space_restrictors=birth.static_in.c_str();
    if(!restrictors(birth.out_restrictors,NativeDogReferenceKind::OutRestriction,human->m_dynamic_out_restrictions) ||
        !restrictors(birth.in_restrictors,NativeDogReferenceKind::InRestriction,human->m_dynamic_in_restrictions) ||
        !dog_restrictions_fit(*human))return reject("restrictors");
    auto& sim=const_cast<CALifeSimulator&>(ai().alife());
    std::set<u16> previous(human->children.begin(),human->children.end());
    xr_vector<u16> children;
    for(const auto& seed:birth.items) {
        CSE_ALifeDynamicObject* item=nullptr;
        if(!dormant(seed.life,seed.section,human->ID,item))return reject("arrival_child");
        if(item) {
            if(!existing || !previous.erase(item->ID) || !item->visual() || !Render->models_Exists(seed.visual.c_str()) ||
                !smart_cast<CSE_ALifeInventoryItem*>(item))return reject("arrival_inventory");
            item->visual()->set_visual(seed.visual.c_str());
        } else {
            item=mirror_stalker_item(seed.section.c_str(),inventory_section_class(seed.section));
            if(!item || !staged.prepare(item,seed.life,seed.section,seed.visual,human->ID,birth.graph,birth.node,birth.position,birth.angles))return reject("prepare_child");
        }
        if(!restore_inventory_seed(item,seed,scope,birth.life,human->ID))return reject("item_identity");
        children.push_back(item->ID);tree.emplace_back(item,seed.life);
    }
    if(!previous.empty())return reject("arrival_extra_child");
    human->children.swap(children);
    if(!existing && group)human->m_group_id=group->ID;
    if(!sim.register_mirror_stalker(scope,tree)){human->children.swap(children);return reject("register");}
    staged.members.clear();
    if(previous_group && previous_group!=group && !previous_group->forget_mirror_member(human))return reject("previous_edge");
    human->m_group_id=group?group->ID:65535;
    if(existing) {
        if(!sim.graph().unlink_mirror_squad_object(human))return reject("arrival_graph");
        for(const auto& entry:tree) {
            entry.first->m_tGraphID=GameGraph::_GRAPH_ID(birth.graph);entry.first->m_tNodeID=birth.node;
            entry.first->o_Position=position;
        }
        human->o_Angle.set(birth.angles[0],birth.angles[1],birth.angles[2]);
        if(!group)sim.graph().update(human);
    }
    if(group && !group->member(human->ID,true) && !group->remember_mirror_member(human))return reject("membership");
    Msg("* coop stalker birth applied life=%u local=%u children=%u",birth.life,human->ID,unsigned(birth.items.size()));return true;
}

static bool apply_stalker_presence(const coop_world_wire::SnapshotCheckpoint& checkpoint,const coop_world::StalkerPresence& event)
{
    const auto& scope=checkpoint.scope;
    const auto reject=[&](const char* where){Msg("! coop stalker presence rejected stage=%s life=%u online=%u",where,event.life,unsigned(event.online));FlushLog();return false;};
    if(mirror_stalker_exit.event.life || !mirror_root_removals.empty())return reject("busy");
    std::vector<CSE_ALifeDynamicObject*> items;
    CSE_ALifeDynamicObject* owner=nullptr;
    if(!stalker_inventory(scope,event,owner,items))return reject("inventory");
    Fvector position;position.set(event.position[0],event.position[1],event.position[2]);
    if((event.online && !ph_boundaries().contains(position)) || !ai().game_graph().valid_vertex_id(owner->m_tGraphID))return reject("position");
    if(!event.online) {
        auto* runtime=smart_cast<CGameObject*>(Level().Objects.net_Find(owner->ID));
        auto* npc=smart_cast<CAI_Stalker*>(runtime);auto* box=smart_cast<CInventoryBox*>(runtime);
        if(!runtime || runtime->getDestroy() || Level().Server->ID_to_entity(owner->ID)!=owner ||
            (event.storage_box ? (!box || box->m_items.size()!=owner->children.size()) :
             (!npc || npc->inventory().m_all.size()!=owner->children.size())))return reject("retire_owner");
        StalkerExit exit;exit.scope=scope;exit.event=event;
        for(auto id:owner->children) {
            auto* item=Level().Server->ID_to_entity(id);
            auto* child=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
            if(!item || !child || child->getDestroy() || child->H_Parent()!=runtime || !child->cast_inventory_item() ||
                !equipment_stored(runtime,owner,child->cast_inventory_item(),id))return reject("retire_item");
            exit.objects.emplace(id,item);
        }
        exit.objects.emplace(owner->ID,owner);
        for(auto id:owner->children) {
            auto* obj=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
            obj->setDestroy(TRUE);
            if(box) {
                box->m_items.erase(std::find(box->m_items.begin(),box->m_items.end(),id));
                obj->H_SetParent(nullptr,true);
            } else if(!npc->inventory().DropItem(obj,true,true))return reject("detach");
            if(obj->H_Parent())return reject("detach");
        }
        runtime->setDestroy(TRUE);mirror_stalker_exit=std::move(exit);return true;
    }
    auto& sim=const_cast<CALifeSimulator&>(ai().alife());auto& graph=sim.graph();
    const auto& previous=graph.objects()[owner->m_tGraphID].objects().objects();
    const auto found=previous.find(owner->ID);
    const auto* indexed=graph.level().object(owner->ID,true);
    if((found!=previous.end() && found->second!=owner) || (indexed && indexed!=owner))return reject("graph");
    const auto available=[](CSE_ALifeDynamicObject* se) {
        const auto* entry=Level().Server->ID_to_entity(se->ID);
        const auto* visual=se->visual();
        return !Level().Objects.net_Find(se->ID) && (!entry || entry==se) && visual && visual->get_visual() &&
            *visual->get_visual() && Render->models_Exists(visual->get_visual());
    };
    if(!available(owner) || !std::all_of(items.begin(),items.end(),available))return reject("assets");
    xr_vector<CSE_Abstract*> ownership;
    for(size_t i=0;i<items.size();++i) {
        const auto& gear=event.gear[i];
        if(gear.life!=event.children[i] || !prepare_inventory_addons(*items[i],gear)) {
            Msg("! coop stalker gear rejected section=%s form=%u addons=%u",*items[i]->s_name,unsigned(gear.form),unsigned(gear.addons));
            return reject("weapon_configuration");
        }
        ownership.push_back(items[i]);
    }
    if(!switch_stalker_bindings(scope,event,*owner,items))return reject("binding");
    if(!Level().Server->IndexMirrorInventoryTree(owner,ownership))return reject("server_tree");
    if(found!=previous.end())graph.remove(owner,owner->m_tGraphID,false);
    sim.scheduled().remove(owner,true);
    owner->o_Position=position;owner->o_Angle.set(event.angles[0],event.angles[1],event.angles[2]);
    owner->m_tGraphID=GameGraph::_GRAPH_ID(event.graph);owner->m_tNodeID=event.node;
    if(!event.storage_box) {
        auto* creature=smart_cast<CSE_ALifeHumanStalker*>(owner);
        creature->set_health(event.vitals.health);creature->m_game_death_time=event.vitals.game_death;
    }
    if(!indexed)graph.level().add(owner);
    const auto spawn=[](CSE_ALifeDynamicObject* se) {
        se->m_bOnline=true;se->s_flags.or(M_SPAWN_OBJECT_LOCAL);
        Level().g_sv_Spawn(se,true);
        auto* obj=smart_cast<CGameObject*>(Level().Objects.net_Find(se->ID));
        return obj && obj->cNameSect()==se->s_name && !obj->getDestroy();
    };
    if(!spawn(owner))return reject("native_owner");
    auto* runtime_owner=smart_cast<CGameObject*>(Level().Objects.net_Find(owner->ID));
    if(event.storage_box?!smart_cast<CInventoryBox*>(runtime_owner):!smart_cast<CAI_Stalker*>(runtime_owner))return reject("native_class");
    for(size_t i=0;i<items.size();++i) {
        auto* item=items[i];
        item->o_Position=position;item->m_tGraphID=owner->m_tGraphID;item->m_tNodeID=owner->m_tNodeID;
        if(!spawn(item))return reject("native_item");
        auto* runtime=smart_cast<CGameObject*>(Level().Objects.net_Find(item->ID));
        if(!runtime || runtime->H_Parent()!=runtime_owner || !runtime->cast_inventory_item() ||
            !equipment_stored(runtime_owner,owner,runtime->cast_inventory_item(),item->ID))return reject("native_inventory");
    }
    for(bool preflight:{true,false})for(size_t i=0;i<items.size();++i) {
        auto* runtime=smart_cast<CGameObject*>(Level().Objects.net_Find(items[i]->ID));
        if(!runtime || !coop_apply_inventory(*runtime,event.gear[i],preflight))return reject("gear_state");
    }
    if(!event.medicine.empty()) {
        coop_world::SelectedBaseline baseline;baseline.checkpoint=checkpoint;baseline.rows=event.medicine;
        std::vector<u8> bytes;
        for(const auto& m:event.medicine)if(!coop_world_restore_attached_navigation(scope,m,false))return reject("item_nav");
        if(!coop_world::encode_selected_baseline(baseline,bytes) || !coop_world_apply_loaded_scalars(scope,bytes,true) ||
            !coop_world_apply_loaded_scalars(scope,bytes,false))return reject("medicine");
    }
    if(!event.storage_box && (!coop_stalker_view::apply_vitals(scope,event.vitals,true) || !coop_stalker_view::apply_vitals(scope,event.vitals,false)))return reject("vitals");
    Msg("* coop stalker presence applied life=%u online=1 children=%u",event.life,unsigned(items.size()));
    return true;
}
static int finish_stalker_exit(const coop_world::Scope& scope)
{
    const auto& exit=mirror_stalker_exit;
    if(!(scope==exit.scope))return -1;
    std::vector<CSE_ALifeDynamicObject*> items;
    CSE_ALifeDynamicObject* owner=nullptr;
    if(!stalker_inventory(scope,exit.event,owner,items))return -1;
    bool waiting=false;
    for(const auto& entry:exit.objects) {
        if(Level().Server->ID_to_entity(entry.first)!=entry.second)return -1;
        auto* body=Level().Objects.net_Find(entry.first);
        if(body) {if(!body->getDestroy())return -1;waiting=true;}
    }
    if(waiting)return 0;
    auto& graph=const_cast<CALifeSimulator&>(ai().alife()).graph();
    const auto previous=owner->m_tGraphID;
    const auto target=GameGraph::_GRAPH_ID(exit.event.graph);
    if(!ai().game_graph().valid_vertex_id(previous))return -1;
    const auto& old_entries=graph.objects()[previous].objects().objects();
    const auto& new_entries=graph.objects()[target].objects().objects();
    const auto old=old_entries.find(owner->ID),next=new_entries.find(owner->ID);
    if((old!=old_entries.end() && (old->second!=owner || !owner->used_ai_locations())) ||
        (target!=previous && next!=new_entries.end()))return -1;
    if(!switch_stalker_bindings(scope,exit.event,*owner,items) || !Level().Server->ParkMirrorInventoryTree(owner))return -1;
    const bool distant=ai().game_graph().vertex(target)->level_id()!=graph.level().level_id();
    if(distant) {
        if(!graph.unlink_mirror_squad_object(owner))return -1;
    } else if(old!=old_entries.end())graph.remove(owner,previous,false);
    const auto park=[&](CSE_ALifeDynamicObject* object) {
        object->m_bOnline=false;object->m_tGraphID=target;object->m_tNodeID=exit.event.node;
        object->o_Position.set(exit.event.position[0],exit.event.position[1],exit.event.position[2]);
    };
    park(owner);
    owner->o_Angle.set(exit.event.angles[0],exit.event.angles[1],exit.event.angles[2]);
    for(auto* item:items)park(item);
    if(owner->m_bDirectControl && owner->used_ai_locations())graph.add(owner,target,false);
    Msg("* coop stalker presence applied life=%u online=0 children=%u",exit.event.life,unsigned(items.size()));
    mirror_stalker_exit={};return 1;
}
// Keep both native lifetimes reserved until the runtime has released all
// references. The parent and its other inventory entries survive a leaf removal.
static bool begin_bound_retirement(const coop_world_wire::SnapshotCheckpoint& checkpoint,const coop_world::BoundRetirement& event)
{
    const auto& scope=checkpoint.scope;
    const auto resolve=event.online?coop_world_resolve:resolve_registered_mirror;
    BoundRetirementWork work;work.scope=scope;work.event=event;
    if(!loaded_registry || !materialization_sealed || !offline_gate.active() || mirror_retirement.object ||
        mirror_stalker_exit.event.life || !mirror_root_removals.empty() || !resolve(scope,event.life,work.id))return false;
    auto* se=loaded_registry->object(work.id,true);
    const auto* section=loaded_bindings.section_for_life(scope,work.id,event.life);
    if(!se || !section || xr_strcmp(section,*se->s_name) || se->m_bOnline!=event.online || !se->m_bALifeControl ||
        se->s_flags.is(M_SPAWN_OBJECT_ASPLAYER) || !coop_world_is_bound_mirror_entity(se) ||
        !loaded_registry->coop_life_id(work.id,work.local_life) || !ai().game_graph().valid_vertex_id(se->m_tGraphID))return false;
    auto prospective=loaded_bindings;
    if(!prospective.retire_materialized(scope,event.life,work.local_life,false,event.private_actor!=0))return false;
    auto* native=smart_cast<CGameObject*>(Level().Objects.net_Find(work.id));
    if(event.online!=(native!=nullptr) || Level().Server->ID_to_entity(work.id)!=(event.online?se:nullptr) ||
        (native && native->getDestroy()))return false;
    if(event.owner) {
        if(!resolve(scope,event.owner,work.owner) || se->ID_Parent!=work.owner || !se->children.empty() ||
            !smart_cast<CSE_ALifeInventoryItem*>(se))return false;
        auto* parent=loaded_registry->object(work.owner,true);
        if(!parent || parent->m_bOnline!=event.online || std::count(parent->children.begin(),parent->children.end(),work.id)!=1 ||
            (!smart_cast<CSE_ALifeHumanStalker*>(parent) && !smart_cast<CSE_ALifeInventoryBox*>(parent)))return false;
        if(event.online) {
            auto* owner=smart_cast<CGameObject*>(Level().Objects.net_Find(work.owner));
            auto* item=native->cast_inventory_item();
            if(!owner || !item || !equipment_stored(owner,parent,item,work.id))return false;
            native->setDestroy(TRUE);
            if(auto* npc=smart_cast<CAI_Stalker*>(owner)) {
                if(!npc->inventory().DropItem(native,true,true))return false;
            } else {
                auto* box=smart_cast<CInventoryBox*>(owner);
                if(!box)return false;
                box->m_items.erase(std::find(box->m_items.begin(),box->m_items.end(),work.id));
                native->H_SetParent(nullptr,true);
            }
            if(native->H_Parent())return false;
            coop_refresh_loot(work.owner);
        }
    } else if(smart_cast<CSE_ALifeInventoryItem*>(se) || smart_cast<CSE_ALifeInventoryBox*>(se)) {
        auto* box=smart_cast<CInventoryBox*>(native);
        if(box && !box->m_items.empty())return false;
        if(se->ID_Parent!=65535 || !se->children.empty() || (native && native->H_Parent()))return false;
        if(native)native->setDestroy(TRUE);
    } else {
        if(!smart_cast<CSE_ALifeHumanStalker*>(se) || se->ID_Parent!=65535 || !coop_world_release_squad_member(se,true))return false;
        if(event.online) {
            coop_world::StalkerPresence park;park.life=event.life;
            park.graph=se->m_tGraphID;park.node=se->m_tNodeID;
            park.position={se->o_Position.x,se->o_Position.y,se->o_Position.z};
            park.angles={se->o_Angle.x,se->o_Angle.y,se->o_Angle.z};
            if(!apply_stalker_presence(checkpoint,park))return false;
        } else if(!se->children.empty())return false;
    }
    work.object=se;mirror_retirement=std::move(work);return true;
}
static int finish_bound_retirement(const coop_world::Scope& scope)
{
    const auto& w=mirror_retirement;
    if(!(scope==w.scope) || !loaded_registry || !ai().get_alife() || !Level().Server)return -1;
    u16 id=65535;
    const auto resolve=w.event.online?coop_world_resolve:resolve_registered_mirror;
    if(!resolve(scope,w.event.life,id) || id!=w.id || loaded_registry->object(id,true)!=w.object ||
        coop_world_object_life(id)!=w.local_life)return -1;
    if(mirror_stalker_exit.event.life) {
        const int parked=finish_stalker_exit(scope);
        if(parked<=0)return parked;
    }
    auto* se=w.object;
    if(auto* obj=Level().Objects.net_Find(id))return obj->getDestroy()?0:-1;
    if(!se->children.empty() || Level().Server->ID_to_entity(id)!=(se->m_bOnline?se:nullptr))return -1;
    auto bindings=loaded_bindings;
    if(!bindings.retire_materialized(scope,w.event.life,w.local_life,false,w.event.private_actor!=0))return -1;
    auto& sim=const_cast<CALifeSimulator&>(ai().alife());
    auto& graph=sim.graph();
    if(!ai().game_graph().valid_vertex_id(se->m_tGraphID))return -1;
    const auto& point=graph.objects()[se->m_tGraphID].objects().objects();
    const auto entry=point.find(id);
    auto* indexed=graph.level().object(id,true);
    if((entry!=point.end() && (entry->second!=se || !se->used_ai_locations())) || (indexed && indexed!=se))return -1;
    if(w.event.owner) {
        u16 owner=65535;
        if(!resolve(scope,w.event.owner,owner) || owner!=w.owner || se->ID_Parent!=owner)return -1;
        auto* parent=loaded_registry->object(owner,true);
        if(!parent || std::count(parent->children.begin(),parent->children.end(),id)!=1)return -1;
        parent->children.erase(std::find(parent->children.begin(),parent->children.end(),id));se->ID_Parent=65535;
    } else if(!coop_world_release_squad_member(se,false))return -1;
    const auto& stories=ai().alife().story_objects();
    if(se->m_story_id!=u32(-1) && stories.object(se->m_story_id,true)==se)
        const_cast<CALifeStoryRegistry&>(stories).remove(se->m_story_id);
    if(entry!=point.end())graph.remove(se,se->m_tGraphID,false);
    if(indexed)graph.level().remove(se,false);
    sim.scheduled().remove(se,true);
    const_cast<CALifeObjectRegistry*>(loaded_registry)->remove(id);
    se->m_bALifeControl=false;
    CSE_Abstract* abstract=se;Level().Server->entity_Destroy(abstract);
    if(loaded_registry->object(id,true) || Level().Server->ID_to_entity(id) || graph.level().object(id,true))return -1;
    loaded_bindings=std::move(bindings);
    Msg("* coop bound removal applied life=%u owner=%u online=%u",w.event.life,w.event.owner,unsigned(w.event.online));
    mirror_retirement={};return 1;
}
// Wait for runtime net_Destroy before committing the replay head.
int coop_world_finish_root_removals(const coop_world::Scope& scope)
{
    if(mirror_retirement.object)return finish_bound_retirement(scope);
    if(mirror_stalker_exit.event.life)return finish_stalker_exit(scope);
    if(mirror_root_removals.empty())return 1;
    if(!(scope==mirror_removal_scope)||!(scope==loaded_bindings.scope())||!loaded_registry||!g_pGameLevel||!Level().Server||
        !ai().get_alife()||loaded_registry!=&ai().alife().objects()||offline_gate.allowed(loaded_registry))return -1;
    auto bindings=loaded_bindings;bool waiting=false;
    for(const auto& row:mirror_root_removals) {
        auto* server=loaded_registry->object(row.local,true);u32 life=0;
        if(server!=row.server||!loaded_registry->coop_life_id(row.local,life)||life!=row.local_life||
            Level().Server->ID_to_entity(row.local)!=server||server->ID_Parent!=65535||!server->children.empty())return -1;
        if(row.offline) {
            const bool parked=row.ground_item?bindings.set_ground_inventory_online(scope,row.local,row.host_life,row.local_life,false):
                bindings.set_creature_online(scope,row.local,row.host_life,row.local_life,false);
            if(!parked)return -1;
        } else if(!bindings.retire_materialized(scope,row.host_life,row.local_life,row.actor_pickup))return -1;
        if(row.owner_life) {
            u16 owner_id=65535;CSE_ALifeDynamicObject* owner_server=nullptr;
            auto* owner=coop_world_removal_owner(scope,row.owner_life,owner_id,owner_server);
            auto* inventory=smart_cast<CInventoryOwner*>(owner);
            auto* box=smart_cast<CInventoryBox*>(owner);
            if(!owner || (inventory && inventory->inventory().get_object_by_id(row.local)) ||
                (box && std::count(box->m_items.begin(),box->m_items.end(),row.local)) ||
                std::find(owner_server->children.begin(),owner_server->children.end(),row.local)!=owner_server->children.end())return -1;
        }
        auto* runtime=Level().Objects.net_Find(row.local);
        if(runtime){if(!runtime->getDestroy())return -1;waiting=true;}
    }
    if(waiting)return 0;
    // Runtime net_Destroy/relcase has completed on the main thread. Native
    // registry teardown deliberately excludes server Lua on_unregister hooks.
    auto& alife=const_cast<CALifeSimulator&>(ai().alife());
    for(const auto& row:mirror_root_removals) {
        if(row.offline) {
            if(!coop_world_finish_offline(row.server))return -1;
            continue;
        }
        auto& level=alife.graph().level();
        const auto* indexed=level.object(row.local,true);
        if((indexed && indexed!=row.server) || (!indexed && !row.owner_life && row.server->used_ai_locations()))return -1;
        if(!coop_world_release_squad_member(row.server,false))return -1;
        if(indexed)level.remove(row.server,false);
        const_cast<CALifeObjectRegistry*>(loaded_registry)->remove(row.local);
        row.server->m_bALifeControl=false;
        CSE_Abstract* object=row.server;Level().Server->entity_Destroy(object);
        if(loaded_registry->object(row.local,true)||Level().Server->ID_to_entity(row.local)||Level().Objects.net_Find(row.local)||level.object(row.local,true))return -1;
        if(row.actor_pickup)Msg("* coop actor pickup applied life=%u local=%u verified=1",row.host_life,unsigned(row.local));
        if(row.owner_life)Msg("* coop attached removal applied life=%u owner=%u local=%u verified=1",row.host_life,row.owner_life,unsigned(row.local));
    }
    loaded_bindings=std::move(bindings);
    Msg("* coop mirror root removed count=%u verified=1",unsigned(mirror_root_removals.size()));FlushLog();
    mirror_root_removals.clear();mirror_removal_scope={};return 1;
}
static bool coop_world_verify_dog_navigation(const coop_world::Scope& scope,const coop_world::SelectedSpawnBundle& bundle)
{
    u16 local=65535;
    if(!coop_world_resolve(scope,bundle.descriptor.state.life,local))return false;
    auto* dog=smart_cast<CSE_ALifeMonsterBase*>(loaded_registry->object(local,true));
    coop_world::NativeSpawnIdentity identity;
    coop_world::NativeDogLayout layout;
    coop_world::DogNavigation navigation;
    const auto resolve=[&](uint32_t life,coop_world::NativeDogReferenceKind kind,u16& id) {
        return resolve_dog_navigation(scope,life,kind,id);
    };
    return dog && coop_world::inspect_native_spawn(bundle,M_SPAWN,SPAWN_VERSION,65535,identity) &&
        coop_world::validate_native_dog_state(bundle.native,identity.state_offset+2,identity.state_end,identity.script_version,nullptr,&layout) &&
        coop_world::read_dog_navigation(bundle.native,layout,bundle.navigation_lives,resolve,navigation,nullptr) &&
        dog_navigation_matches(*dog,navigation);
}
static u16 g_debug_watch_release = 0;
static u16 g_kept_corpses[64];
static unsigned g_kept_corpse_count = 0;

void coop_debug_watch_release(u16 id)
{
    g_debug_watch_release = id;
}

void coop_keep_map_corpse(u16 id)
{
    if (!id) return;
    for (unsigned i = 0; i < g_kept_corpse_count; ++i)
        if (g_kept_corpses[i] == id) return;
    if (g_kept_corpse_count < sizeof(g_kept_corpses) / sizeof(g_kept_corpses[0]))
        g_kept_corpses[g_kept_corpse_count++] = id;
}

bool coop_map_corpse_kept(u16 id)
{
    for (unsigned i = 0; i < g_kept_corpse_count; ++i)
        if (g_kept_corpses[i] == id) return true;
    return false;
}

void coop_debug_release_site(const char* site, u16 id, const char* section)
{
    if (!id || id != g_debug_watch_release) return;
    Msg("[COOP-DBG] release site=%s id=%u section=%s", site ? site : "?", unsigned(id), section ? section : "?");
}

static bool retire_offmap_object(const coop_world::Scope& scope,uint32_t life,uint32_t parent)
{
    if(!loaded_registry || !materialization_sealed || !g_pGameLevel || !Level().Server || !ai().get_alife() ||
        loaded_registry!=&ai().alife().objects() || offline_gate.allowed(loaded_registry))return false;
    u16 id=65535,owner=65535;u32 expected=0,parent_life=0;
    if(!loaded_bindings.dormant_map_entity(scope,life,id,expected) || coop_world_object_life(id)!=expected ||
        (parent && (!loaded_bindings.dormant_map_entity(scope,parent,owner,parent_life) || coop_world_object_life(owner)!=parent_life)))return false;
    auto* native=loaded_registry->object(id,true);
    if(!native || native->ID_Parent!=owner || !native->children.empty() || native->m_bOnline ||
        smart_cast<CSE_ALifeCreatureActor*>(native) || Level().Server->ID_to_entity(id) || Level().Objects.net_Find(id) ||
        !ai().game_graph().valid_vertex_id(native->m_tGraphID) || !ai().alife().graph().actor() ||
        ai().game_graph().vertex(native->m_tGraphID)->level_id()==ai().game_graph().vertex(ai().alife().graph().actor()->m_tGraphID)->level_id())return false;
    auto after=loaded_bindings;
    if(!after.retire_offmap(scope,life,expected,owner))return false;
    coop_debug_release_site("retire-offmap", id, native->s_name.c_str());
    const_cast<CALifeSimulator&>(ai().alife()).release(native,true);
    if(loaded_registry->object(id,true))return false;
    loaded_bindings=std::move(after);return true;
}
bool coop_world_apply_root_spawn_plan(const coop_world::Scope& scope,const coop_world::RootSpawnReplayPlan& plan)
{
    if(!(plan.selected.checkpoint.scope==scope)||!plan.selected.checkpoint.valid()||
        plan.selected.head<plan.selected.checkpoint.base_sequence)return false;
    coop_world::SelectedBaseline target;target.checkpoint=plan.selected.checkpoint;target.rows=plan.selected.rows;
    std::vector<uint8_t> encoded;
    if(!coop_world::encode_selected_baseline(target,encoded))return false;
    if(!plan.squads.empty())return plan.squads.size()==1 && plan.selected.processed==1 && apply_squad_change(scope,plan.squads.front());
    if(!plan.boxes.empty())return plan.boxes.size()==1 && plan.selected.processed==1 && apply_storage_box(scope,plan.boxes.front());
    if(!plan.offmap_removals.empty()) {
        if(plan.offmap_removals.size()!=1 || plan.selected.processed!=1)return false;
        const auto& removed=plan.offmap_removals.front();return retire_offmap_object(scope,removed.first,removed.second);
    }
    if(!plan.private_removals.empty()) {
        if(plan.private_removals.size()!=1 || plan.selected.processed!=1)return false;
        const auto& row=plan.private_removals.front();
        return loaded_bindings.retire_private_equipment(scope,row.first,row.second);
    }
    if(!plan.ground_poses.empty()) {
        if(plan.ground_poses.size()!=plan.selected.processed)return false;
        for(bool preflight:{true,false})for(const auto& pose:plan.ground_poses)if(!apply_ground_pose(scope,pose,preflight)) {
            Msg("! coop inventory ground pose rejected life=%u graph=%u node=%u preflight=%u",pose.life,pose.graph,pose.node,unsigned(preflight));
            return false;
        }
        return true;
    }
    if(!plan.inventory_contents.empty()) {
        if(plan.inventory_contents.size()!=plan.selected.processed)return false;
        for(bool preflight:{true,false})for(const auto& entry:plan.inventory_contents)
            if(!apply_inventory_contents(scope,entry.first,entry.second,preflight))return false;
        return true;
    }
    if(!plan.inventory_moves.empty())return plan.inventory_moves.size()==1 && plan.selected.processed==1 &&
        apply_inventory_move(scope,plan.inventory_moves.front());
    if(!plan.ground_presence.empty())return plan.ground_presence.size()==1 && plan.selected.processed==1 &&
        apply_ground_presence(scope,plan.ground_presence.front());
    if(!plan.inventory_births.empty())return plan.inventory_births.size()==1 && plan.selected.processed==1 &&
        create_inventory_birth(scope,plan.inventory_births.front());
    if(!plan.stalker_births.empty())return plan.stalker_births.size()==1 && plan.selected.processed==1 &&
        create_stalker_birth(scope,plan.stalker_births.front());
    if(!plan.retirements.empty())return plan.retirements.size()==1 && plan.selected.processed==1 &&
        begin_bound_retirement(plan.selected.checkpoint,plan.retirements.front());
    if(!plan.presence.empty())return plan.presence.size()==1 && plan.selected.processed==1 &&
        apply_stalker_presence(plan.selected.checkpoint,plan.presence.front());
    for(const auto& bundle:plan.repeated) {
        if(bundle.descriptor.state.section==1 && !coop_world_verify_dog_navigation(scope,bundle))return false;
    }
    for(const auto& event:plan.stalkers)if(!coop_stalker_view::apply_vitals(scope,event,true))return false;
    for(const auto life:plan.removed_offline)if(!coop_world_retire_offline(scope,life,true))return false;
    if(!plan.offline.empty() && (!plan.removed_roots.empty() || !coop_world_queue_root_removals(scope,plan.offline,true,{},true)))return false;
    if(!plan.removed_roots.empty()&&!coop_world_queue_root_removals(scope,plan.removed_roots,true,plan.actor_pickups))return false;
    std::set<uint32_t> lives;std::set<uint16_t> ids;
    for(const auto& spawn:plan.spawns) {
        const auto& d=spawn.descriptor;
        const auto row=std::find_if(target.rows.begin(),target.rows.end(),[&](const coop_world::SelectedState& s){return s.life==d.state.life;});
        if((d.state.section!=1&&d.state.section!=2)||row==target.rows.end()||row->section!=d.state.section||row->parent_life!=d.state.parent_life||
            (d.state.parent_life && !plan.spawn_owners.count(d.state.parent_life))||
            !lives.insert(d.state.life).second||!ids.insert(d.host_id).second||!coop_world::encode_spawn_bundle(spawn,encoded))return false;
        // This writer does not reorder ownership transitions of newborn lives.
        for(const auto& parent:plan.selected.parents)if(parent.before.life==d.state.life)return false;
    }
    for(const auto& drop:plan.actor_drops)
        if(!loaded_bindings.release_private_medkit(scope,drop.first,drop.second.first))return false;
    for(const auto& event:plan.stalkers)if(!coop_stalker_view::apply_vitals(scope,event,false))return false;
    for(const auto life:plan.removed_offline)if(!coop_world_retire_offline(scope,life,false))return false;
    for(const auto& activation:plan.activations)
        if(!coop_world_materialize_mirror_root(plan.selected.checkpoint,activation,65535,true))return false;
    for(const auto& spawn:plan.spawns)
        if(!coop_world_materialize_mirror_root(plan.selected.checkpoint,spawn,
            spawn.descriptor.state.parent_life?plan.spawn_owners.at(spawn.descriptor.state.parent_life):65535))return false;
    // Scalars and poses may have changed in the same window after Spawn.
    // A pure stalker phase has already applied and verified its own writes.
    // Repositioning every mutant and physical item here costs a physics update
    // per unrelated health change and can starve the journal acknowledgement.
    const bool only_stalkers=!plan.stalkers.empty() && plan.selected.processed==plan.stalkers.size();
    if(!only_stalkers && !coop_world_apply_selected_plan(scope,plan.selected))return false;
    if(!plan.offline.empty())return coop_world_queue_root_removals(scope,plan.offline,false,{},true);
    return plan.removed_roots.empty()||coop_world_queue_root_removals(scope,plan.removed_roots,false,plan.actor_pickups);
}
bool coop_apply_killer(CGameObject* corpse,const std::string& killer)
{
    luabind::functor<bool> apply;
    return ai().script_engine().functor("ui_coop_character_create.apply_killer",apply) && apply(corpse->ID(),killer.c_str());
}
bool coop_world_apply_selected_plan(const coop_world::Scope& scope,const coop_world::SelectedReplayPlan& plan)
{
    if(!(plan.checkpoint.scope==scope))return false;
    coop_world::SelectedBaseline target;target.checkpoint=plan.checkpoint;
    if(plan.state_write_indices.empty())target.rows=plan.rows;
    else {
        target.rows.reserve(plan.state_write_indices.size());
        for(const size_t i:plan.state_write_indices) {
            if(i>=plan.rows.size())return false;
            target.rows.push_back(plan.rows[i]);
        }
    }
    auto before=target;
    if(!coop_world_parent_preflight(scope,plan.parents))return false;
    std::set<uint32_t> parent_lives;
    for(const auto& t:plan.parents)if(parent_lives.insert(t.before.life).second) {
        auto row=std::find_if(before.rows.begin(),before.rows.end(),[&](const coop_world::SelectedState& r){return r.life==t.before.life;});
        coop_world::SelectedState actual;
        if(row==before.rows.end() || !coop_world_read_loaded_state(scope,t.before,actual))return false;
        *row=actual;
    }
    std::vector<CGameObject*> deaths;
    std::set<u32> lives;
    for(const auto& transition:plan.deaths) {
        if(!lives.insert(transition.life).second)return false;
        auto found=std::find_if(before.rows.begin(),before.rows.end(),[&](const coop_world::SelectedState& row){return row.life==transition.life;});
        if(found==before.rows.end() || found->section!=1 || !found->dead || !found->valid())return false;
        const auto& event=transition.at_death;
        if(event.life!=transition.life || event.section!=1 || !event.dead || !event.valid() || event.level_death!=found->level_death || event.game_death!=found->game_death)return false;
        u16 local=65535;coop_world::SelectedState actual;
        if(!coop_world_resolve(scope,transition.life,local) || !coop_world_read_loaded_state(scope,*found,actual) || actual.dead || actual.health<=0)return false;
        auto* object=smart_cast<CGameObject*>(Level().Objects.net_Find(local));
        if(!coop_mirror_dog_death(object,found->health,found->game_death,true))return false;
        deaths.push_back(object);
        // Preflight final positions and all other fields against still-live physics.
        found->health=actual.health;found->dead=0;found->level_death=0;found->game_death=0;
    }
    std::vector<uint8_t> preflight,bytes;
    if(!coop_world::encode_selected_baseline(before,preflight) || !coop_world::encode_selected_baseline(target,bytes) ||
        !coop_world_apply_loaded_scalars(scope,preflight,true) || !coop_world_apply_loaded_poses(scope,preflight,true))return false;
    for(size_t i=0;i<plan.deaths.size();++i) {
        const auto life=plan.deaths[i].life;
        const auto found=std::find_if(target.rows.begin(),target.rows.end(),[&](const coop_world::SelectedState& row){return row.life==life;});
        if(!coop_mirror_dog_death(deaths[i],found->health,found->game_death,false))return false;
        if (!coop_apply_killer(deaths[i],plan.deaths[i].killer)) return false;
        local_mutant_ragdoll.insert(plan.deaths[i].life);
        Msg("* coop mutant corpse local life=%u",plan.deaths[i].life);
    }
    for(const auto& t:plan.parents)if(!coop_world_parent_runtime(scope,t,true))return false;
    if(!coop_world_apply_loaded_scalars(scope,bytes,false,false) || !coop_world_apply_loaded_poses(scope,bytes,false,false))return false;
    if(!plan.parents.empty()) { Msg("* coop parent applied=%u verified=1 owner_callbacks=0",unsigned(plan.parents.size()));FlushLog(); }
    if(!deaths.empty()) { Msg("* coop mirror death applied=%u verified=1 lua_callbacks=0",unsigned(deaths.size()));FlushLog(); }
    return true;
}

bool coop_world_apply_tail(const coop_world::Scope& scope,const std::vector<uint8_t>& bytes,const coop_world_wire::JournalRange& range)
{
    coop_world::SelectedBaseline baseline;
    coop_world::SelectedReplayPlan plan;
    coop_world::SelectedReplayFailure failure;
    if (!coop_world::decode_selected_baseline(bytes.data(),bytes.size(),baseline) ||
        !(baseline.checkpoint.scope==scope) || !coop_world::plan_selected_replay(baseline,range,plan,failure)) {
        Msg("! coop tail apply rejected error=%u sequence=%llu life=%u",unsigned(failure.error),(unsigned long long)failure.sequence,failure.life);
        FlushLog();return false;
    }
    // This is an application target, not a new snapshot: retain the original checkpoint.
    baseline.rows=std::move(plan.rows);
    std::vector<uint8_t> target;
    if (!coop_world::encode_selected_baseline(baseline,target) ||
        !coop_world_apply_loaded_scalars(scope,target,true) || !coop_world_apply_loaded_poses(scope,target,true)) return false;
    // All scalar/physics targets were checked before any write. A failed readback
    // still requires unloading this bootstrap world; no rollback or ACK is claimed.
    if (!coop_world_apply_loaded_scalars(scope,target,false) || !coop_world_apply_loaded_poses(scope,target,false)) return false;
    Msg("* coop tail applied snapshot=%llu base=%llu head=%llu records=%u changed=%u verified=1 applied=1 continuous=0",
        (unsigned long long)range.checkpoint.snapshot_id,(unsigned long long)range.checkpoint.base_sequence,
        (unsigned long long)range.head,unsigned(plan.processed),unsigned(plan.changed));
    FlushLog();return true;
}
bool coop_world_start()
{
    if (!allocated || !offline_gate.prepare()) return false;
    if (!mirror_audit.prepare()) { offline_gate.cancel_pending(); return false; }
    mutation_audit.reset();
    started = true;
    string_path command; xr_sprintf(command, "start server(%s/single/alife/load)", basename);
    Console->Execute(command);
    return true;
}
void coop_world_binding_status(const coop_world::Scope& scope,bool shared_ready)
{
    if (!loaded_bindings.active()) return;
    const auto keys = loaded_bindings.common_keys(); unsigned live = 0;
    for (auto key:keys) { u16 local = 65535; if (coop_world_resolve(scope,key,local)) ++live; }
    Msg("* coop bindings records=%u observed=%u complete=%u common=%u live=%u unavailable=%u common_world=%u",
        static_cast<unsigned>(loaded_bindings.size()),static_cast<unsigned>(loaded_bindings.observed()),
        loaded_bindings.complete()?1:0,static_cast<unsigned>(keys.size()),live,static_cast<unsigned>(keys.size())-live,unsigned(shared_ready));
    const auto online = loaded_bindings.online_keys(); unsigned local_online=0,unresolved=0;
    for (auto key:online) {
        u16 local=65535;
        if (!coop_world_resolve(scope,key,local)) { ++unresolved; continue; }
        auto* object=loaded_registry->object(local,true);
        if (object && object->m_bOnline) ++local_online;
    }
    Msg("* coop materialization planned=%u local_online=%u unresolved=%u applied=%u failed=%u switch_policy=host_snapshot",
        static_cast<unsigned>(online.size()),local_online,unresolved,materialization_sealed?1:0,materialization_failed?1:0);
    coop_world::MirrorAudit::Counts counts{};
    if (mirror_audit.snapshot(loaded_registry,counts)) {
        report_stalker_audit(counts);
        report_mutation_audit();
        Msg("* coop mirror audit enforcement=offline_only switch=%llu scheduled=%llu think=%llu visibility=%llu memory=%llu spawn_root=%llu spawn_attached=%llu release=%llu scheduled_blocked=%llu",
            counts[0],counts[1],counts[2],counts[3],counts[4],counts[5],counts[6],counts[7],counts[8]);
    }
    FlushLog();
}
void coop_world_audit_work(const CALifeObjectRegistry& registry, coop_world::MirrorWork work)
{
    mirror_audit.record(&registry,work);
}
void coop_world_registry_unloaded(const CALifeObjectRegistry& registry)
{
    if (journal_registry==&registry) coop_world_journal_end();
    coop_world::MirrorAudit::Counts counts{};
    if (mirror_audit.snapshot(&registry,counts)) {
        report_stalker_audit(counts);
        report_mutation_audit();
        Msg("* coop mirror audit final enforcement=offline_only switch=%llu scheduled=%llu think=%llu visibility=%llu memory=%llu spawn_root=%llu spawn_attached=%llu release=%llu scheduled_blocked=%llu",
            counts[0],counts[1],counts[2],counts[3],counts[4],counts[5],counts[6],counts[7],counts[8]);
    }
    if (mirror_audit.detach(&registry)) Msg("* coop mirror audit detached on world unload");
    if (loaded_registry==&registry) {
        mirror_stalker_exit={};mirror_retirement={};personal_roots.clear();mirror_root_removals.clear();mirror_removal_scope={};
        local_mutant_ragdoll.clear();mutant_corpse_watch.clear();stalker_corpse_seen.clear();stalker_corpse_settled.clear();
        loaded_bindings.clear();
        loaded_registry = nullptr;
        started = false;
    }
    offline_gate.unload(&registry);
}
void coop_world_registry_created(const CALifeObjectRegistry& registry)
{
    if (offline_gate.attach(&registry))
        Msg("* coop mirror audit attached=%u enforcement=offline_only",mirror_audit.attach(&registry)?1:0);
}
bool coop_world_scheduled_allowed(const CALifeObjectRegistry& registry)
{
    return offline_gate.allowed(&registry);
}
bool coop_world_block_root_spawn(const CALifeObjectRegistry& registry,u16 parent,coop_world::RootSpawnPurpose purpose,LPCSTR section)
{
    if (parent!=65535 || offline_gate.allowed(&registry)) return false;
    if (purpose==coop_world::RootSpawnPurpose::PersonalContainer && section &&
        (!xr_strcmp(section,"hidden_box") || !xr_strcmp(section,"inv_backpack"))) {
        mirror_audit.record(&registry,coop_world::MirrorWork::PersonalRootAllowed);
        return false;
    }
    mirror_audit.record(&registry,coop_world::MirrorWork::RootSpawnBlocked);
    return true;
}
bool coop_world_spawn_id_allowed()
{
    // Script spawn-graph cloning is never snapshot materialization or personal kit.
    // Keep the gate active through transport cleanup until registry unload.
    if (!offline_gate.active()) return true;
    mirror_audit.record_current(coop_world::MirrorWork::SpawnIdBlocked);
    return false;
}
bool coop_world_population_allowed()
{
    // Population scripts belong to the map authority. Keep the gate through
    // transport cleanup until the mirror registry has actually been unloaded.
    if (!offline_gate.active()) return true;
    mirror_audit.record_current(coop_world::MirrorWork::PopulationBlocked);
    return false;
}
bool coop_world_block_stalker_ai(CGameObject* object,coop_world::MirrorWork work)
{
    // One loaded map per process. Use the registry lifetime gate, not transport
    // state or the snapshot table (both can be cleared before deferred unload).
    if (!offline_gate.active() || !smart_cast<CAI_Stalker*>(object)) return false;
    mirror_audit.record_current(work);
    return true;
}
void coop_world_stalker_ran(coop_world::MirrorWork work)
{
    mirror_audit.record_current(work);
}
bool coop_world_block_monster_ai(CGameObject* object,coop_world::MirrorWork work)
{
    if (!offline_gate.active() || !smart_cast<CCustomMonster*>(object) || smart_cast<CAI_Stalker*>(object)) return false;
    mirror_audit.record_current(work);
    return true;
}
void coop_world_monster_ran(CGameObject* object,coop_world::MirrorWork work)
{
    if (smart_cast<CCustomMonster*>(object) && !smart_cast<CAI_Stalker*>(object))
        mirror_audit.record_current(work);
}
void coop_world_audit_mutation(coop_world::Mutation kind,const CSE_Abstract* object,
    u16 requested_parent,const char* section,const CALifeObjectRegistry* registry)
{
    if (!offline_gate.active()) return;
    if (!registry) registry=loaded_registry;
    const unsigned phase=!loaded_bindings.active()?2:(materialization_sealed?1:0);
    uint32_t life=0; unsigned bucket=0; bool bound=false,online=false;
    coop_world::ObjectDomain domain=coop_world::ObjectDomain::Invalid;
    // A server spawn may carry a provisional/recycled ID. Require pointer identity
    // before attributing a registry generation to the supplied object.
    if (registry && object && registry->object(object->ID,true)==object) {
        registry->coop_life_id(object->ID,life);
        bound=loaded_bindings.switch_target(object->ID,object->ID_Parent,life,domain,online);
    }
    if (bound && coop_world::common_domain(domain)) bucket=3;
    const CSE_Abstract* root=object;
    if (!root && registry && requested_parent!=65535) root=registry->object(requested_parent,true);
    std::set<u16> visited;
    while(root) {
        if (!visited.insert(root->ID).second) break;
        if (smart_cast<const CSE_ALifeCreatureActor*>(root)) { bucket=(root==object?1:2);break; }
        if (!registry || root->ID_Parent==65535) break;
        root=registry->object(root->ID_Parent,true);
    }
    if (!mutation_audit.record(kind,phase,bucket)) return;
    Msg("* coop mutation sample op=%s phase=%u bucket=%u id=%u parent=%u requested_parent=%u life=%u bound=%u domain=%u section=%s enforcement=observe",
        mutation_names[static_cast<unsigned>(kind)],phase,bucket,object?object->ID:65535,
        object?object->ID_Parent:65535,requested_parent,life,bound?1:0,static_cast<unsigned>(domain),
        section?section:(object?*object->s_name:"none"));
}
bool coop_world_protected_subtree(const CSE_Abstract* object,const CALifeObjectRegistry* registry)
{
    // Cleanup clears bindings before deferred world destruction. Never obstruct it.
    if (!object || !offline_gate.active() || !loaded_bindings.active()) return false;
    if (!registry) registry=loaded_registry;
    if (!registry) return false;
    // Preflight the whole ownership subtree BEFORE OnEvent/reject/recursion.
    // Otherwise a blocked child leaves Process_event_destroy's while loop stuck,
    // or an ALife release can partially remove its parent's children.
    std::vector<const CSE_Abstract*> pending{object};std::set<u16> visited;
    bool blocked=false;
    for(std::size_t i=0;i<pending.size();++i) {
        const auto* current=pending[i];
        if (!current) continue;
        if (!visited.insert(current->ID).second) { blocked=true;break; }
        uint32_t life=0;coop_world::ObjectDomain domain=coop_world::ObjectDomain::Invalid;
        if (registry->object(current->ID,true)==current && registry->coop_life_id(current->ID,life) &&
            loaded_bindings.life_domain(current->ID,life,domain) && coop_world::common_domain(domain)) {
            blocked=true;break;
        }
        for(auto id:current->children) pending.push_back(registry->object(id,true));
        if (pending.size()>65535) { blocked=true;break; }
    }
    return blocked;
}
bool coop_world_block_delete(const CSE_Abstract* object,const CALifeObjectRegistry* registry)
{
    const bool blocked=coop_world_protected_subtree(object,registry);
    if (blocked) mirror_audit.record_current(coop_world::MirrorWork::ProtectedDeleteBlocked);
    return blocked;
}
bool coop_world_block_ownership(const CSE_Abstract* object)
{
    const bool blocked=coop_world_protected_subtree(object,nullptr);
    if (blocked) mirror_audit.record_current(coop_world::MirrorWork::ProtectedOwnershipBlocked);
    return blocked;
}
bool coop_world_protected_target(const CSE_Abstract* object)
{
    // Damage belongs to the target life, not its inventory subtree: an actor
    // carrying a common item must still receive personal damage normally.
    if (!object || !offline_gate.active() || !loaded_bindings.active() || !loaded_registry) return false;
    uint32_t life=0;coop_world::ObjectDomain domain=coop_world::ObjectDomain::Invalid;
    if (loaded_registry->object(object->ID,true)!=object ||
        !loaded_registry->coop_life_id(object->ID,life) ||
        !loaded_bindings.life_domain(object->ID,life,domain) || !coop_world::common_domain(domain)) return false;
    return true;
}
bool coop_world_is_mirror_object(u16 id)
{
    if (!loaded_registry || !ai().get_alife() || loaded_registry != &ai().alife().objects()) return false;
    return coop_world_protected_target(loaded_registry->object(id,true));
}
bool coop_world_block_state(const CSE_Abstract* object)
{
    coop_world_capture_state_write(object);
    const bool blocked=coop_world_protected_target(object);
    if (blocked) mirror_audit.record_current(coop_world::MirrorWork::ProtectedStateBlocked);
    return blocked;
}
bool coop_world_block_local_state(CGameObject* object)
{
    coop_world_capture_local_write(object);
    // Reject stale/provisional runtime pointers before looking up the current server life.
    if (!object || !offline_gate.active() || !loaded_registry || !g_pGameLevel) return false;
    if (Level().Objects.net_Find(object->ID())!=object) return false;
    if (coop_return_pending(object->ID())) return true;
    return coop_world_block_state(loaded_registry->object(object->ID(),true));
}
bool coop_world_block_hit(const CSE_Abstract* object)
{
    const bool blocked=coop_world_protected_target(object);
    if (blocked) mirror_audit.record_current(coop_world::MirrorWork::ProtectedHitBlocked);
    return blocked;
}
bool coop_object_is_destroyable_prop(u16 id);
void coop_break_destroyable_prop(u16 id);
bool coop_world_destructible_target(const CSE_Abstract* object)
{
    if (!object) return false;
    if (smart_cast<const CSE_ALifeObjectBreakable*>(object)) return true;
    return coop_object_is_destroyable_prop(object->ID);
}
void coop_world_forward_break_hit(CSE_Abstract* object, float power, u8 hit_type)
{
    if (!object || !loaded_bindings.active()) return;
    const u32 life = loaded_bindings.host_life(object->ID);
    if (!life)
    {
        Msg("* coop break request missed id=%u", unsigned(object->ID));
        return;
    }
    Msg("* coop break request life=%u power=%.3f type=%u", life, power, unsigned(hit_type));
    coop_break_send(1, life, power, hit_type);
}
static bool g_break_from_network = false;
void coop_world_break_committed(CGameObject* object)
{
    if (!object || !ai().get_alife()) return;
    if (g_break_from_network && !coop_break_authority()) return;
    if (coop_break_authority())
    {
        u32 life = 0;
        if (!ai().alife().objects().coop_life_id(object->ID(), life) || !life)
        {
            Msg("* coop break skipped life id=%u", unsigned(object->ID()));
            return;
        }
        Msg("* coop break sent life=%u id=%u", life, unsigned(object->ID()));
        coop_break_send(2, life, 0.f, 0);
        return;
    }
    if (!loaded_bindings.active()) return;
    const u32 life = loaded_bindings.host_life(object->ID());
    if (!life)
    {
        Msg("* coop break report missed id=%u", unsigned(object->ID()));
        return;
    }
    Msg("* coop break report life=%u id=%u", life, unsigned(object->ID()));
    coop_break_send(2, life, 0.f, 0);
}
bool coop_world_apply_break(u32 life, float power, u8 hit_type, bool broken)
{
    if (!life || !g_pGameLevel || !ai().get_alife()) return false;
    u16 id = 65535;
    const auto& registry = ai().alife().objects();
    CSE_ALifeDynamicObject* server = nullptr;
    if (loaded_registry && offline_gate.active())
    {
        if (!coop_world_resolve(loaded_bindings.scope(), life, id))
        {
            Msg("* coop break missed life=%u", life);
            return false;
        }
        server = loaded_registry->object(id, true);
    }
    else if (!registry.coop_find_local(life, id))
    {
        Msg("* coop break missed life=%u", life);
        return false;
    }
    else server = registry.object(id, true);
    if (!server)
    {
        Msg("* coop break missed life=%u", life);
        return false;
    }
    if (broken)
    {
        if (coop_object_is_destroyable_prop(id))
        {
            g_break_from_network = true;
            coop_break_destroyable_prop(id);
            g_break_from_network = false;
            Msg("* coop break applied life=%u id=%u", life, unsigned(id));
            return true;
        }
    }
    auto* box = smart_cast<CSE_ALifeObjectBreakable*>(server);
    auto* object = smart_cast<CBreakableObject*>(Level().Objects.net_Find(id));
    if (!box)
    {
        Msg("* coop break missed life=%u", life);
        return false;
    }
    if (broken)
    {
        box->m_health = 0.f;
        if (object && !object->PPhysicsShell())
        {
            g_break_from_network = true;
            SHit strike;
            strike.power = 1.f;
            strike.hit_type = ALife::eHitTypeStrike;
            strike.dir.set(0.f, 1.f, 0.f);
            strike.impulse = 0.f;
            object->Hit(&strike);
            g_break_from_network = false;
        }
        Msg("* coop break applied life=%u id=%u", life, unsigned(id));
        return true;
    }
    if (!object || hit_type >= ALife::eHitTypeMax || !std::isfinite(power) || power < 0.f || power > 10000.f)
    {
        Msg("* coop break missed life=%u", life);
        return false;
    }
    SHit hit;
    hit.power = power;
    hit.hit_type = ALife::EHitType(hit_type);
    hit.dir.set(0.f, 1.f, 0.f);
    hit.impulse = 0.f;
    object->Hit(&hit);
    Msg("* coop break hit life=%u id=%u power=%.3f type=%u", life, unsigned(id), power, unsigned(hit_type));
    return true;
}
bool coop_world_block_ammo_transfer(const CSE_Abstract* receiver,const CSE_Abstract* source)
{
    const bool blocked=coop_world_protected_target(receiver) || coop_world_protected_subtree(source,nullptr);
    if (blocked) mirror_audit.record_current(coop_world::MirrorWork::ProtectedAmmoTransferBlocked);
    return blocked;
}
bool coop_world_block_attached_spawn(const CALifeObjectRegistry& registry,u16 parent)
{
    if (parent==65535 || !offline_gate.active() || !loaded_bindings.active()) return false;
    std::set<u16> visited;
    while(parent!=65535) {
        if (!visited.insert(parent).second) break;
        const auto* owner=registry.object(parent,true);
        if (!owner) return false;
        uint32_t life=0;coop_world::ObjectDomain domain=coop_world::ObjectDomain::Invalid;
        if (registry.coop_life_id(parent,life) && loaded_bindings.life_domain(parent,life,domain) &&
            coop_world::common_domain(domain)) {
            mirror_audit.record_current(coop_world::MirrorWork::AttachedSpawnBlocked);
            return true;
        }
        parent=owner->ID_Parent;
    }
    return false;
}
bool coop_break_piece_spawn(const CSE_Abstract* object);
bool coop_world_block_server_spawn(const CSE_Abstract* object,u16 effective_parent)
{
    if (!object || !offline_gate.active()) return false;
    // Only fresh decoded objects reach this helper. Existing snapshot/personal
    // ALife objects materialize through tpExistedEntity, never this permission.
    if (effective_parent==65535) {
        // Wooden splinters are local FX of a box this machine is already breaking.
        // They are not A-Life and are not sent to the other player.
        if (coop_break_piece_spawn(object)) return false;
        mirror_audit.record_current(coop_world::MirrorWork::ServerRootBlocked);
        return true;
    }
    if (!loaded_bindings.active() || !loaded_registry) return false;
    // An online owner's bolt is runtime inventory infrastructure, not new ALife loot.
    // Do not infer this permission from a section name, packet flags or a supplied ID.
    std::set<u16> visited;
    u16 parent=effective_parent;
    while (parent!=65535 && visited.insert(parent).second) {
        const auto* owner=loaded_registry->object(parent,true);
        if (!owner) return false;
        if (coop_world_protected_target(owner)) {
            if (smart_cast<const CSE_ALifeItemBolt*>(object)) {
                mirror_audit.record_current(coop_world::MirrorWork::ServerBoltAllowed);
                return false;
            }
            mirror_audit.record_current(coop_world::MirrorWork::ServerSpawnBlocked);
            return true;
        }
        parent=owner->ID_Parent;
    }
    return false;
}
bool coop_world_personal_root(const CALifeObjectRegistry& registry,CSE_ALifeDynamicObject* root,CSE_ALifeDynamicObject* object)
{
    if (loaded_registry!=&registry || !root || !object) return false;
    uint32_t life=0;
    if (registry.object(root->ID,true)!=root || !registry.coop_life_id(root->ID,life)) return false;
    const auto found=personal_roots.find(root->ID);
    if (found==personal_roots.end() || found->second!=life) return false;
    // A common child must not borrow the local permission of its new container.
    coop_world::ObjectDomain domain=coop_world::ObjectDomain::Invalid;
    uint32_t object_life=0;
    if (registry.object(object->ID,true)!=object || !registry.coop_life_id(object->ID,object_life)) return false;
    return !loaded_bindings.life_domain(object->ID,object_life,domain) || !coop_world::common_domain(domain);
}
CSE_Abstract* coop_world_create_personal_container(u16 source_id,LPCSTR section,const Fvector& position,u32 level_vertex,u32 game_vertex)
{
    if (!ai().get_alife() || !Actor() || !section || !_valid(position)) return nullptr;
    auto& alife=const_cast<CALifeSimulator&>(ai().alife());
    const auto& registry=ai().alife().objects();
    auto* source=registry.object(source_id,true);
    auto* actor=alife.graph().actor();
    if (!source || !actor || actor->ID!=Actor()->ID() || source->ID_Parent!=actor->ID ||
        coop_world_protected_subtree(source,&registry)) return nullptr;
    const char* source_section=*source->s_name;
    const bool backpack=!xr_strcmp(section,"inv_backpack") && pSettings->line_exist(source_section,"kind") &&
        !xr_strcmp(pSettings->r_string(source_section,"kind"),"i_backpack");
    const bool hidden=!xr_strcmp(section,"hidden_box") && pSettings->line_exist(source_section,"script_binding") &&
        !xr_strcmp(pSettings->r_string(source_section,"script_binding"),"bind_container.bind");
    if (!backpack && !hidden) return nullptr;
    if (game_vertex>65535 || !ai().game_graph().valid_vertex_id(game_vertex) ||
        !ai().game_graph().valid_vertex_id(actor->m_tGraphID) ||
        ai().game_graph().vertex(game_vertex)->level_id()!=ai().game_graph().vertex(actor->m_tGraphID)->level_id()) return nullptr;
    const bool mirror=offline_gate.active();
    if (mirror && (loaded_registry!=&registry || !loaded_bindings.complete())) return nullptr;
    auto* created=alife.spawn_item(section,position,level_vertex,static_cast<GameGraph::_GRAPH_ID>(game_vertex),65535,true,coop_world::RootSpawnPurpose::PersonalContainer);
    if (!created) return nullptr;
    if (mirror) {
        uint32_t life=0;
        if (registry.object(created->ID,true)!=created || !registry.coop_life_id(created->ID,life)) {
            alife.release(created);return nullptr;
        }
        personal_roots[created->ID]=life;
        Msg("* coop personal_root created id=%u life=%u source=%u section=%s",created->ID,life,source_id,section);
    }
    return created;
}
bool coop_level_frozen_object(CSE_ALifeDynamicObject* object);
bool coop_world_handle_switch(const CALifeObjectRegistry& registry,CSE_ALifeDynamicObject* object)
{
    if (object && coop_level_frozen_object(object)) return true;
    if (offline_gate.allowed(&registry)) return false;
    if (!object) return true;
    // This hook runs on the client's main-thread scheduler. The active registry
    // gate survives transport cleanup; an absent table holds the world still.
    if (loaded_registry!=&registry || !loaded_bindings.complete()) return true;
    auto* root=object;
    std::set<u16> owners;
    while (root) {
        if (!owners.insert(root->ID).second) return true;
        if (smart_cast<CSE_ALifeCreatureActor*>(root)) return false;
        if (coop_world_personal_root(registry,root,object)) return false;
        if (root->ID_Parent==65535) break;
        root=registry.object(root->ID_Parent,true);
    }
    uint32_t life=0;coop_world::ObjectDomain domain=coop_world::ObjectDomain::Invalid;bool online=false;
    if (!registry.coop_life_id(object->ID,life) ||
        !loaded_bindings.switch_target(object->ID,object->ID_Parent,life,domain,online)) return true;
    if (domain==coop_world::ObjectDomain::Personal) return false;
    if (!coop_world::common_domain(domain) || !online || object->m_bOnline || object->ID_Parent!=65535 ||
        materialization_sealed || materialization_failed) return true;

    // Native group/trader switching recursively spawns members and inventory.
    // Check the whole closure before invoking it; none may escape the host plan.
    std::vector<u16> pending{object->ID};std::set<u16> checked;
    bool valid=true;
    const auto* actor=ai().alife().graph().actor();
    if (!actor || !ai().game_graph().valid_vertex_id(actor->m_tGraphID)) valid=false;
    for(std::size_t i=0;valid && i<pending.size();++i) {
        const auto id=pending[i];if (!checked.insert(id).second) continue;
        auto* current=registry.object(id,true);
        if (!current || !registry.coop_life_id(id,life) ||
            !loaded_bindings.switch_target(id,current->ID_Parent,life,domain,online) ||
            !coop_world::common_domain(domain) || !online) { valid=false;break; }
        if (current->ID_Parent==65535 && (!ai().game_graph().valid_vertex_id(current->m_tGraphID) ||
            ai().game_graph().vertex(current->m_tGraphID)->level_id()!=ai().game_graph().vertex(actor->m_tGraphID)->level_id())) {
            valid=false;break;
        }
        pending.insert(pending.end(),current->children.begin(),current->children.end());
        auto* group=smart_cast<CSE_ALifeOnlineOfflineGroup*>(current);
        if (group) for(const auto& member:group->squad_members()) {
            if (!member.second) { valid=false;break; }
            pending.push_back(member.first);
        }
        if (pending.size()>131070) { valid=false;break; }
    }
    if (!valid) {
        materialization_failed=true;
        Msg("! coop materialization closure rejected id=%u section=%s",object->ID,*object->s_name);
        FlushLog();return true;
    }
    object->switch_online();
    return true;
}
bool coop_world_ready()
{
    return g_pGameLevel && g_pGameLevel->bReady && Level().Server && Actor() &&
        Level().game_configured && Device.dwPrecacheFrame == 0 && !load_screen_renderer.b_registered;
}

bool coop_character_can_apply() { return coop_world_ready() && !Device.Paused(); }
u32 coop_character_time() { return Device.dwTimeGlobal; }

int coop_character_economy()
{
    luabind::functor<int> fn;
    return ai().script_engine().functor("ui_coop_character_create.economy", fn) ? fn() : 0;
}
int coop_character_lookup(const char* identity, coop_character_wire::Profile& profile)
{
    luabind::functor<LPCSTR> fn;
    if (!ai().script_engine().functor("ui_coop_character_create.lookup", fn)) return -1;
    const char* value = fn(identity);
    if (!value || !*value) return 0;
    return coop_character_wire::unhex(value, profile) ? 1 : -1;
}
bool coop_character_validate(const coop_character_wire::Choice& c, const char* level, coop_character_wire::Profile& p)
{
    luabind::functor<bool> fn;
    luabind::functor<Fvector> position;
    luabind::functor<int> cash;
    if (!ai().script_engine().functor("ui_coop_character_create.validate", fn) ||
        !ai().script_engine().functor("ui_coop_character_create.spawn_position", position) ||
        !ai().script_engine().functor("ui_coop_character_create.money", cash) ||
        !fn(c.name, c.faction, c.spawn, c.icon, c.gear, level)) return false;
    Fvector v = position(c.spawn);
    p.choice = c; xr_strcpy(p.level, level); p.x = v.x; p.y = v.y; p.z = v.z; p.yaw = 0; p.returning = false;
    p.money = float(cash(c.faction));
    auto wire = coop_character_wire::encode(p); coop_character_wire::Profile checked;
    return coop_character_wire::decode(wire.data(), wire.size(), checked);
}
bool coop_character_store(const char* identity, const coop_character_wire::Profile& p)
{
    luabind::functor<bool> fn;
    if (!ai().script_engine().functor("ui_coop_character_create.store", fn)) return false;
    const auto value = coop_character_wire::hex(p);
    return fn(identity, value.c_str());
}
// Same online-parent factory as alife():create(section,...,actor:id()).
CSE_Abstract* coop_spawn_initialized(CALifeSimulator*,LPCSTR,const Fvector&,u32,GameGraph::_GRAPH_ID,ALife::_OBJECT_ID,
    const CALifeSimulatorBase::SpawnInitializer&);
CSE_Abstract* CALifeSimulator__spawn_item2(CALifeSimulator*,LPCSTR,const Fvector&,u32,GameGraph::_GRAPH_ID,ALife::_OBJECT_ID);
extern void random_dir(Fvector& target,const Fvector& source,float dispersion);
namespace coop_shot
{
bool cartridge_counts(const coop_world::EquipmentReceipt& receipt,std::map<std::string,unsigned>& counts)
{
    const auto& gear=receipt.contents;
    if(gear.form==coop_world::InventoryForm::AmmoBox) {
        if(gear.quantity)counts[receipt.item.section]+=gear.quantity;
        return true;
    }
    if(gear.form!=coop_world::InventoryForm::Weapon)return true;
    if(receipt.has_magazines) {
        if(!receipt.magazines_valid())return false;
        for(const auto* mag:{&gear.main,&gear.secondary}) {
            const bool grenade=(mag==&gear.main)==gear.grenade_mode;
            const auto& types=grenade?receipt.grenades.types:receipt.bullets.types;
            for(const auto type:mag->rounds)++counts[types[type]];
        }
        return true;
    }
    const char* section=receipt.item.section.c_str();
    for(const auto* mag:{&gear.main,&gear.secondary}) {
        if(mag->rounds.empty())continue;
        const bool grenade=(mag==&gear.main)==gear.grenade_mode;
        const char* field=grenade?"grenade_class":"ammo_class";
        if(!pSettings->line_exist(section,field))return false;
        const char* classes=pSettings->r_string(section,field);
        for(const auto type:mag->rounds) {
            if(type>=_GetItemCount(classes))return false;
            string256 cartridge;_GetItem(classes,type,cartridge);
            if(!pSettings->section_exist(cartridge))return false;
            ++counts[cartridge];
        }
    }
    return true;
}
bool load_earned_weapon(const char* gear,const std::string& section,uint8_t ammo_type,const std::string& issued_ammo,Loadout& result)
{
    const auto* weapon=section.c_str();
    if (section.compare(0,4,"wpn_") || !pSettings->section_exist(weapon) ||
        !pSettings->line_exist(weapon,"ammo_mag_size") || !pSettings->line_exist(weapon,"ammo_class") ||
        !pSettings->line_exist(weapon,"fire_dispersion_base") || !pSettings->line_exist(weapon,"bullet_speed")) return false;
    std::string cartridge=issued_ammo;
    if(cartridge.empty()) {
        const auto* classes=pSettings->r_string(weapon,"ammo_class");
        if(ammo_type>=_GetItemCount(classes))return false;
        string256 name;_GetItem(classes,ammo_type,name);cartridge=name;
    }
    const char* ammo=cartridge.c_str();
    if (!pSettings->section_exist(ammo) || !pSettings->line_exist(ammo,"buck_shot")) return false;
    const int pellets=pSettings->r_s32(ammo,"buck_shot");
    const float rpm=pSettings->r_float(weapon,"rpm");
    if (pellets<1 || pellets>32 || !std::isfinite(rpm) || rpm<1 || rpm>6000) return false;
    luabind::functor<int> allowance;
    if (!ai().script_engine().functor("ui_coop_character_create.kit_rounds",allowance)) return false;
    const int available=allowance(gear,static_cast<const char*>(ammo));
    if (available<0 || available>65535) return false;
    result={section,ammo,unsigned(available),unsigned(60000.f/rpm),unsigned(pellets)};
    return true;
}
bool load_weapon(const char* gear,uint8_t slot,uint8_t ammo_type,Loadout& result)
{
    return load_earned_weapon(gear,kit_item(gear,slot),ammo_type,{},result);
}
bool launch(const Input& shot,const Loadout& loadout,u16 shooter,float x,float y,float z,std::vector<u32>& bullets)
{
    if (!g_pGameLevel || !journal_registry || journal_failed || !(authority_journal.scope()==shot.scope) ||
        !Level().Objects.net_Find(shooter)) return false;
    Fvector origin,direction,eye;
    origin.set(shot.origin[0],shot.origin[1],shot.origin[2]);
    direction.set(shot.direction[0],shot.direction[1],shot.direction[2]).normalize();
    const float height=origin.y-y;
    if (height<.1f || height>2.3f || (origin.x-x)*(origin.x-x)+(origin.z-z)*(origin.z-z)>1.44f) return false;
    eye.set(x,origin.y,z);
    Fvector offset;
    offset.sub(origin,eye);
    const float distance=offset.magnitude();
    collide::rq_result obstruction;
    if (distance>.025f && Level().ObjectSpace.RayPick(eye,offset.div(distance),distance,collide::rqtStatic,obstruction,nullptr)) return false;
    const char* weapon=loadout.weapon.c_str();
    const char* values=pSettings->r_string(weapon,"hit_power");
    const unsigned index=unsigned(egdMaster-g_SingleGameDifficulty);
    string64 power;
    _GetItem(values,_GetItemCount(values)>index ? index : 0,power);
    CCartridge cartridge;
    cartridge.Load(loadout.ammo.c_str(),shot.ammo_type,READ_IF_EXISTS(pSettings,r_float,weapon,"ap_modifier",1.f));
    const float speed=pSettings->r_float(weapon,"bullet_speed"), impulse=pSettings->r_float(weapon,"hit_impulse");
    const float range=pSettings->r_float(weapon,"fire_distance"),damage=float(atof(power));
    const float dispersion=deg2rad(pSettings->r_float(weapon,"fire_dispersion_base"))*cartridge.param_s.kDisp;
    const float drag=READ_IF_EXISTS(pSettings,r_float,weapon,"air_resistance_factor",1.f);
    if (!std::isfinite(speed) || speed<=0 || !std::isfinite(range) || range<=0 ||
        !std::isfinite(damage) || damage<=0 || !std::isfinite(impulse) || impulse<0 ||
        !std::isfinite(dispersion) || dispersion<0 || dispersion>=PI_DIV_2 ||
        !std::isfinite(drag) || drag<0 || loadout.projectiles!=unsigned(cartridge.param_s.buckShot)) return false;
    bullets.reserve(loadout.projectiles);
    for (unsigned i=0;i<loadout.projectiles;++i) {
        Fvector spread;
        random_dir(spread,direction,dispersion);
        bullets.push_back(Level().BulletManager().AddBullet(origin,spread,speed,damage,impulse,shooter,u16(-1),
            ALife::eHitTypeFireWound,range,cartridge,drag,false));
    }
    return true;
}
u32 dog_target(u16 id)
{
    if (!journal_registry || journal_failed || !g_pGameLevel || !Level().Server) return 0;
    auto* obj=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
    auto* entity=journal_registry->object(id,true);
    u32 life=0;
    if (!entity || !entity->m_bOnline || entity->ID_Parent!=u16(-1) || Level().Server->ID_to_entity(id)!=entity ||
        !obj || obj->getDestroy() || !obj->cast_entity_alive() || !obj->cast_entity_alive()->g_Alive() ||
        (coop_world::selected_kind(*obj->cNameSect())!=1 && !smart_cast<CAI_Stalker*>(obj)) || xr_strcmp(*obj->cNameSect(),*entity->s_name) ||
        !journal_registry->coop_life_id(id,life)) return 0;
    const auto row=std::find_if(parent_catalog.begin(),parent_catalog.end(),
        [&](const coop_world::SnapshotID& r){return r.life==life && r.local==id && r.online &&
            r.domain==coop_world::ObjectDomain::CommonCreature && r.section==*entity->s_name;});
    return row!=parent_catalog.end() && (!smart_cast<CAI_Stalker*>(obj) || coop_stalker_view::watched(id)==life) ? life : 0;
}
void note_source(CEntityAlive* victim,const SHit& hit)
{
    if (!victim || !g_pGameLevel || loaded_registry || !*victim->cNameSect() ||
        (coop_world::selected_kind(*victim->cNameSect())!=1 && !smart_cast<CAI_Stalker*>(victim))) return;
    luabind::functor<void> fn;
    if (ai().script_engine().functor("ui_coop_character_create.set_last_shooter",fn))
        fn(victim->ID(),hit.coop_shooter);
}
bool finish_death(CEntity* victim)
{
    if (!victim || victim->g_Alive() || victim->AlreadyDie() || !g_pGameLevel || loaded_registry ||
        !ai().get_alife() || !Level().Server || !*victim->cNameSect() || (coop_world::selected_kind(*victim->cNameSect())!=1 && !smart_cast<CAI_Stalker*>(victim))) return false;
    const u16 id=victim->ID();
    auto& sim=const_cast<CALifeSimulator&>(ai().alife());
    auto* entity=ai().alife().objects().object(id,true);
    const auto* creature=smart_cast<CSE_ALifeCreatureAbstract*>(entity);
    if (!creature || !entity->m_bOnline || Level().Server->ID_to_entity(id)!=entity ||
        Level().Objects.net_Find(id)!=victim || creature->get_killer_id()!=u16(-1)) return false;
    luabind::functor<LPCSTR> credit;
    if (!ai().script_engine().functor("ui_coop_character_create.take_kill_credit",credit)) return false;
    const char* identity=credit(id);
    if (!identity || !*identity) return false;
    Msg("* coop shot death victim=%u killer=%s",unsigned(id),identity);
    victim->set_death_time();
    // The remote character has no ALife entity. Notify the actual simulation
    // and squad, preserving the external killer stored with this corpse.
    sim.on_death(entity,nullptr);
    if (Level().Objects.net_Find(id)==victim && Level().Server->ID_to_entity(id)==entity && !victim->getDestroy())
        victim->Die(nullptr);
    return true;
}
}
namespace coop_harvest
{
static CGameObject* dead_mutant(u16 id)
{
    if(!g_pGameLevel || !Level().Server)return nullptr;
    auto* obj=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
    auto* alive=obj ? obj->cast_entity_alive() : nullptr;
    auto* server=Level().Server->ID_to_entity(id);
    if(!alive || alive->g_Alive() || !alive->AlreadyDie() || obj->getDestroy() || obj->H_Parent() ||
        !server || server->ID_Parent!=65535 || !smart_cast<CSE_ALifeMonsterBase*>(server) ||
        coop_world::selected_kind(*obj->cNameSect())!=1 || xr_strcmp(*server->s_name,*obj->cNameSect()))return nullptr;
    return obj;
}
uint32_t target(const coop_world::Scope& scope,u16 local)
{
    return loaded_registry && dead_mutant(local) ? loaded_bindings.inventory_owner(scope,local,coop_world_object_life(local)) : 0;
}
static std::string key(const char* identity){return std::string("pending_harvest/")+identity;}
bool mailbox(const char* identity,std::string& value)
{
    luabind::functor<LPCSTR> fn;
    if(!ai().script_engine().functor("ui_coop_character_create.lookup",fn))return false;
    const char* text=fn(key(identity).c_str());
    if(!text)return false;
    value=text;return value.size()<=2048;
}
bool acknowledge(const char* identity,const Frame& receipt)
{
    std::string stored;
    luabind::functor<bool> save;
    return mailbox(identity,stored) && stored==pack(receipt) && ai().script_engine().functor("ui_coop_character_create.store",save) &&
        save(key(identity).c_str(),"");
}
bool decide(const Frame& input,const char* identity,const char* gear,float x,float y,float z,bool crouched,u16 observer,Frame& result)
{
    if(!journal_registry || journal_failed || !(authority_journal.scope()==input.scope) || !g_pGameLevel || !Level().Server)return false;
    auto i=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& r){return r.life==input.life;});
    if(i==parent_catalog.end() || !i->online || i->parent!=65535 || i->domain!=coop_world::ObjectDomain::CommonCreature ||
       coop_world_object_life(i->local)!=i->life)return true;
    auto* body=dead_mutant(i->local);
    if(!body || journal_registry->object(i->local,true)!=Level().Server->ID_to_entity(i->local) || i->section!=*body->cNameSect())return true;
    Fvector center;body->Center(center);
    const float distance=center.distance_to_sqr(Fvector().set(x,y,z));
    if(!std::isfinite(distance) || distance>4.f || !coop_pickup::visible(x,y,z,crouched,observer,body))return true;
    luabind::functor<LPCSTR> fn;
    if(!ai().script_engine().functor("coop_mutant_harvest.decide",fn))return false;
    const std::string tool=std::to_string(input.knife)+":"+std::to_string(input.condition)+":"+(input.kit?"1":"0");
    const char* value=fn(unsigned(i->local),key(identity).c_str(),gear,tool.c_str(),input.data.c_str());
    if(!value)return false;
    if(!std::strcmp(value,"!"))return true;
    if(input.op==Op::Query){result.op=Op::Offer;result.data=value;return valid(result);}
    result.op=Op::Grant;
    return unpack(value,result);
}
bool show(uint16_t local,const std::string& stock,bool refused)
{
    luabind::functor<bool> fn;
    return ai().script_engine().functor("coop_mutant_harvest.offer",fn) && fn(unsigned(local),stock.c_str(),refused);
}
bool begin_grant(const Frame& grant)
{
    if(!loaded_registry || !Actor() || !g_pGameLevel)return false;
    luabind::functor<bool> fn;
    return ai().script_engine().functor("coop_mutant_harvest.deliver",fn) && fn(grant.data.c_str(),grant.knife,grant.condition);
}
int finish_grant()
{
    luabind::functor<int> fn;
    return ai().script_engine().functor("coop_mutant_harvest.verify",fn) ? fn() : -1;
}
}
namespace coop_pickup
{
uint32_t target(const coop_world::Scope& scope,uint16_t actor,uint16_t id,uint16_t from,uint32_t& owner)
{
    if (!loaded_registry || !g_pGameLevel || !Actor() || Actor()->ID()!=actor || !Actor()->g_Alive()) return 0;
    const bool box=from!=65535 && smart_cast<CInventoryBox*>(Level().Objects.net_Find(from));
    const auto life=loaded_bindings.pickup_item(scope,id,coop_world_object_life(id),from,coop_world_object_life(from),owner,box);
    if (!life) return 0;
    auto* obj=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
    auto* item=obj ? obj->cast_inventory_item() : nullptr;
    if (!item || obj->getDestroy() || !item->CanTake()) return 0;
    if (from==65535) return !obj->H_Parent() && !item->m_pInventory ? life : 0;
    if (!obj->H_Parent() || obj->H_Parent()->ID()!=from) return 0;
    return life;
}
bool retired(const Request& request)
{
    return loaded_bindings.retired(request.scope,request.life);
}
static std::string delivery_key(const char* identity)
{
    return std::string("pending_medkit/")+identity;
}
int load_delivery(const char* identity,Result& result)
{
    luabind::functor<LPCSTR> fn;
    if (!ai().script_engine().functor("ui_coop_character_create.lookup",fn)) return -1;
    const char* text=fn(delivery_key(identity).c_str());
    if (!text) return -1;
    return !*text ? 0 : unpack(text,result) ? 1 : -1;
}
static bool store_delivery(const char* identity,const char* text)
{
    luabind::functor<bool> fn;
    return ai().script_engine().functor("ui_coop_character_create.store",fn) && fn(delivery_key(identity).c_str(),text);
}
bool clear_delivery(const char* identity,const Result& result)
{
    Result saved;
    return load_delivery(identity,saved)==1 && saved==result && store_delivery(identity,"");
}
bool reserve_return(const char* identity,const Result& result)
{
    Result pending;
    return load_delivery(identity,pending)==0 && store_delivery(identity,pack(result).c_str());
}
bool finish_return_state(uint16_t local)
{
    luabind::functor<bool> finish;
    return ai().script_engine().functor("bind_item.finish_coop_drop",finish) && finish(local);
}
static void destroy_online(CSE_Abstract* entity)
{
    NET_Packet packet;
    packet.w_begin(M_EVENT);
    packet.w_u32(Level().timeServer());
    packet.w_u16(GE_DESTROY);
    packet.w_u16(entity->ID);
    Level().Server->Process_event_destroy(packet,entity->owner->ID,Level().timeServer(),entity->ID,nullptr);
}
static CGameObject* searchable_storage(u32 life,bool deposit)
{
    const auto parent=std::find_if(parent_catalog.begin(),parent_catalog.end(),
        [&](const coop_world::SnapshotID& r){return r.life==life;});
    if (parent==parent_catalog.end() ||
        !parent->online || parent->parent!=65535 || coop_world_object_life(parent->local)!=life) return nullptr;
    auto* server=journal_registry->object(parent->local,true);
    auto* body=smart_cast<CGameObject*>(Level().Objects.net_Find(parent->local));
    auto* owner=smart_cast<CInventoryOwner*>(body);
    auto* alive=body ? body->cast_entity_alive() : nullptr;
    if (!server || !server->m_bOnline || Level().Server->ID_to_entity(parent->local)!=server ||
        !body || body->getDestroy() || server->ID_Parent!=65535 || body->H_Parent()) return nullptr;
    if (auto* box=smart_cast<CInventoryBox*>(body))
        return parent->domain==coop_world::ObjectDomain::CommonOther && !box->closed() && (!deposit || box->can_take()) ? body : nullptr;
    return parent->domain==coop_world::ObjectDomain::CommonCreature && owner && alive && !alive->g_Alive() &&
        !owner->deadbody_closed_status() && (!deposit || owner->deadbody_can_take_status()) ? body : nullptr;
}
bool claim(const char* identity,float x,float y,float z,bool crouched,uint16_t observer,Result& result)
{
    const auto& request=result.request;
    if (!journal_registry || journal_failed || !(authority_journal.scope()==request.scope) || !g_pGameLevel || !Level().Server)
        return false;
    const auto row=std::find_if(parent_catalog.begin(),parent_catalog.end(),
        [&](const coop_world::SnapshotID& r){return r.life==request.life;});
    if (row==parent_catalog.end() || row->domain!=coop_world::ObjectDomain::CommonItem || !row->online ||
        parent_queue.pending_life(request.life) || moved_inventory.count(row->local)) return true;
    const u16 id=row->local;
    const u16 from=row->parent;
    if ((from==65535)!=(request.owner==0) || (request.owner && coop_world_object_life(from)!=request.owner)) return true;
    auto* entity=journal_registry->object(id,true);
    auto* obj=smart_cast<CGameObject*>(Level().Objects.net_Find(id));
    auto* item=obj ? obj->cast_inventory_item() : nullptr;
    auto* edible=item ? item->cast_eatable_item() : nullptr;
    const bool medical=coop_world::shared_consumable(row->section.c_str());
    if (!entity || !entity->m_bOnline || !entity->m_bALifeControl || !entity->owner || !entity->children.empty() ||
        entity->m_story_id!=u32(-1) || entity->m_spawn_story_id!=u32(-1) || entity->ID_Parent!=from ||
        Level().Server->ID_to_entity(id)!=entity || coop_world_object_life(id)!=request.life ||
        !item || obj->getDestroy() || !item->CanTake() || obj->cNameSect()!=entity->s_name ||
        (medical && (coop_world_tracked_medkit_life(id)!=request.life || !edible || edible->Empty()))) return true;
    CGameObject* target=obj;
    if (!request.owner) {
        if (obj->H_Parent() || item->m_pInventory) return true;
    } else {
        auto* body=searchable_storage(request.owner,false);
        if (!body || body->ID()!=from || obj->H_Parent()!=body) return true;
        auto* server=journal_registry->object(from,true);
        if (!equipment_stored(body,server,item,id)) return true;
        target=body;
    }
    Fvector center;
    target->Center(center);
    const float distance=center.distance_to_sqr(Fvector().set(x,y,z));
    if (!std::isfinite(distance) || distance>4.f) { result.outcome=Outcome::TooFar; return true; }
    if (!visible(x,y,z,crouched,observer,target)) {
        Msg("* coop pickup obstructed request=%u life=%u owner=%u",request.number,request.life,request.owner);
        return true;
    }
    result.outcome=Outcome::Granted;
    result.variant=coop_world::consumable_variant(*obj->cNameSect());
    result.condition=item->GetCondition();
    if(medical) {
        result.uses=edible->GetRemainingUses();result.max_uses=edible->GetMaxUses();
    } else {
        coop_world::EquipmentReceipt gear;
        if(!capture_inventory_seed(*entity,*obj,from,request.owner,gear.item) || !coop_read_inventory(*obj,request.life,gear.contents) ||
            !coop_read_magazines(*obj,gear) || !coop_world::encode_equipment(gear,result.equipment)) {result=Result{request};return true;}
    }
    Result pending;
    if (!result.valid() || load_delivery(identity,pending)!=0 || !store_delivery(identity,pack(result).c_str())) return false;
    // Synchronous server commit on the same thread as host pickup. A queued
    // GE_DESTROY by local ID could instead hit a reparented or recycled item.
    destroy_online(entity);
    if (journal_registry->object(id,true)==entity && coop_world_object_life(id)==request.life) {
        if (!clear_delivery(identity,result)) return false;
        result=Result{request};
        return true;
    }
    Msg("* coop pickup host commit life=%u request=%u uses=%u condition=%f",request.life,request.number,result.uses,result.condition);
    return !journal_failed;
}
static CSE_Abstract* spawn_equipment(const Result& result,CALifeSimulator& sim,const Fvector& pos,u32 node,
    GameGraph::_GRAPH_ID graph,u16 parent,bool authority)
{
    coop_world::EquipmentReceipt gear;
    if(!result.valid() || !coop_world::decode_equipment(result.equipment,result.request.life,gear) ||
        !pSettings->section_exist(gear.item.section.c_str()) || !Render->models_Exists(gear.item.visual.c_str()))return nullptr;
    const auto initialize=[&](CSE_ALifeDynamicObject& se) {
        auto* inventory=smart_cast<CSE_ALifeInventoryItem*>(&se);
        if(!inventory || !se.visual() || result.condition!=gear.contents.condition ||
            !prepare_inventory_addons(se,gear.contents))return false;
        auto seed=gear.item;
        if(authority && seed.original_owner) {
            auto* pda=smart_cast<CSE_ALifeItemPDA*>(&se);
            if(!pda)return false;
            const auto found=std::find_if(parent_catalog.begin(),parent_catalog.end(),[&](const coop_world::SnapshotID& row){
                return row.life==seed.original_owner && row.life==coop_world_object_life(row.local);
            });
            pda->m_original_owner=found!=parent_catalog.end()?found->local:65535;
            seed.original_owner=0;
        }
        if(!restore_inventory_seed(&se,seed,result.request.scope,0,65535))return false;
        inventory->m_fCondition=result.condition;se.visual()->set_visual(seed.visual.c_str());
        if(auto* ammo=smart_cast<CSE_ALifeItemAmmo*>(&se)) {
            if(gear.contents.form!=coop_world::InventoryForm::AmmoBox || ammo->m_boxSize!=gear.contents.capacity)return false;
            ammo->a_elapsed=gear.contents.quantity;
        }
        if(auto* weapon=smart_cast<CSE_ALifeItemWeapon*>(&se))weapon->a_elapsed=0;
        return true;
    };
    return coop_spawn_initialized(&sim,gear.item.section.c_str(),pos,node,graph,parent,initialize);
}
int wallet_amount(const Result& result)
{
    if(result.equipment.empty())return 0;
    coop_world::EquipmentReceipt gear;
    if(!coop_world::decode_equipment(result.equipment,result.request.life,gear))return -1;
    const char* section=gear.item.section.c_str();
    if(!pSettings->line_exist(section,"money_amount"))return 0;
    return wallet_roll(result.request,pSettings->r_string(section,"money_amount"));
}
bool spawn_grant(const Result& result,Grant& grant)
{
    if (!loaded_registry || !g_pGameLevel || !Actor() || !ai().get_alife() || !Level().Server) return false;
    auto& sim=const_cast<CALifeSimulator&>(ai().alife());
    const auto* actor=sim.graph().actor();
    if (!actor || actor->ID!=Actor()->ID() || !actor->m_bOnline) return false;
    const int cash=wallet_amount(result);
    if(cash<0)return false;
    if(cash){grant.cash=cash;return true;}
    auto* created=result.equipment.empty() ?
        CALifeSimulator__spawn_item2(&sim,coop_world::consumable_section(result.variant),Actor()->Position(),actor->m_tNodeID,actor->m_tGraphID,actor->ID) :
        spawn_equipment(result,sim,Actor()->Position(),actor->m_tNodeID,actor->m_tGraphID,actor->ID,false);
    if (!created || created->ID_Parent!=actor->ID) return false;
    grant={created->ID,created};
    return true;
}
int finish_grant(const Result& result,const Grant& grant)
{
    if(grant.cash) {
        if(!g_pGameLevel || !Actor() || grant.server || wallet_amount(result)!=grant.cash)return -1;
        auto* actor=Actor();
        const u32 before=actor->get_money();
        const u32 expected=u32(std::min<u64>(u64(before)+u32(grant.cash),UINT32_MAX));
        actor->lua_game_object()->GiveMoney(grant.cash);
        if(actor->get_money()!=expected)return -1;
        Msg("* coop cash credited request=%u life=%u amount=%d balance=%u",result.request.number,result.request.life,grant.cash,expected);
        return 1;
    }
    if (!grant.server || !g_pGameLevel || !Level().Server || !Actor() ||
        Level().Server->ID_to_entity(grant.local)!=grant.server || grant.server->ID_Parent!=Actor()->ID()) return -1;
    auto* obj=smart_cast<CGameObject*>(Level().Objects.net_Find(grant.local));
    if (!obj) return 0;
    auto* item=obj->cast_inventory_item();
    auto* edible=item ? item->cast_eatable_item() : nullptr;
    auto* server_item=smart_cast<CSE_ALifeInventoryItem*>(grant.server);
    if (!item || !server_item || obj->getDestroy() || (obj->H_Parent() && obj->H_Parent()!=Actor()))return -1;
    if(result.equipment.empty() && (!edible || coop_world::consumable_variant(*obj->cNameSect())!=result.variant ||
        edible->GetMaxUses()!=result.max_uses))return -1;
    if (!obj->H_Parent() || Actor()->inventory().get_object_by_id(grant.local)!=item) return 0;
    if(!result.equipment.empty()) {
        coop_world::EquipmentReceipt gear;
        if(!coop_world::decode_equipment(result.equipment,result.request.life,gear) || gear.item.section!=*obj->cNameSect() ||
            !coop_verify_magazines(*obj,gear) || !coop_restore_inventory(*obj,grant.server,gear.contents,true) || !coop_restore_inventory(*obj,grant.server,gear.contents,false))return -1;
        Msg("* coop pickup equipment verified section=%s source=%u local=%u",gear.item.section.c_str(),result.request.life,grant.local);
        return 1;
    }
    edible->SetRemainingUses(result.uses);
    item->SetCondition(result.condition);
    server_item->m_fCondition=result.condition;
    if (edible->GetRemainingUses()!=result.uses || item->GetCondition()!=result.condition) return -1;
    Msg("* coop pickup inventory verified life=%u local=%u owner=%u uses=%u condition=%f",
        result.request.life,unsigned(grant.local),unsigned(Actor()->ID()),result.uses,result.condition);
    return 1;
}
uint32_t personal_life(uint16_t local)
{
    return loaded_registry ? coop_world_object_life(local) : 0;
}
bool actor_owns(uint16_t actor,uint16_t local)
{
    if (!loaded_registry || !g_pGameLevel || !Actor() || Actor()->ID()!=actor) return false;
    auto* obj=Level().Objects.net_Find(local);
    return obj && obj->H_Parent()==Actor() && !obj->getDestroy();
}
bool read_personal(uint16_t actor,uint16_t local,uint32_t life,Result& receipt)
{
    if (!life || personal_life(local)!=life || !g_pGameLevel || !Level().Server || !Actor() ||
        Actor()->ID()!=actor || !Actor()->g_Alive()) return false;
    auto* entity=loaded_registry->object(local,true);
    auto* obj=smart_cast<CGameObject*>(Level().Objects.net_Find(local));
    auto* item=obj ? obj->cast_inventory_item() : nullptr;
    auto* edible=item ? item->cast_eatable_item() : nullptr;
    if (!entity || !entity->m_bOnline || !entity->owner || entity->ID_Parent!=actor ||
        Level().Server->ID_to_entity(local)!=entity || !entity->children.empty() ||
        !item || obj->getDestroy() || obj->H_Parent()!=Actor() ||
        item->m_pInventory!=&Actor()->inventory() || Actor()->inventory().get_object_by_id(local)!=item) return false;
    receipt.condition=item->GetCondition();
    if(!receipt.equipment.empty()) {
        coop_world::EquipmentReceipt gear;
        if(!coop_world::decode_equipment(receipt.equipment,receipt.request.life,gear) || gear.item.section!=*obj->cNameSect() ||
            !coop_read_inventory(*obj,receipt.request.life,gear.contents))return false;
        auto* persistent=smart_cast<CSE_ALifeInventoryItem*>(entity);
        if(!persistent || gear.item.visual!=*obj->cNameVisual() || persistent->m_upgrades.size()!=gear.item.upgrades.size())return false;
        for(size_t i=0;i<gear.item.upgrades.size();++i)if(gear.item.upgrades[i]!=*persistent->m_upgrades[i])return false;
        return coop_world::encode_equipment(gear,receipt.equipment) && receipt.valid();
    }
    if(!edible || coop_world::consumable_variant(*obj->cNameSect())!=receipt.variant)return false;
    receipt.uses=edible->GetRemainingUses();
    receipt.max_uses=edible->GetMaxUses();
    return receipt.valid();
}
bool withdraw(uint16_t local,uint32_t life,const Result& receipt)
{
    auto actual=receipt;
    if (!Actor() || !read_personal(Actor()->ID(),local,life,actual) || !(actual==receipt)) return false;
    destroy_online(Level().Server->ID_to_entity(local));
    return personal_life(local)!=life;
}
bool is_squad_section(const std::string& section)
{
    return !xr_strcmp(inventory_section_class(section),"ON_OFF_S");
}
bool is_storage_box(const coop_world::Scope& scope,uint32_t life)
{
    u16 local=65535;
    if(!g_pGameLevel || !loaded_registry || !coop_world_resolve(scope,life,local))return false;
    auto* box=smart_cast<CSE_ALifeInventoryBox*>(loaded_registry->object(local,true));
    coop_world::ObjectDomain domain;bool online=false;
    return box && box->ID_Parent==65535 && loaded_bindings.switch_target(local,65535,coop_world_object_life(local),domain,online) &&
        domain==coop_world::ObjectDomain::CommonOther;
}
uint32_t destination(const coop_world::Scope& scope,uint16_t id)
{
    if (!loaded_registry || !g_pGameLevel) return 0;
    const bool box=smart_cast<CInventoryBox*>(Level().Objects.net_Find(id))!=nullptr;
    return loaded_bindings.inventory_owner(scope,id,coop_world_object_life(id),box);
}
bool drop_site(float x,float y,float z,bool crouched,uint16_t observer,uint32_t owner,DropSite& site)
{
    if (!journal_registry || journal_failed || !g_pGameLevel || !ai().get_alife()) return false;
    if (owner) {
        auto* body=searchable_storage(owner,true);
        if (!body) return false;
        Fvector center;
        body->Center(center);
        if (center.distance_to_sqr(Fvector().set(x,y,z))>4.f || !visible(x,y,z,crouched,observer,body)) return false;
        auto* server=journal_registry->object(body->ID(),true);
        if (!coop_world_navigation_valid(server->m_tGraphID,server->m_tNodeID)) return false;
        const auto& pos=body->Position();
        site={pos.x,pos.y,pos.z,server->m_tNodeID,server->m_tGraphID,body->ID()};
        return true;
    }
    Fvector from,down;
    from.set(x,y+.45f,z);
    down.set(0,-1,0);
    collide::rq_result floor;
    if (!ai().level_graph().valid_vertex_position(from) ||
        !Level().ObjectSpace.RayPick(from,down,1.4f,collide::rqtStatic,floor,nullptr)) return false;
    from.y-=floor.range;
    const auto node=ai().level_graph().vertex_id(from);
    if (!ai().level_graph().valid_vertex_id(node) || !ai().level_graph().inside(node,from)) return false;
    const auto graph=ai().cross_table().vertex(node).game_vertex_id();
    if (!coop_world_navigation_valid(graph,node)) return false;
    site={from.x,from.y+.18f,from.z,node,graph};
    return true;
}
bool restore_returned_equipment(uint16_t local,const char* text)
{
    if(loaded_registry || loaded_bindings.active() || !g_pGameLevel || !ai().get_alife() || !Level().Server)return false;
    Result receipt;coop_world::EquipmentReceipt gear;
    if(!unpack(text,receipt) || !coop_world::decode_equipment(receipt.equipment,receipt.request.life,gear))return false;
    auto* runtime=smart_cast<CGameObject*>(Level().Objects.net_Find(local));
    auto* se=ai().alife().objects().object(local,true);
    if(!runtime || !se || Level().Server->ID_to_entity(local)!=se || !se->m_bOnline || !se->m_bALifeControl ||
        runtime->getDestroy() || gear.item.section!=*se->s_name || runtime->cNameSect()!=se->s_name)return false;
    return coop_verify_magazines(*runtime,gear) && coop_restore_inventory(*runtime,se,gear.contents,true) && coop_restore_inventory(*runtime,se,gear.contents,false);
}
bool publish_return(const char* identity,const Result& receipt,const DropSite& site)
{
    if (!journal_registry || journal_failed || !g_pGameLevel || !ai().get_alife() ||
        !coop_world_navigation_valid(site.graph,site.node)) return false;
    Result pending;
    luabind::functor<bool> commit;
    if (load_delivery(identity,pending)!=1 || !(receipt==pending) ||
        !ai().script_engine().functor("bind_item.commit_coop_drop",commit)) return false;
    auto& sim=const_cast<CALifeSimulator&>(ai().alife());
    const auto pos=Fvector().set(site.x,site.y,site.z);
    auto* created=receipt.equipment.empty() ?
        CALifeSimulator__spawn_item2(&sim,coop_world::consumable_section(receipt.variant),pos,site.node,site.graph,site.parent) :
        spawn_equipment(receipt,sim,pos,site.node,site.graph,site.parent,true);
    if (!created) return false;
    auto* item=smart_cast<CSE_ALifeInventoryItem*>(created);
    const auto id=created->ID;
    if(!receipt.equipment.empty() && item && created->ID_Parent==site.parent) {
        luabind::functor<bool> save;
        if(ai().script_engine().functor("bind_item.commit_equipment_return",save) &&
            save(unsigned(id),*created->s_name,delivery_key(identity).c_str(),pack(receipt).c_str())) {
            Msg("* coop return equipment registered section=%s life=%u source=%u parent=%u",*created->s_name,coop_world_object_life(id),receipt.request.life,unsigned(site.parent));
            return true;
        }
    }
    if (receipt.equipment.empty() && item && created->ID_Parent==site.parent &&
        commit(id,unsigned(receipt.uses),receipt.condition,delivery_key(identity).c_str(),pack(receipt).c_str())) {
        item->m_fCondition=receipt.condition;
        Msg("* coop return world item=%u life=%u source=%u uses=%u condition=%f parent=%u",unsigned(id),
            coop_world_object_life(id),receipt.request.life,unsigned(receipt.uses),receipt.condition,unsigned(site.parent));
        return true;
    }
    const auto* dynamic=journal_registry->object(id,true);
    if (dynamic && dynamic->m_bOnline && created->owner) destroy_online(created);
    else if (dynamic) sim.release(created,true);
    return false;
}
}
bool coop_main_menu_ready()
{
    auto* menu=g_pGamePersistent?MainMenu():nullptr;
    return menu && menu->IsActive() && menu->TopInputReceiver();
}
bool coop_character_show(const char* level, int economy)
{
    luabind::functor<bool> fn;
    return ai().script_engine().functor("ui_coop_character_create.show", fn) && fn(level, economy);
}
void coop_character_close()
{
    luabind::functor<void> fn;
    if (ai().script_engine().functor("ui_coop_character_create.close", fn)) fn();
}
bool coop_character_apply(const coop_character_wire::Profile& p)
{
    luabind::functor<bool> fn;
    return ai().script_engine().functor("ui_coop_character_create.apply", fn) &&
        fn(p.choice.name, p.choice.faction, p.choice.spawn, p.choice.icon, p.choice.gear,
           Fvector().set(p.x,p.y,p.z), p.yaw, p.returning, p.money);
}
bool coop_character_apply_on_map(const coop_character_wire::Profile& p)
{
    luabind::functor<bool> fn;
    return ai().script_engine().functor("ui_coop_character_create.apply_on_map", fn) &&
        fn(p.choice.name, p.choice.faction, p.choice.icon, p.choice.gear, p.money);
}
int coop_character_map_ready()
{
    luabind::functor<bool> fn;
    if (!ai().script_engine().functor("ui_coop_character_create.map_ready", fn)) return -1;
    return fn() ? 1 : 0;
}
void coop_character_strip_inherited_relations()
{
    if (!ai().get_alife() || !Actor()) return;
    const u16 actor_id = Actor()->ID();
    auto& registry = ai().alife().registry((CRelationRegistry*)nullptr);
    xr_vector<u16> ids;
    ids.reserve(registry.objects().size());
    for (auto it = registry.objects().begin(); it != registry.objects().end(); ++it)
        ids.push_back(it->first);
    u32 refs = 0;
    for (u16 id : ids)
    {
        if (id == actor_id) continue;
        RELATION_DATA* data = registry.object(id, true);
        if (!data) continue;
        refs += u32(data->personal.erase(actor_id));
    }
    RELATION_REGISTRY().ClearRelations(actor_id);
    Msg("* coop travel relations cleared actor=%u personal_refs=%u", unsigned(actor_id), refs);
}
int coop_character_applied()
{
    luabind::functor<int> fn;
    return ai().script_engine().functor("ui_coop_character_create.applied", fn) ? fn() : -1;
}
