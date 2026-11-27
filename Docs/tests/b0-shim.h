#include "coop_journal_transfer.h"
#include "coop_window_replay.h"
inline bool coop_world_external_terrain(const coop_world::SelectedSpawnBundle&,uint16_t){return false;}
#include "coop_pickup_game.h"
#include "coop_shot_game.h"
#include "coop_harvest.h"
namespace coop_harvest {
static std::string test_delivery;
static unsigned test_debits=0,test_credits=0;
uint32_t target(const coop_world::Scope&,uint16_t id){return id==22?123:0;}
bool mailbox(const char*,std::string& out){out=test_delivery;return true;}
bool acknowledge(const char*,const Frame& f){if(test_delivery!=pack(f))return false;test_delivery.clear();return true;}
bool decide(const Frame& f,const char*,const char*,float,float,float,bool,uint16_t,Frame& result){
    if(f.op==Op::Query){result.op=Op::Offer;result.data="mutant_part_dog_tail=1";return true;}
    if(f.data!="mutant_part_dog_tail" || !test_delivery.empty())return true;
    ++test_debits;result.op=Op::Grant;result.data=f.data+"=67";result.knife=1;result.condition=9900;
    test_delivery=pack(result);return true;
}
bool show(uint16_t,const std::string&,bool){return true;}
bool begin_grant(const Frame&){++test_credits;return true;}
int finish_grant(){return 1;}
}
struct Fmatrix;
#include "coop_stalker_view.h"
namespace coop_stalker_view {
unsigned fixture_views=0;
void clear(){fixture_views=0;}
void status(){}
void capture(Frame&){}
void receive(const Frame&){++fixture_views;}
}
namespace coop_shot {
static unsigned test_bullets=0;
bool cartridge_counts(const coop_world::EquipmentReceipt& gear,std::map<std::string,unsigned>& counts) {
    if(gear.contents.form==coop_world::InventoryForm::AmmoBox)counts[gear.item.section]+=gear.contents.quantity;
    if(gear.contents.form==coop_world::InventoryForm::Weapon)counts["fixture_earned_ammo"]+=unsigned(gear.contents.main.rounds.size());
    return true;
}
bool load_earned_weapon(const char*,const std::string& section,uint8_t type,const std::string& issued_ammo,Loadout& row) {
    if(section!="wpn_mp5" || type || issued_ammo!="fixture_earned_ammo")return false;
    row={section,"fixture_earned_ammo",0,100,1};return true;
}
bool load_weapon(const char*,uint8_t slot,uint8_t ammo,Loadout& row) {
    if (slot>2 || ammo) return false;
    row={slot==1?"fixture_second":"fixture_first",slot==2?"fixture_shell":"fixture_ammo",2,200,slot==2?9u:1u};
    return true;
}
bool launch(const Input& shot,const Loadout& row,uint16_t,float x,float,float,std::vector<uint32_t>& bullets) {
    if (std::fabs(shot.origin[0]-x)>1.2f) return false;
    for(unsigned i=0;i<row.projectiles;++i)bullets.push_back(++test_bullets);
    return true;
}
uint32_t dog_target(uint16_t id) { return id==5 ? 44 : 0; }
}
namespace coop_pickup {
static Result test_mail;
static unsigned test_claims=0,test_grants=0;
static bool test_retired=false;
uint32_t target(const coop_world::Scope&,uint16_t who,uint16_t item,uint16_t from,uint32_t& owner) {
    owner=from==65535 ? 0 : 61; return who==0 && item==37 ? 78 : 0;
}
bool retired(const Request&) { return test_retired; }
int load_delivery(const char*,Result& out) { out=test_mail;return out.request.valid()?1:0; }
bool clear_delivery(const char*,const Result& result) {
    if (!(result==test_mail)) return false;
    test_mail={}; return true;
}
bool claim(const char*,float,float,float,bool,uint16_t,Result& result) {
    ++test_claims;
    result.outcome=Outcome::Granted; result.condition=.375f; result.uses=1;result.max_uses=2;
    test_mail=result; return true;
}
int wallet_amount(const Result&){return 0;}
bool spawn_grant(const Result&,Grant& grant) {
    ++test_grants;grant={97,reinterpret_cast<CSE_Abstract*>(&test_grants)};return true;
}
int finish_grant(const Result&,const Grant&) { return 1; }
uint32_t personal_life(uint16_t id){return id==97 ? 123u : 0u;}
bool actor_owns(uint16_t actor,uint16_t id){return actor==0 && (id==97 || id==96);}
bool read_personal(uint16_t actor,uint16_t id,uint32_t life,Result&){return actor==0 && id==97 && life==123;}
static unsigned test_withdraws=0,test_drops=0;
bool withdraw(uint16_t id,uint32_t life,const Result&){++test_withdraws;return id==97 && life==123;}
bool is_squad_section(const std::string& section){return section=="squad";}
bool is_storage_box(const coop_world::Scope&,uint32_t){return false;}
uint32_t destination(const coop_world::Scope&,uint16_t id){return id==61 ? 91 : 0;}
static bool test_site_valid=true;
bool drop_site(float,float,float,bool,uint16_t,uint32_t,DropSite&){return test_site_valid;}
bool reserve_return(const char*,const Result& receipt){
    if(test_mail.request.valid())return false;
    test_mail=receipt;return true;
}
bool publish_return(const char* identity,const Result& receipt,const DropSite&){
    if(!clear_delivery(identity,receipt))return false;
    ++test_drops;return true;
}
}
// Engine boundary only. Socket calls below remain real Winsock calls.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock.h>
#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdarg>
#include <string>
#include <vector>
#include <stdexcept>
#include <algorithm>
#include <mutex>
#include <thread>
#include <atomic>
using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
static struct { const char* Params="-coop_loaded_join"; } Core;
#include "coop_world_protocol.h"
#include "coop_bundle_transfer.h"
#include "coop_world_scope_wire.h"
static uint64_t test_session_nonce = 100;
static bool test_rng_ok = true;
bool coop_new_world_session(uint64_t& value) { if (!test_rng_ok) return false; value=++test_session_nonce; return true; }
#include "coop_character_protocol.h"
static bool test_character_valid = true, test_character_shown = false;
static int test_character_apply_result = 1;
static bool test_character_can_run = true;
static u32 test_character_clock = 0;
static bool coop_character_can_apply() { return test_character_can_run; }
static u32 coop_character_time() { return test_character_clock; }
static std::string test_profile;
static coop_character_wire::Choice sample_choice() {
    coop_character_wire::Choice c; strcpy(c.name,"Tester"); strcpy(c.faction,"stalker");
    strcpy(c.spawn,"rookie_village"); strcpy(c.icon,"ui_inGame2_no_data"); strcpy(c.gear,"wpn_pm,novice_outfit"); return c;
}
static int coop_character_economy() { return 1; }
static int coop_character_lookup(const char*, coop_character_wire::Profile& p) { return test_profile.empty()?0:coop_character_wire::unhex(test_profile.c_str(),p)?1:-1; }
static bool coop_character_validate(const coop_character_wire::Choice& c,const char* level,coop_character_wire::Profile& p) {
    p.choice=c; strcpy(p.level,level);p.x=1;p.y=2;p.z=3;p.money=5000; return test_character_valid;
}
static bool coop_character_store(const char*,const coop_character_wire::Profile& p) { test_profile=coop_character_wire::hex(p); return true; }
static bool test_menu_ready=true;
static bool coop_main_menu_ready(){return test_menu_ready;}
static bool coop_character_show(const char*,int) { test_character_shown=true;return true; }
static void coop_character_close() { test_character_shown=false; }
static bool coop_character_apply(const coop_character_wire::Profile&) { return true; }
static int coop_character_applied() { return test_character_apply_result; }
static bool test_world_installed = false, test_world_started = false, test_world_ready = false;
static bool coop_world_journal_begin(const coop_world::Scope&) { return true; }
static void coop_world_journal_end() {}
static void coop_world_journal_status() {}
static void coop_world_capture_ready() {}
static void coop_world_sample_poses() {}
static bool coop_world_snapshot(coop_world_wire::Pair& pair) {
    strcpy(pair.basename,"coop_boot_0123456789abcdef0123456789abcdef"); pair.files[0].assign(20, 1); pair.files[1].assign(10, 2); return coop_world::encode_snapshot_ids({},pair.files[2]);
}
static bool coop_world_export_bundle(const coop_world_wire::Pair& pair,const coop_world::Scope& scope,
    std::array<uint8_t,coop_world_wire::SnapshotBundleManifest::wire_bytes>& manifest,std::vector<uint8_t>& baseline) {
    coop_world::SelectedBaseline state;state.checkpoint={scope,1,0};
    coop_world_wire::SnapshotBundleManifest bundle;
    return coop_world::encode_selected_baseline(state,baseline) && bundle.capture(state.checkpoint,pair,baseline) && bundle.encode(manifest);
}
static bool coop_world_install(const coop_world_wire::Pair& pair, const coop_world::Scope&) { return test_world_installed = pair.complete; }
static bool test_world_start_ok = true;
static bool coop_world_start() { test_world_started = test_world_start_ok; return test_world_start_ok; }
static bool test_start_queued = false, test_level_loading = false;
static unsigned test_disconnects = 0;
static bool coop_world_native_load_pending() { return test_world_started && (test_start_queued || test_level_loading); }
static void coop_world_abort() { if (test_world_started) ++test_disconnects; test_world_started = false; }
static bool test_bindings_ready = true;
static bool coop_world_bindings_ready() { return test_bindings_ready; }
static void coop_world_binding_status(const coop_world::Scope&,bool) {}
static bool coop_world_ready() { return test_world_ready; }
static void coop_world_cleanup() { test_world_installed = test_world_started = test_world_ready = false; }
static const int SD_SEND = 1; // Winsock 1 header used by the engine.
static std::vector<std::string> test_logs;
static void Msg(const char* format, ...) {
    char text[1024]; va_list args; va_start(args, format);
    vsnprintf(text, sizeof(text), format, args); va_end(args);
    test_logs.push_back(text);
}
#define IC inline
#define VERIFY(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (0)
#define R_ASSERT2(condition, message) do { if (!(condition)) throw std::runtime_error(message); } while (0)
class xrCriticalSection { public: std::recursive_mutex mutex; };
class xrCriticalSectionGuard {
    std::lock_guard<std::recursive_mutex> guard;
public: xrCriticalSectionGuard(xrCriticalSection& lock) : guard(lock.mutex) {}
};
#include "coop_id_pool.h"
struct xrServer { CCoopIDPool pool; CCoopIDPool& CoopIDs() { return pool; } };
static xrServer test_server;
static std::string test_level = "l01_escape";
static void* g_pGameLevel = (void*)1;
struct TestLevel { xrServer* Server = &test_server; const std::string& name() { return test_level; } };
static TestLevel& Level() { static TestLevel level; return level; }
#define xr_strlen strlen
#define xr_strcmp strcmp
#define xr_sprintf sprintf_s
template<size_t N> static void xr_strcpy(char (&dest)[N], const char* src) { strcpy_s(dest, N, src); }
class IConsole_Command {
public:
    using TInfo = char[256];
    bool bEmptyArgsHandled = false;
    IConsole_Command(LPCSTR) {}
    virtual void Execute(LPCSTR) {}
    virtual void Info(TInfo&) {}
    void InvalidSyntax() {}
};
struct TestConsole { void AddCommand(IConsole_Command*) {} };
static TestConsole test_console;
static TestConsole* Console = &test_console;
void coop_shutdown();
static DWORD test_clock_offset = 0;
static DWORD test_tick() { return ::GetTickCount() + test_clock_offset; }
// Fault injection for otherwise rare partial-send / would-block conditions.
static bool test_block_send = false;
static int test_send_limit = 0;
static int test_send(SOCKET s, const char* data, int size, int flags) {
    if (test_block_send) { WSASetLastError(WSAEWOULDBLOCK); return SOCKET_ERROR; }
    int result = ::send(s, data, test_send_limit ? (std::min)(size, test_send_limit) : size, flags);
    if (test_send_limit && result > 0) test_block_send = true;
    return result;
}
#define GetTickCount test_tick
#define send test_send

#include "coop_replica_protocol.h"
static bool test_body = false, test_visual_valid = true, test_send_pose = false;
static u16 test_body_id = 65535;
static u32 test_body_epoch = 0;
static int test_pose_count = 0;
static coop_wire::Pose test_last_pose;
static bool coop_capture_pose(coop_wire::Pose& p) { p = coop_wire::Pose(); return test_send_pose; }
static uint32_t coop_presentation_time_ms() { return GetTickCount(); }
static bool coop_capture_appearance(coop_wire::Appearance& a) {
    strcpy_s(a.section,"actor"); strcpy_s(a.visual,"actors/test"); strcpy_s(a.name,"test player"); return true;
}
static bool coop_validate_appearance(const coop_wire::Appearance&) { return test_visual_valid; }
static bool coop_create_replica(xrServer* s, u32 epoch, u16 id, const coop_wire::Appearance&) {
    if(test_body || !s->pool.Attach(id,epoch)) return false;
    test_body=true; test_body_id=id; test_body_epoch=epoch; return true;
}
static void coop_destroy_replica() {
    if(test_body) test_server.pool.Detach(test_body_id,test_body_epoch);
    test_body=false;
}
static void coop_apply_pose(const coop_wire::Pose& p) { test_last_pose=p; ++test_pose_count; }
static void coop_update_replica() {}
static bool coop_has_replica() { return test_body; }
static const char* coop_replica_name() { return test_body ? "test player" : "none"; }

static bool test_alive = true, test_frozen = false;
static int test_freezes = 0;
static bool coop_local_alive() { return test_alive; }
static void coop_freeze_replica() { test_frozen = true; ++test_freezes; }

#include "coop_identity.h"
#define xr_strlwr _strlwr
bool coop_read_identity(char (&id)[33]) { strcpy_s(id,"11111111111111111111111111111111"); return true; }

static void coop_world_compare_loaded(const coop_world::Scope&,const std::vector<uint8_t>&) {}

static bool test_scalars_ok=true;
static bool coop_world_apply_loaded_scalars(const coop_world::Scope&,const std::vector<uint8_t>&) { return test_scalars_ok; }

static bool test_poses_ok=true;
static bool coop_world_apply_loaded_poses(const coop_world::Scope&,const std::vector<uint8_t>&) { return test_poses_ok; }

static bool test_tail_begin_ok=true,test_tail_valid=true,test_tail_active=false;
static unsigned test_tail_releases=0;
static bool coop_world_window_begin(const coop_world::Scope&) { if(!test_tail_begin_ok)return false;test_tail_active=true;return true; }
static bool coop_world_window_ok() { return !test_tail_active || test_tail_valid; }
static void coop_world_window_release() { if(test_tail_active)++test_tail_releases;test_tail_active=false; }


static uint64_t test_window_after=0;
static bool test_window_changes=false;
static bool coop_world_window_changed(){return test_window_changes;}
static bool coop_world_export_window(const coop_world_wire::SnapshotCheckpoint& cp,std::vector<uint8_t>& bytes,uint64_t& after,uint64_t& head) {
    if(!test_tail_active || !test_tail_valid || cp.snapshot_id!=1 || cp.base_sequence!=0)return false;
    coop_world_wire::JournalWindow range;range.checkpoint=cp;range.after=test_window_after;range.head=range.after+1;
    range.records={{range.head,coop_world::JournalKind::State,42,0,std::vector<uint8_t>(9000,3)}};
    if(!coop_world_wire::encode_journal_window(range,bytes))return false;after=range.after;head=range.head;test_window_changes=false;return true;
}
static bool test_tail_apply_ok=true,test_tail_ack_ok=true,test_tail_sent_ok=true;
static unsigned test_tail_applies=0,test_tail_deaths=0,test_tail_parents=0;
static bool coop_world_apply_selected_plan(const coop_world::Scope&,const coop_world::SelectedReplayPlan& plan) { test_tail_parents+=unsigned(plan.parents.size());test_tail_deaths+=unsigned(plan.deaths.size());++test_tail_applies;return test_tail_apply_ok; }
static bool test_removal_waiting=false;
static bool coop_world_apply_root_spawn_plan(const coop_world::Scope& scope,const coop_world::RootSpawnReplayPlan& plan){
    test_removal_waiting=!plan.removed_roots.empty();
    return coop_world_apply_selected_plan(scope,plan.selected);
}
static int test_removal_status=1;
static int coop_world_finish_root_removals(const coop_world::Scope&){
    if(!test_removal_waiting)return 1;
    if(test_removal_status!=0)test_removal_waiting=false;
    return test_removal_status;
}
static std::vector<coop_world::SnapshotID> test_catalog(const coop_world::SelectedBaseline& state) {
    std::vector<coop_world::SnapshotID> result={{90,65535,90,coop_world::ObjectDomain::CommonCreature,"stalker",true}};
    for(const auto& row:state.rows)result.push_back({static_cast<u16>(row.life),65535,row.life,row.section==1?coop_world::ObjectDomain::CommonCreature:coop_world::ObjectDomain::CommonItem,row.section==1?"dog_weak":"medkit",true});
    return result;
}
static bool coop_world_window_sent(const coop_world_wire::SnapshotCheckpoint&,uint64_t,uint64_t) { return test_tail_sent_ok; }
static bool coop_world_window_ack(const coop_world_wire::SnapshotCheckpoint&,uint64_t,uint64_t head) { if(!test_tail_ack_ok)return false;test_window_after=head;return true; }
static void FlushLog() {}
