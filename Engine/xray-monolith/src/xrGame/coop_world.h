#pragma once
#include "coop_runtime_ready.h"
void coop_world_capture_ready();
void coop_world_stalker_switched(u16 id);
void coop_world_committed_medkit_condition(CGameObject* object,float before,float after);
#include "coop_world_protocol.h"
#include "coop_snapshot_bundle.h"
#include "coop_root_spawn.h"
#include "coop_character_protocol.h"
#include "coop_world_scope_wire.h"
#include "coop_mirror_audit.h"
#include "coop_mutation_audit.h"
class CSE_Abstract;
class CALifeObjectRegistry;
class CPhysicsShellHolder;
bool coop_world_corpse_layout(CPhysicsShellHolder& body,u16 bone_limit,uint32_t& signature);
// Observation only. requested_parent is a new owner for Take, or spawn parent.
void coop_world_audit_mutation(coop_world::Mutation kind,const CSE_Abstract* object,
    u16 requested_parent=65535,const char* section=nullptr,const CALifeObjectRegistry* registry=nullptr);
class CSE_ALifeDynamicObject;
namespace coop_world { struct SelectedSpawnBundle; }
bool coop_world_external_terrain(const coop_world::SelectedSpawnBundle&,uint16_t);
// Success transfers one temporary object and one allocated ID to the caller.
// Not registered/materialized. Caller must register or destroy + FreeID once.
bool coop_world_prepare_mirror_root(const coop_world::Scope& scope,const coop_world::SelectedSpawnBundle& bundle,
    u16 host_parent,CSE_ALifeDynamicObject*& out,CSE_ALifeDynamicObject* existing=nullptr);
bool coop_world_is_bound_mirror_entity(const CSE_Abstract* object);
u32 coop_world_object_life(u16 id);
u32 coop_world_tracked_medkit_life(u16 id);
// Any failure after registration requires caller to unload the mirror world.
bool coop_world_materialize_mirror_root(const coop_world_wire::SnapshotCheckpoint& checkpoint,
    const coop_world::SelectedSpawnBundle& bundle,u16 host_parent,bool activate=false);
bool coop_world_bind_stalker_tree(const CALifeObjectRegistry& registry,const coop_world::Scope& scope,
    const std::vector<std::pair<CSE_ALifeDynamicObject*,u32>>& tree,bool commit);
bool coop_world_bind_mirror_root(const CALifeObjectRegistry& registry,CSE_ALifeDynamicObject* object,
    const coop_world::Scope& scope,u32 host_life,u32 parent_life,bool commit,bool inventory_birth=false);
bool coop_world_block_delete(const CSE_Abstract* object,const CALifeObjectRegistry* registry=nullptr);
void coop_debug_watch_release(u16 id);
void coop_debug_release_site(const char* site, u16 id, const char* section);
void coop_keep_map_corpse(u16 id);
bool coop_map_corpse_kept(u16 id);
bool coop_world_block_ownership(const CSE_Abstract* object);
bool coop_world_block_hit(const CSE_Abstract* object);
bool coop_world_destructible_target(const CSE_Abstract* object);
bool coop_world_block_ammo_transfer(const CSE_Abstract* receiver,const CSE_Abstract* source);
bool coop_world_block_attached_spawn(const CALifeObjectRegistry& registry,u16 parent);
// Only freshly decoded server entities; existing snapshot objects use materialization.
bool coop_world_block_server_spawn(const CSE_Abstract* object,u16 effective_parent);
class CGameObject;
void coop_world_forward_break_hit(CSE_Abstract* object, float power, u8 hit_type);
void coop_world_break_committed(CGameObject* object);
bool coop_world_apply_break(u32 life, float power, u8 hit_type, bool broken);
// Partial authority capture: committed medkit uses only, not full world readiness.
bool coop_world_journal_begin(const coop_world::Scope& scope);
void coop_world_journal_end();
void coop_world_journal_status();
void coop_world_committed_medkit_uses(CGameObject* object,u8 before,u8 after);
void coop_world_stalker_died(u16 id,u32 life);
void coop_world_committed_dog_health(CGameObject* object,float before,float after);
void coop_world_sample_poses(bool force=false);
bool coop_world_block_state(const CSE_Abstract* object);
bool coop_world_block_local_state(CGameObject* object);
bool coop_world_is_mirror_object(u16 id);
bool coop_world_population_allowed();
bool coop_world_spawn_id_allowed();
bool coop_world_block_root_spawn(const CALifeObjectRegistry& registry,u16 parent,coop_world::RootSpawnPurpose purpose,LPCSTR section);
CSE_Abstract* coop_world_create_personal_container(u16 source_id,LPCSTR section,const Fvector& position,u32 level_vertex,u32 game_vertex);
bool coop_world_block_stalker_ai(CGameObject* object,coop_world::MirrorWork work);
void coop_world_stalker_ran(coop_world::MirrorWork work);
bool coop_world_block_monster_ai(CGameObject* object,coop_world::MirrorWork work);
void coop_world_monster_ran(CGameObject* object,coop_world::MirrorWork work);
void coop_world_audit_work(const CALifeObjectRegistry& registry, coop_world::MirrorWork work);
void coop_world_registry_unloaded(const CALifeObjectRegistry& registry);
void coop_world_registry_created(const CALifeObjectRegistry& registry);
bool coop_world_scheduled_allowed(const CALifeObjectRegistry& registry);
bool coop_world_handle_switch(const CALifeObjectRegistry& registry,CSE_ALifeDynamicObject* object);
bool coop_world_snapshot(coop_world_wire::Pair& pair);
bool coop_world_export_bundle(const coop_world_wire::Pair& pair,const coop_world::Scope& scope,
    std::array<uint8_t,coop_world_wire::SnapshotBundleManifest::wire_bytes>& manifest,std::vector<uint8_t>& baseline);
bool coop_world_install(const coop_world_wire::Pair& pair, const coop_world::Scope& scope);
void coop_world_saved_object(const CALifeObjectRegistry& registry, CSE_ALifeDynamicObject* object);
void coop_world_loaded_object(const CALifeObjectRegistry& registry, CSE_ALifeDynamicObject* object);
bool coop_world_bindings_ready();
bool coop_world_resolve(const coop_world::Scope& scope, u32 host_life, u16& local);
void coop_world_binding_status(const coop_world::Scope& scope,bool shared_ready);
void coop_world_compare_loaded(const coop_world::Scope& scope,const std::vector<uint8_t>& bytes);
bool coop_world_apply_loaded_scalars(const coop_world::Scope& scope,const std::vector<uint8_t>& bytes,bool preflight_only=false,bool report=true);
bool coop_world_apply_loaded_poses(const coop_world::Scope& scope,const std::vector<uint8_t>& bytes,bool preflight_only=false,bool report=true);
namespace coop_world_wire { struct JournalRange; }
bool coop_world_apply_tail(const coop_world::Scope& scope,const std::vector<uint8_t>& baseline,const coop_world_wire::JournalRange& range);
bool coop_world_start();
bool coop_world_ready();
bool coop_character_can_apply();
u32 coop_character_time();
void coop_world_cleanup();
bool coop_world_native_load_pending();
void coop_world_abort();
int coop_character_economy();
int coop_character_lookup(const char* identity, coop_character_wire::Profile& profile);
bool coop_character_validate(const coop_character_wire::Choice& choice, const char* level, coop_character_wire::Profile& profile);
bool coop_character_store(const char* identity, const coop_character_wire::Profile& profile);
bool coop_main_menu_ready();
bool coop_character_show(const char* level, int economy);
void coop_character_close();
bool coop_character_apply(const coop_character_wire::Profile& profile);
bool coop_character_apply_on_map(const coop_character_wire::Profile& profile);
int coop_character_map_ready();
void coop_character_strip_inherited_relations();
int coop_character_applied();

bool coop_world_bootstrap_tail_begin(const coop_world::Scope& scope);
bool coop_world_bootstrap_tail_ok();
void coop_world_bootstrap_tail_release();

bool coop_world_export_tail(const coop_world_wire::SnapshotCheckpoint& expected,std::vector<uint8_t>& bytes,uint64_t& head);
bool coop_world_tail_sent(const coop_world_wire::SnapshotCheckpoint& expected,uint64_t head);
bool coop_world_tail_ack(const coop_world_wire::SnapshotCheckpoint& expected,uint64_t head);

namespace coop_world { struct SelectedReplayPlan; }
namespace coop_world { struct RootSpawnReplayPlan; }
// Success means native creation and final state readback both completed.
// Failure after any creation requires unloading; it must never be ACKed.
bool coop_world_apply_root_spawn_plan(const coop_world::Scope&,const coop_world::RootSpawnReplayPlan&);
// Poll queued engine destruction: -1 failed, 0 pending, 1 complete.
int coop_world_finish_root_removals(const coop_world::Scope&);
bool coop_world_apply_selected_plan(const coop_world::Scope&,const coop_world::SelectedReplayPlan&);
bool coop_world_window_begin(const coop_world::Scope&);
bool coop_world_window_ok();
void coop_world_window_release();
bool coop_world_window_changed();
bool coop_world_window_sent(const coop_world_wire::SnapshotCheckpoint&,uint64_t,uint64_t);
bool coop_world_window_ack(const coop_world_wire::SnapshotCheckpoint&,uint64_t,uint64_t);
bool coop_world_export_window(const coop_world_wire::SnapshotCheckpoint&,std::vector<uint8_t>&,uint64_t&,uint64_t&);

bool coop_mirror_dog_death(CGameObject*,float,uint64_t,bool);
