#include "stdafx.h"
#include "coop_session.h"
#include "coop_pickup_game.h"
#include "coop_shot_game.h"
#include "coop_stalker_view.h"
#include "coop_harvest.h"
#include "coop_replica.h"
#include "coop_identity.h"
#include "coop_world.h"
#include "coop_character_protocol.h"
#include "coop_world_scope_wire.h"
#include "coop_bundle_transfer.h"
#include "coop_journal_transfer.h"
#include "coop_window_replay.h"
#include "Level.h"
#include "xrServer.h"
#include "../xrEngine/xr_ioconsole.h"
#include "../xrEngine/xr_ioc_cmd.h"

#include <winsock.h>

#pragma comment(lib, "ws2_32.lib")

// Кадр протокола 9, little-endian (Docs/b11-scope-protocol.md):
//   u16 длина тела, u16 тип, затем тело.
// Длина не включает сами 4 байта заголовка.
// Номера 1-8 сохранены, 9 — подтверждение резерва id в обе стороны.

static const u16 COOP_PROTO = 69;
static const u16 COOP_PORT = 5447;
static const u16 COOP_MAP_ID = 1;
static const u32 COOP_ID_BYTES = 8192;
static const u32 COOP_MAX_BODY = COOP_ID_BYTES + 66;
static const u32 COOP_MAX_NAME = 64;
static const u32 COOP_HANDSHAKE_MS = 10000;
static const u32 COOP_CLOSE_MS = 1000;
static const u32 COOP_READ_BUDGET = 64 * 1024;
static bool loaded_join_diagnostic()
{
    const char option[]="-coop_loaded_join";
    const char* pos=Core.Params;
    while ((pos=std::strstr(pos,option))!=nullptr) {
        const char next=pos[sizeof(option)-1];
        if ((pos==Core.Params || pos[-1]==' ' || pos[-1]=='\t') && (!next || next==' ' || next=='\t')) return true;
        pos+=sizeof(option)-1;
    }
    return false;
}

enum CoopMsg : u16
{
	MSG_HELLO = 1,
	MSG_JOIN = 2,
	MSG_WELCOME = 3,
	MSG_REFUSE = 4,
	MSG_POSE = 5,
	MSG_DIED = 6,
	MSG_LEAVE = 7,
	MSG_SESSION_CLOSE = 8,
	MSG_ID_READY = 9,
	MSG_APPEARANCE = 10,
	MSG_REPLICA_READY = 11,
    MSG_MENU_JOIN = 12,
    MSG_MENU_WELCOME = 13,
    MSG_BOOT_HEARTBEAT = 14,
    MSG_WORLD_BEGIN = 15,
    MSG_WORLD_CHUNK = 16,
    MSG_WORLD_END = 17,
    MSG_WORLD_LOADING = 18,
    MSG_WORLD_LOADED = 19,
    MSG_WORLD_CONFIRMED = 20,
    MSG_CHARACTER_REQUEST = 21,
    MSG_CHARACTER_CREATE = 22,
    MSG_CHARACTER_ACCEPTED = 23,
    MSG_CHARACTER_READY = 24,
    MSG_TAIL_BEGIN=25, MSG_TAIL_CHUNK=26, MSG_TAIL_END=27, MSG_TAIL_APPLIED=29,
    MSG_PICKUP_REQUEST=30, MSG_PICKUP_RESULT=31, MSG_PICKUP_ACK=32, MSG_PICKUP_RECOVER=33,
    MSG_SHOT=34, MSG_SHOT_RESULT=35, MSG_MEDKIT_RETURN=36, MSG_STALKER_VIEW=37, MSG_HARVEST=38
};

enum CoopRefuse : u16
{
	REFUSE_PROTOCOL = 1,
	REFUSE_LEVEL = 2,
	REFUSE_THIRD = 3,
	REFUSE_VISUAL = 4, // этап 4, в этом кадре номер уже занят
	REFUSE_TAKEN_ID = 5,
    REFUSE_IDENTITY = 6
};

enum CoopState : u8
{
	ST_IDLE = 0,
	ST_HOSTING,
	ST_JOINING,
    ST_AWAIT_WORLD,
    ST_LOADING_WORLD,
    ST_AWAIT_CHARACTER,
	ST_INMAP,
	ST_LEAVING,
	ST_CLOSED,
    ST_CANCELLING_LOAD
};

enum PeerPhase : u8
{
	PH_NONE = 0,
	PH_CONNECTING,
	PH_WAIT_HELLO,
	PH_WAIT_JOIN,
	PH_WAIT_WELCOME,
    PH_WAIT_MENU_WELCOME,
    PH_WAIT_WORLD,
	PH_WAIT_ID_READY,
	PH_WAIT_APPEARANCE,
	PH_WAIT_REPLICA_READY,
	PH_LIVE,
	PH_CLOSING
};

struct CoopPeer
{
	SOCKET sock;
	PeerPhase phase;
	u8 inbuf[COOP_MAX_BODY + 4];
	u32 in_len;
	u8 outbuf[COOP_MAX_BODY + 16];
	u32 out_len;
	u32 started;
	bool send_shutdown;

	CoopPeer()
		: sock(INVALID_SOCKET), phase(PH_NONE), in_len(0), out_len(0), started(0), send_shutdown(false)
	{
		ZeroMemory(inbuf, sizeof(inbuf));
		ZeroMemory(outbuf, sizeof(outbuf));
	}
};

static CoopState g_state = ST_IDLE;
static bool g_session_host = false;
static bool g_wsa = false;
static bool g_have_other = false;
static coop_wire::Appearance g_remote_appearance;
static u32 g_last_pose = 0;
static u32 g_last_stalker_view=0;
static bool g_local_dead = false;
static bool g_remote_dead = false;
static bool g_menu_client = false;
static char g_identity[33] = {};
static char g_peer_identity[33] = {};
static u32 g_boot_received = 0, g_boot_sent = 0;
enum WorldPhase { W_NONE, W_SNAPSHOT, W_SENDING, W_RECEIVING, W_WAIT_LOADING, W_LOADING, W_WAIT_CONFIRM, W_LOADED,
    W_CHARACTER_OFFER, W_AWAIT_CHARACTER, W_WAIT_ACCEPT, W_APPLY_CHARACTER, W_TAIL_SENDING, W_TAIL_RECEIVING, W_TAIL_WAIT_APPLIED };
static WorldPhase g_world_phase = W_NONE;
static coop_world_wire::Pair g_world;
static coop_world_wire::BundleReceiver g_bundle;
static std::vector<uint8_t> g_world_baseline;
static unsigned g_world_file = 0;
static u32 g_world_offset = 0, g_world_started = 0;
static bool g_world_start_pending = false;
static bool g_shutdown_in_progress = false;
static coop_character_wire::Profile g_character;
static bool g_character_valid = false, g_character_ui_pending = false, g_character_context = false, g_character_applying = false;
static int g_character_eco = 0;
static u32 g_character_apply_started = 0;
static const char* world_phase_name()
{
    switch (g_world_phase) {
    case W_TAIL_SENDING: return "SendingTail";
    case W_TAIL_RECEIVING: return "ReceivingTail";
    case W_TAIL_WAIT_APPLIED: return "WaitTailApplied";
    case W_SNAPSHOT: return "Snapshot";
    case W_SENDING: return "Sending";
    case W_RECEIVING: return "Receiving";
    case W_WAIT_LOADING: return "WaitLoading";
    case W_LOADING: return "Loading";
    case W_WAIT_CONFIRM: return "WaitConfirm";
    case W_LOADED: return "AwaitCharacter";
    case W_AWAIT_CHARACTER: return "AwaitCharacterReady";
    case W_CHARACTER_OFFER: return "CharacterOffer";
    case W_WAIT_ACCEPT: return "WaitCharacterAccepted";
    case W_APPLY_CHARACTER: return "ApplyCharacter";
    default: return "none";
    }
}
static coop_world_wire::JournalWindowReceiver g_tail_receiver;
static coop_world_wire::JournalWindow g_tail_range;
static coop_world_wire::SnapshotCheckpoint g_tail_checkpoint;
static std::vector<uint8_t> g_tail_bytes;
static uint64_t g_tail_after=0,g_tail_head=0;
static coop_world::OrderedWindowReplay g_window_replay;
static std::vector<coop_world::SnapshotID> g_client_catalog;
static bool g_window_active=false;
static u32 g_window_started=0,g_window_last=0;
static u32 g_tail_offset=0;
struct PickupExchange {
    bool ready=false, recovery=false, have_pose=false, crouched=false;
    u32 last_pose=0, started=0, next=1;
    coop_pickup::Request requested;
    coop_pickup::Result delivery;
    coop_pickup::Grant grant;
    std::map<u32,coop_pickup::Result> results;
    std::set<coop_pickup::RequestBytes> acknowledged;
    std::deque<std::pair<u32,u32>> selected;
    std::deque<std::pair<u16,std::vector<u8>>> outgoing;
};
static PickupExchange g_pickup;
struct HarvestExchange {
    bool ready=false,wait=false,delivering=false;
    u16 local=65535;
    std::map<unsigned,unsigned> knife_condition;
    u32 next=1,started=0;
    coop_harvest::Frame pending,last_grant;
    std::vector<u8> last_receipt;
    std::map<u32,std::pair<std::vector<u8>,std::vector<u8>>> history;
};
static HarvestExchange g_harvest;
struct EarnedMedkit {u32 life; coop_pickup::Result receipt;};
struct ReturnRecord {coop_pickup::Return request; coop_pickup::ReturnPhase phase;};
struct QueuedDeposit {u16 actor,local,to; u32 life,owner;};
struct ReturnExchange {
    u32 next=1,started=0;
    u16 local=65535;
    u32 local_life=0;
    coop_pickup::Return pending;
    coop_pickup::DropSite site;
    std::map<u16,EarnedMedkit> personal;
    std::map<coop_pickup::RequestBytes,coop_pickup::Result> issued;
    std::map<u32,ReturnRecord> history;
    std::deque<QueuedDeposit> selected;
};
static ReturnExchange g_returns;
struct ShotExchange {
    u32 next=1,last_fire=0;
    unsigned interval=0;
    bool fired=false;
    std::map<unsigned,coop_shot::Loadout> weapons;
    std::map<std::string,unsigned> rounds,earned_rounds;
    std::map<std::pair<std::string,std::string>,coop_shot::Loadout> earned_weapons;
    std::map<u32,coop_shot::Bytes> pending;
    std::map<u32,std::pair<coop_shot::Bytes,coop_shot::Reply>> history;
    // Only funded shots can fire. All other processed numbers were refused.
    std::map<u32,coop_shot::Bytes> granted;
};
static ShotExchange g_shots;
struct PeerBullet {
    coop_world::Scope scope;
    std::string identity;
    u32 number;
    std::set<u32> targets;
};
static std::map<u32,PeerBullet> g_peer_bullets;
static void reset_world()
{
    coop_stalker_view::clear();g_last_stalker_view=0;
    g_pickup={};
    g_harvest={};
    g_returns={};
    g_shots={};
    coop_world_window_release();
    g_window_replay.clear();g_client_catalog.clear();g_window_active=false;g_tail_after=0;g_window_started=g_window_last=0;
    g_tail_receiver.clear();g_tail_range={};g_tail_checkpoint={};g_tail_bytes.clear();g_tail_head=0;g_tail_offset=0;
    if (g_character_context) coop_character_close();
    g_character = coop_character_wire::Profile(); g_character_valid = false;
    g_character_context = g_character_applying = g_character_ui_pending = false;
    coop_world_cleanup(); g_world.clear(); g_bundle.clear();g_world_baseline.clear();g_world_phase = W_NONE;
    g_world_file = 0; g_world_offset = 0; g_world_start_pending = false;
}
static u16 g_player = 0;
static u16 g_other = 0;
static u16 g_map = 0;
static coop_world::Scope g_world_scope;
static u16 g_map_owner = 0;
static u16 g_next_player = 1;
static SOCKET g_listen = INVALID_SOCKET;
static CoopPeer g_peer;
// Отказы третьим клиентам не занимают основной слот и имеют ограниченный срок.
static CoopPeer g_refused[4];
static char g_level[COOP_MAX_NAME + 1] = {};
static xrServer* g_id_server = nullptr;
static u32 g_id_epoch = 0;
static u16 g_self_replica = u16(-1);
static u16 g_other_replica = u16(-1);

static xrServer* current_server()
{
	return g_pGameLevel ? Level().Server : nullptr;
}

static bool ids_valid()
{
	return g_id_server && current_server() == g_id_server && g_id_server->CoopIDs().Epoch() == g_id_epoch;
}

static void release_ids()
{
	coop_destroy_replica();
	if (g_id_server && current_server() == g_id_server)
		g_id_server->CoopIDs().Release(g_id_epoch);
	g_id_server = nullptr;
	g_self_replica = g_other_replica = u16(-1);
}

static bool bind_ids()
{
	g_id_server = current_server();
	if (!g_id_server)
	{
		Msg("! coop requires a local server id registry");
		return false;
	}
	g_id_epoch = g_id_server->CoopIDs().Epoch();
	return true;
}

static const char* state_name(CoopState state)
{
	switch (state)
	{
	case ST_IDLE: return "Idle";
	case ST_HOSTING: return "Hosting";
	case ST_JOINING: return "Joining";
    case ST_AWAIT_WORLD: return "AwaitWorld";
    case ST_LOADING_WORLD: return "LoadingWorld";
    case ST_AWAIT_CHARACTER: return "AwaitCharacter";
	case ST_INMAP: return "InMap";
	case ST_LEAVING: return "Leaving";
    case ST_CANCELLING_LOAD: return "CancellingLoad";
	case ST_CLOSED: return "Closed";
	}
	return "Idle";
}

static const char* refuse_name(u16 reason)
{
	switch (reason)
	{
	case REFUSE_PROTOCOL: return "protocol";
	case REFUSE_LEVEL: return "level";
	case REFUSE_THIRD: return "third";
	case REFUSE_VISUAL: return "visual";
	case REFUSE_TAKEN_ID: return "taken_id";
    case REFUSE_IDENTITY: return "identity";
	}
	return "unknown";
}

static u16 rd_u16(const u8* p)
{
	return (u16)(p[0] | (p[1] << 8));
}

static void wr_u16(u8* p, u16 v)
{
	p[0] = (u8)(v & 0xff);
	p[1] = (u8)((v >> 8) & 0xff);
}

// Имя уровня — точная строка Level().name(). Пустая строка значит, что карты нет.
static const char* current_level_name()
{
	if (!g_pGameLevel)
		return "";
	const char* name = Level().name().c_str();
	return name ? name : "";
}

static void close_sock(SOCKET& sock)
{
	if (sock == INVALID_SOCKET)
		return;
	closesocket(sock);
	sock = INVALID_SOCKET;
}

static void clear_peer_buffers()
{
	g_peer.phase = PH_NONE;
	g_peer.in_len = 0;
	g_peer.out_len = 0;
	close_sock(g_peer.sock);
}

static bool ensure_wsa()
{
	if (g_wsa)
		return true;
	WSADATA data;
	if (WSAStartup(MAKEWORD(1, 1), &data) != 0)
	{
		Msg("! coop winsock startup failed %d", WSAGetLastError());
		return false;
	}
	g_wsa = true;
	return true;
}

static void set_nonblock(SOCKET sock)
{
	u_long nb = 1;
	ioctlsocket(sock, FIONBIO, &nb);
	BOOL nodelay = TRUE;
	// Мелкие кадры не должны ждать накопления TCP.
	setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, (const char*)&nodelay, sizeof(nodelay));
}

static bool queue_frame(u16 type, const u8* body, u16 body_len)
{
	u32 need = 4u + body_len;
	if (g_peer.sock == INVALID_SOCKET)
		return false;
	if (g_peer.out_len + need > sizeof(g_peer.outbuf))
	{
		Msg("! coop outbound frame does not fit");
		return false;
	}
	wr_u16(g_peer.outbuf + g_peer.out_len, body_len);
	wr_u16(g_peer.outbuf + g_peer.out_len + 2, type);
	if (body_len)
		CopyMemory(g_peer.outbuf + g_peer.out_len + 4, body, body_len);
	g_peer.out_len += need;
	return true;
}

template<class Bytes> static bool defer_action(u16 type,const Bytes& bytes)
{
    if (g_pickup.outgoing.size()>=16) return false;
    g_pickup.outgoing.emplace_back(type,std::vector<u8>(bytes.begin(),bytes.end()));
    return true;
}
static uint64_t pickup_snapshot()
{
    return g_session_host ? g_tail_checkpoint.snapshot_id : g_bundle.manifest.checkpoint().snapshot_id;
}
static bool pickup_current(const coop_pickup::Request& request)
{
    return request.scope==g_world_scope && request.snapshot==pickup_snapshot();
}
namespace coop_harvest
{
static bool send_frame(const Frame& f)
{
    std::vector<u8> bytes;
    return encode(f,bytes) && defer_action(MSG_HARVEST,bytes);
}
static Frame reply(const Frame& input,Op op)
{
    Frame f; f.op=op;f.scope=input.scope;f.snapshot=input.snapshot;f.number=input.number;f.life=input.life;
    return f;
}
static bool receive(const u8* b,unsigned n)
{
    Frame input;
    if (!g_window_active || g_peer.phase!=PH_LIVE || !g_character_valid || !decode(b,n,input) ||
        !(input.scope==g_world_scope) || input.snapshot!=pickup_snapshot())return false;
    const std::vector<u8> bytes(b,b+n);
    if(g_session_host) {
        if(!g_harvest.ready)return false;
        if(input.op==Op::Receipt) {
            if(bytes==g_harvest.last_receipt)return true;
            auto expected=g_harvest.last_grant;expected.op=Op::Receipt;
            std::vector<u8> receipt;
            if(!g_harvest.delivering || !encode(expected,receipt) || receipt!=bytes || !acknowledge(g_peer_identity,input))return false;
            g_harvest.delivering=false;g_harvest.last_receipt=bytes;
            return true;
        }
        if(input.op!=Op::Query && input.op!=Op::Take)return false;
        auto prior=g_harvest.history.find(input.number);
        if(prior!=g_harvest.history.end())
            return prior->second.first==bytes && defer_action(MSG_HARVEST,prior->second.second);
        if(input.number<g_harvest.next)return send_frame(reply(input,Op::Refused));
        if(input.number!=g_harvest.next || !g_harvest.next)return false;
        auto result=reply(input,Op::Refused);
        auto checked=input;
        const auto cap=g_harvest.knife_condition.find(input.knife);
        if(cap!=g_harvest.knife_condition.end() && checked.condition>cap->second)checked.condition=cap->second;
        if(!g_remote_dead && !g_harvest.delivering && g_pickup.have_pose && u32(GetTickCount()-g_pickup.last_pose)<=2000 &&
            !decide(checked,g_peer_identity,g_character.choice.gear,g_character.x,g_character.y,g_character.z,
                    g_pickup.crouched,g_other_replica,result))return false;
        std::vector<u8> output;
        if(!encode(result,output) || !defer_action(MSG_HARVEST,output))return false;
        if(result.op==Op::Grant){g_harvest.knife_condition[result.knife]=result.condition;g_harvest.last_grant=result;g_harvest.delivering=true;}
        if(g_harvest.history.size()>=128)g_harvest.history.erase(g_harvest.history.begin());
        g_harvest.history.emplace(input.number,std::make_pair(bytes,output));++g_harvest.next;
        Msg("* coop harvest host life=%u request=%u op=%u result=%u",input.life,input.number,unsigned(input.op),unsigned(result.op));
        return true;
    }
    if(input.op==Op::Receipt || input.op==Op::Query || input.op==Op::Take)return false;
    if(input.op==Op::Recover || input.op==Op::Grant) {
        auto receipt=input;receipt.op=Op::Receipt;
        std::vector<u8> ack;
        if(!input.data.empty() && encode(receipt,ack) && ack==g_harvest.last_receipt)return defer_action(MSG_HARVEST,ack);
        if(g_harvest.delivering) {
            std::vector<u8> expected;return encode(g_harvest.last_grant,expected) && expected==bytes;
        }
    }
    if(input.op==Op::Recover) {
        if(g_harvest.ready)return false;
        g_harvest.ready=true;
        if(input.data.empty())return true;
    } else {
        if(!g_harvest.ready)return false;
        if(!g_harvest.wait || input.number!=g_harvest.pending.number)
            return input.number && input.number<g_harvest.next;
        if(input.life!=g_harvest.pending.life)return false;
        if(input.op!=Op::Refused && (g_harvest.pending.op==Op::Query ? input.op!=Op::Offer : input.op!=Op::Grant))return false;
        if(input.op==Op::Grant && input.data.substr(0,input.data.find('='))!=g_harvest.pending.data)return false;
        g_harvest.wait=false;
        if(input.op!=Op::Grant) {
            const auto local=g_harvest.local;
            if(target(g_world_scope,local)!=input.life)return true;
            return show(local,input.data,input.op==Op::Refused);
        }
    }
    if(!begin_grant(input))return false;
    g_harvest.delivering=true;g_harvest.last_grant=input;g_harvest.started=GetTickCount();
    return true;
}
static bool tick()
{
    if(!g_window_active || g_peer.phase!=PH_LIVE || !g_character_valid || !g_peer_identity[0])return true;
    if(g_session_host && !g_harvest.ready) {
        Frame f;f.op=Op::Recover;f.scope=g_world_scope;f.snapshot=pickup_snapshot();
        std::string saved;
        if(!mailbox(g_peer_identity,saved) || (!saved.empty() && (!unpack(saved,f) || !send_frame(f))))return false;
        g_harvest.ready=true;
        if(!saved.empty()){g_harvest.knife_condition[f.knife]=f.condition;g_harvest.last_grant=f;g_harvest.delivering=true;}
    }
    if(!g_session_host && (g_harvest.delivering || g_harvest.wait) && u32(GetTickCount()-g_harvest.started)>30000)return false;
    if(!g_session_host && g_harvest.delivering) {
        const int done=finish_grant();
        if(done<0)return false;
        if(done) {
            Frame receipt=g_harvest.last_grant;receipt.op=Op::Receipt;
            if(!encode(receipt,g_harvest.last_receipt) || !defer_action(MSG_HARVEST,g_harvest.last_receipt))return false;
            g_harvest.delivering=false;
            Msg("* coop harvest inventory verified request=%u parts=%s",receipt.number,receipt.data.c_str());
            if(receipt.number && target(g_world_scope,g_harvest.local)==receipt.life)
                return show(g_harvest.local,"+",false);
        }
    }
    return true;
}
}
bool coop_harvest_request(u16 local,unsigned knife,unsigned condition,bool kit,const char* part)
{
    using namespace coop_harvest;
    if(g_session_host || !g_pickup.ready || !g_harvest.ready || g_harvest.wait || g_harvest.delivering || g_local_dead ||
       !g_window_active || g_peer.phase!=PH_LIVE || !g_harvest.next || !part)return false;
    Frame f;f.op=*part?Op::Take:Op::Query;f.scope=g_world_scope;f.snapshot=pickup_snapshot();f.number=g_harvest.next;
    f.life=target(g_world_scope,local);f.knife=knife;f.condition=condition;f.kit=kit;f.data=part;
    if(!send_frame(f))return false;
    ++g_harvest.next;g_harvest.started=GetTickCount();g_harvest.pending=f;g_harvest.wait=true;g_harvest.local=local;return true;
}
namespace coop_shot
{
void submit(uint16_t local,const char* weapon,uint8_t ammo_type,const std::array<float,3>& origin,const std::array<float,3>& direction)
{
    if (g_session_host || g_peer.phase!=PH_LIVE || !g_window_active || !g_character_valid || g_local_dead ||
        !g_shots.next || g_shots.pending.size()>=16) return;
    if (!weapon || !*weapon) return;
    Input shot{g_world_scope,pickup_snapshot(),g_shots.next,origin,direction,0,ammo_type};
    const auto owned=g_returns.personal.find(local);
    if(owned!=g_returns.personal.end() && owned->second.life==coop_pickup::personal_life(local)) {
        if(coop_return_pending(local) || owned->second.receipt.equipment.empty())return;
        shot.weapon_slot=255;shot.weapon_receipt=coop_pickup::bytes(owned->second.receipt.request);
    } else {
        for(;shot.weapon_slot<128;++shot.weapon_slot) {
            const auto item=kit_item(g_character.choice.gear,shot.weapon_slot);
            if(item.empty())return;
            if(item==weapon)break;
        }
        if(shot.weapon_slot==128)return;
    }
    if (!shot.valid()) return;
    const auto input=encode(shot);
    if (defer_action(MSG_SHOT,input)) {
        g_shots.pending.emplace(shot.number,input);
        ++g_shots.next;
    }
}
static void remember(u32 number,const Bytes& input,const Reply& reply)
{
    if (g_shots.history.size()>=64) g_shots.history.erase(g_shots.history.begin());
    g_shots.history.emplace(number,std::make_pair(input,reply));
}
static Reply decision_for(const Bytes& input,Decision decision)
{
    Reply reply;
    std::copy_n(input.begin(),28,reply.begin());
    reply.back()=u8(decision);
    return reply;
}
static const Loadout* approved_weapon(const Input& shot)
{
    if(shot.weapon_slot==255) {
        const auto received=g_returns.issued.find(shot.weapon_receipt);
        if(received==g_returns.issued.end())return nullptr;
        coop_world::EquipmentReceipt gear;
        if(!coop_world::decode_equipment(received->second.equipment,received->second.request.life,gear) ||
            gear.contents.form!=coop_world::InventoryForm::Weapon)return nullptr;
        if(gear.has_magazines && shot.ammo_type>=gear.bullets.types.size())return nullptr;
        const std::string issued_ammo=gear.has_magazines?gear.bullets.types[shot.ammo_type]:std::string();
        const auto key=std::make_pair(gear.item.section,gear.has_magazines?issued_ammo:"#"+std::to_string(shot.ammo_type));
        auto found=g_shots.earned_weapons.find(key);
        if(found==g_shots.earned_weapons.end()) {
            Loadout profile;
            if(!load_earned_weapon(g_character.choice.gear,key.first,shot.ammo_type,issued_ammo,profile))return nullptr;
            found=g_shots.earned_weapons.emplace(key,std::move(profile)).first;
        }
        return &found->second;
    }
    const unsigned key=(unsigned(shot.weapon_slot)<<8)|shot.ammo_type;
    auto found=g_shots.weapons.find(key);
    if(found==g_shots.weapons.end()) {
        Loadout profile;
        if(!load_weapon(g_character.choice.gear,shot.weapon_slot,shot.ammo_type,profile))return nullptr;
        found=g_shots.weapons.emplace(key,std::move(profile)).first;
    }
    return &found->second;
}

static bool ammunition(const coop_pickup::Result& receipt,std::map<std::string,unsigned>& counts)
{
    if(receipt.equipment.empty())return true;
    coop_world::EquipmentReceipt gear;
    return coop_world::decode_equipment(receipt.equipment,receipt.request.life,gear) && cartridge_counts(gear,counts);
}
static bool can_return(const coop_pickup::Result& receipt)
{
    std::map<std::string,unsigned> counts;
    if(!ammunition(receipt,counts))return false;
    for(const auto& entry:counts) {
        const auto available=g_shots.earned_rounds.find(entry.first);
        if(available==g_shots.earned_rounds.end() || available->second<entry.second)return false;
    }
    return true;
}
static bool account_delivery(const coop_pickup::Result& receipt,bool add)
{
    if(!add && !can_return(receipt))return false;
    std::map<std::string,unsigned> counts;
    if(!ammunition(receipt,counts))return false;
    for(const auto& entry:counts) {
        auto& balance=g_shots.earned_rounds[entry.first];
        if(add)balance+=entry.second;else balance-=entry.second;
    }
    return true;
}
static bool receive(u16 type,const u8* body,u16 size)
{
    if (g_peer.phase!=PH_LIVE || !g_window_active || !g_character_valid || !g_peer_identity[0]) return false;
    if (type==MSG_SHOT_RESULT) {
        if (g_session_host || size!=Reply{}.size() || body[28]>u8(Decision::Fired)) return false;
        const auto number=u32(coop_world_wire::get(body+24,4));
        const auto found=g_shots.pending.find(number);
        Reply reply;
        std::copy_n(body,size,reply.begin());
        if (found==g_shots.pending.end()) {
            const auto old=g_shots.history.find(number);
            if (old!=g_shots.history.end()) return old->second.second==reply;
            coop_world::Scope scope;
            return number && number<g_shots.next && coop_world_wire::decode(body,16,scope) &&
                scope==g_world_scope && coop_world_wire::get(body+16,8)==pickup_snapshot();
        }
        if (std::memcmp(body,found->second.data(),28)) return false;
        remember(number,found->second,reply);
        g_shots.pending.erase(found);
        Msg("* coop shot decision number=%u fired=%u",number,unsigned(body[28]));
        return true;
    }
    Input shot;
    if (!g_session_host || type!=MSG_SHOT || !decode(body,size,shot) || !(shot.scope==g_world_scope) ||
        shot.snapshot!=pickup_snapshot()) return false;
    const auto input=encode(shot);
    const auto old=g_shots.history.find(shot.number);
    if (old!=g_shots.history.end())
        return old->second.first==input && defer_action(MSG_SHOT_RESULT,old->second.second);
    if (shot.number<g_shots.next) {
        const auto grant=g_shots.granted.find(shot.number);
        if (grant!=g_shots.granted.end() && grant->second!=input) return false;
        return defer_action(MSG_SHOT_RESULT,decision_for(input,grant!=g_shots.granted.end() ? Decision::Fired : Decision::Refused));
    }
    if (shot.number!=g_shots.next) return false;
    const Loadout* profile=approved_weapon(shot);
    if(profile)g_shots.rounds.emplace(profile->ammo,profile->rounds);
    const u32 now=GetTickCount();
    Decision decision=Decision::Refused;
    u32 fire_stamp=now;
    if (!g_remote_dead && g_pickup.have_pose && u32(now-g_pickup.last_pose)<=2000 &&
        profile && !g_returns.pending.valid() && (!g_shots.fired || cadence(now,g_shots.last_fire,g_shots.interval,fire_stamp))) {
        const auto& entry=*profile;
        auto& kit=g_shots.rounds.at(entry.ammo);
        auto& earned=g_shots.earned_rounds[entry.ammo];
        auto& rounds=earned && (shot.weapon_slot==255 || !kit)?earned:kit;
        std::vector<u32> bullets;
        if (rounds && g_peer_bullets.size()+entry.projectiles<=128 &&
            launch(shot,entry,g_other_replica,g_character.x,g_character.y,g_character.z,bullets)) {
            decision=Decision::Fired;
            --rounds;
            g_shots.interval=entry.interval_ms;g_shots.fired=true;g_shots.last_fire=fire_stamp;
            for (const auto bullet:bullets)
                g_peer_bullets.emplace(bullet,PeerBullet{shot.scope,g_peer_identity,shot.number,{}});
            g_shots.granted.emplace(shot.number,input);
        }
    }
    const auto reply=decision_for(input,decision);
    remember(shot.number,input,reply);
    ++g_shots.next;
    if (profile) {
        const auto& entry=*profile;
        Msg("* coop shot host number=%u fired=%u rounds=%u weapon=%s cartridge=%s projectiles=%u",shot.number,
            unsigned(decision),g_shots.rounds.at(entry.ammo)+g_shots.earned_rounds[entry.ammo],entry.weapon.c_str(),entry.ammo.c_str(),
            decision==Decision::Fired?entry.projectiles:0u);
    } else Msg("* coop shot host number=%u fired=0 unfunded kit slot=%u ammo=%u",shot.number,unsigned(shot.weapon_slot),unsigned(shot.ammo_type));
    return defer_action(MSG_SHOT_RESULT,reply);
}
const char* impact(u32 bullet,u16 target,int bone,float power)
{
    const auto found=g_peer_bullets.find(bullet);
    if (found==g_peer_bullets.end() || !(found->second.scope==g_world_scope)) return nullptr;
    const auto life=dog_target(target);
    if (!life || bone<0 || !std::isfinite(power) || power<=0 || !found->second.targets.insert(life).second) return nullptr;
    Msg("* coop shot contact number=%u life=%u bone=%d power=%f",found->second.number,life,bone,power);
    return found->second.identity.c_str();
}
void removed(u32 bullet) { g_peer_bullets.erase(bullet); }
}
bool coop_request_pickup(uint16_t actor,uint16_t item,uint16_t from)
{
    if (g_session_host || g_peer.phase!=PH_LIVE || !g_window_active || !g_character_valid) return false;
    u32 owner=0;
    const auto life=coop_pickup::target(g_world_scope,actor,item,from,owner);
    if (!life) return false;
    const auto target=std::make_pair(life,owner);
    if (!g_local_dead && g_pickup.requested.life!=life && g_pickup.selected.size()<4096 &&
        std::find(g_pickup.selected.begin(),g_pickup.selected.end(),target)==g_pickup.selected.end())
        g_pickup.selected.push_back(target);
    return true;
}
bool coop_return_pending(uint16_t local)
{
    return local!=65535 && g_returns.local==local && g_returns.local_life &&
        coop_pickup::personal_life(local)==g_returns.local_life;
}
bool coop_mirror_common_inventory(uint16_t local)
{
    return !g_session_host && g_window_active && g_peer.phase==PH_LIVE && coop_pickup::destination(g_world_scope,local)!=0;
}
bool coop_request_drop(uint16_t actor,uint16_t local,uint16_t to)
{
    using namespace coop_pickup;
    if (g_session_host || g_peer.phase!=PH_LIVE || !g_window_active) return false;
    const auto found=g_returns.personal.find(local);
    if (found==g_returns.personal.end()) return to!=65535 && coop_mirror_common_inventory(to) && actor_owns(actor,local);
    if (personal_life(local)!=found->second.life) {
        g_returns.personal.erase(found);
        return to!=65535 && coop_mirror_common_inventory(to) && actor_owns(actor,local);
    }
    if (coop_return_pending(local)) return true;
    const u32 owner=to==65535 ? 0 : destination(g_world_scope,to);
    if (to!=65535 && !owner) return false;
    Result remaining=found->second.receipt;
    if (!read_personal(actor,local,found->second.life,remaining)) return true;
    if (g_local_dead || !g_pickup.ready || g_returns.next>4096) return true;
    if (g_returns.pending.valid() || g_pickup.delivery.request.valid() || g_pickup.requested.valid()) {
        const auto queued=std::find_if(g_returns.selected.begin(),g_returns.selected.end(),
            [&](const QueuedDeposit& q){return q.local==local && q.life==found->second.life;});
        if (queued==g_returns.selected.end() && g_returns.selected.size()<4096)
            g_returns.selected.push_back({actor,local,to,found->second.life,owner});
        return true;
    }
    Return request{{g_world_scope,pickup_snapshot(),g_returns.next,remaining.request.life,owner},remaining};
    if (!request.valid() || !request.funded_by(found->second.receipt,true) ||
        !defer_action(MSG_MEDKIT_RETURN,bytes(request,ReturnPhase::Intent))) return true;
    ++g_returns.next;
    g_returns.pending=request;
    g_returns.local=local;
    g_returns.local_life=found->second.life;
    g_returns.started=GetTickCount();
    return true;
}
static bool receive_return(const u8* body,u16 len)
{
    using namespace coop_pickup;
    using P=ReturnPhase;
    Return request;
    P phase;
    if (!g_character_valid || !g_pickup.ready || g_peer.phase!=PH_LIVE || !g_window_active ||
        !g_peer_identity[0] || !read(body,len,request,phase) || !pickup_current(request.action)) return false;
    const auto number=request.action.number;
    const auto escrow=request.reservation();
    auto found=g_returns.history.find(number);
    if (found!=g_returns.history.end() && !(found->second.request==request)) return false;
    const auto send=[&](P response){return defer_action(MSG_MEDKIT_RETURN,bytes(request,response));};
    if (g_session_host) {
        if (phase!=P::Intent && phase!=P::Withdrawn && phase!=P::Cancel) return false;
        if (found!=g_returns.history.end()) {
            auto& decision=found->second.phase;
            if (phase==P::Intent || decision!=P::Reserved) return send(decision);
            if (!(g_returns.pending==request)) return false;
            if (phase==P::Withdrawn) {
                // A script can lock or remove the body while the client withdraws.
                // The funded outbox then becomes a refund through normal delivery.
                if (request.action.owner && (g_remote_dead || !g_pickup.have_pose ||
                    u32(GetTickCount()-g_pickup.last_pose)>2000 || !drop_site(g_character.x,g_character.y,g_character.z,
                    g_pickup.crouched,g_other_replica,request.action.owner,g_returns.site))) {
                    g_pickup.delivery=escrow;
                    decision=P::Refunded;
                } else {
                    if (!publish_return(g_peer_identity,escrow,g_returns.site)) return false;
                    decision=P::Committed;
                }
                if(!coop_shot::account_delivery(request.item,false))return false;
                g_returns.issued.erase(bytes(request.item.request));
            } else {
                if (!clear_delivery(g_peer_identity,escrow)) return false;
                decision=P::Cancelled;
            }
            g_returns.pending={};
            return send(decision);
        }
        if (phase!=P::Intent || number!=g_returns.next || number>4096 || g_returns.pending.valid()) return false;
        const auto issued=g_returns.issued.find(bytes(request.item.request));
        P decision=P::Denied;
        if (issued!=g_returns.issued.end() && request.funded_by(issued->second,true) && coop_shot::can_return(request.item) &&
            !g_remote_dead && !g_pickup.delivery.request.valid() && g_pickup.have_pose &&
            u32(GetTickCount()-g_pickup.last_pose)<=2000 &&
            drop_site(g_character.x,g_character.y,g_character.z,g_pickup.crouched,g_other_replica,request.action.owner,g_returns.site)) {
            if (!reserve_return(g_peer_identity,escrow)) return false;
            g_returns.pending=request;
            g_returns.started=GetTickCount();
            decision=P::Reserved;
        }
        ++g_returns.next;
        g_returns.history.emplace(number,ReturnRecord{request,decision});
        return send(decision);
    }
    if (phase!=P::Denied && phase!=P::Reserved && phase!=P::Cancelled && phase!=P::Committed && phase!=P::Refunded) return false;
    if (found!=g_returns.history.end()) {
        const P previous=found->second.phase;
        if (previous==phase) return true;
        if (phase==P::Reserved && (previous==P::Committed || previous==P::Cancelled || previous==P::Refunded)) return true;
        if (phase==P::Reserved && (previous==P::Withdrawn || previous==P::Cancel)) return send(previous);
        if (!(((phase==P::Committed || phase==P::Refunded) && previous==P::Withdrawn) || (phase==P::Cancelled && previous==P::Cancel)))
            return false;
    } else if (phase!=P::Reserved && phase!=P::Denied) return false;
    if (!(g_returns.pending==request)) return false;
    if (phase==P::Reserved) {
        const bool removed=withdraw(g_returns.local,g_returns.local_life,request.item);
        if (removed) g_returns.personal.erase(g_returns.local);
        const auto response=removed ? P::Withdrawn : P::Cancel;
        g_returns.history.emplace(number,ReturnRecord{request,response});
        return send(response);
    }
    if (phase==P::Refunded) {
        if (g_pickup.delivery.request.valid()) return false;
        g_pickup.delivery=escrow;
        g_pickup.recovery=true;
        g_pickup.started=GetTickCount();
    }
    g_returns.history[number]={request,phase};
    g_returns.pending={};
    g_returns.local=65535;
    g_returns.local_life=0;
    Msg("* coop return final number=%u committed=%u",number,unsigned(phase==P::Committed));
    return true;
}
static bool receive_pickup(u16 type,const u8* body,u16 len)
{
    using namespace coop_pickup;
    if (g_peer.phase!=PH_LIVE || !g_window_active || !g_character_valid || !g_peer_identity[0]) return false;
    if (type==MSG_PICKUP_REQUEST) {
        Request request;
        if (!g_session_host || !g_pickup.ready || !read(body,len,request) || !pickup_current(request)) return false;
        const auto previous=g_pickup.results.find(request.number);
        if (previous!=g_pickup.results.end())
            return previous->second.request==request && defer_action(MSG_PICKUP_RESULT,bytes(previous->second));
        if (request.number!=g_pickup.next || g_pickup.results.size()>=4096 || g_pickup.delivery.request.valid() || g_returns.pending.valid()) return false;
        Result result{request};
        if (g_remote_dead) result.outcome=Outcome::Dead;
        else if (g_pickup.have_pose && u32(GetTickCount()-g_pickup.last_pose)<=2000 &&
            !claim(g_peer_identity,g_character.x,g_character.y,g_character.z,g_pickup.crouched,g_other_replica,result)) return false;
        if (result.outcome==Outcome::Granted) g_pickup.delivery=result;
        ++g_pickup.next;
        g_pickup.results.emplace(request.number,result);
        Msg("* coop pickup decision request=%u life=%u outcome=%u",request.number,request.life,unsigned(result.outcome));
        return defer_action(MSG_PICKUP_RESULT,bytes(result));
    }
    if (type==MSG_PICKUP_ACK) {
        Request request;
        if (!g_session_host || !read(body,len,request)) return false;
        if (g_pickup.delivery.request==request) {
            if (!coop_shot::account_delivery(g_pickup.delivery,true) || !clear_delivery(g_peer_identity,g_pickup.delivery)) return false;
            if(!wallet_amount(g_pickup.delivery))g_returns.issued[bytes(request)]=g_pickup.delivery;
            g_pickup.acknowledged.insert(bytes(request));
            Msg("* coop pickup delivered request=%u life=%u",request.number,request.life);
            g_pickup.delivery={};
            return true;
        }
        return g_pickup.acknowledged.count(bytes(request))!=0;
    }
    if (g_session_host) return false;
    const bool recovery=type==MSG_PICKUP_RECOVER;
    if (recovery) {
        if (g_pickup.ready) return false;
        g_pickup.ready=true;g_harvest.ready=true;
        if (!len) return true;
    }
    Result result;
    if ((!recovery && type!=MSG_PICKUP_RESULT) || !read(body,len,result) ||
        (recovery && result.outcome!=Outcome::Granted) || (!recovery && !pickup_current(result.request))) return false;
    if (!recovery) {
        const auto old=g_pickup.results.find(result.request.number);
        if (old!=g_pickup.results.end()) return old->second==result &&
            (result.outcome!=Outcome::Granted || defer_action(MSG_PICKUP_ACK,bytes(result.request)));
        if (!(g_pickup.requested==result.request)) return false;
    }
    if (g_pickup.delivery.request.valid()) return g_pickup.delivery==result;
    if (result.outcome!=Outcome::Granted) {
        g_pickup.results.emplace(result.request.number,result);
        g_pickup.requested={};
        Msg("* coop pickup refused request=%u life=%u reason=%u",result.request.number,result.request.life,unsigned(result.outcome));
        return true;
    }
    g_pickup.delivery=result;
    g_pickup.recovery=recovery;
    g_pickup.started=GetTickCount();
    return true;
}
static bool tick_pickup()
{
    using namespace coop_pickup;
    if (!g_window_active || g_peer.phase!=PH_LIVE || !g_character_valid || !g_peer_identity[0]) return true;
    if (g_returns.pending.valid() && u32(GetTickCount()-g_returns.started)>30000) return false;
    if (g_session_host && !g_pickup.ready) {
        const int found=load_delivery(g_peer_identity,g_pickup.delivery);
        if (found<0) return false;
        g_pickup.ready=true;
        if (found) {
            if (!defer_action(MSG_PICKUP_RECOVER,bytes(g_pickup.delivery))) return false;
        } else if (!defer_action(MSG_PICKUP_RECOVER,std::array<u8,0>{})) return false;
    }
    if (!g_session_host) {
        if (!g_returns.selected.empty() && !g_returns.pending.valid() && !g_pickup.delivery.request.valid() &&
            !g_pickup.requested.valid()) {
            const auto next=g_returns.selected.front();
            g_returns.selected.pop_front();
            if (personal_life(next.local)==next.life && (!next.owner || next.owner==destination(g_world_scope,next.to)))
                coop_request_drop(next.actor,next.local,next.to);
        }
        if (g_pickup.ready && !g_pickup.requested.valid() && !g_pickup.delivery.request.valid() && !g_returns.pending.valid() &&
            !g_pickup.selected.empty() && !g_local_dead) {
            const auto target=g_pickup.selected.front();
            Request request{g_world_scope,pickup_snapshot(),g_pickup.next,target.first,target.second};
            if (!request.valid() || !defer_action(MSG_PICKUP_REQUEST,bytes(request))) return false;
            g_pickup.requested=request;
            ++g_pickup.next;
            g_pickup.started=GetTickCount();
            g_pickup.selected.pop_front();
        }
        const auto& delivery=g_pickup.delivery;
        if ((g_pickup.requested.valid() || delivery.request.valid()) && u32(GetTickCount()-g_pickup.started)>30000) return false;
        if (delivery.request.valid() && (g_pickup.recovery || retired(delivery.request))) {
            if (!g_pickup.grant.server && !g_pickup.grant.cash && !spawn_grant(delivery,g_pickup.grant)) return false;
            const int done=finish_grant(delivery,g_pickup.grant);
            if (done<0) return false;
            if (done) {
                if(!g_pickup.grant.cash) {
                    const auto life=personal_life(g_pickup.grant.local);
                    if(!life)return false;
                    g_returns.personal[g_pickup.grant.local]={life,delivery};
                }
                if (!g_pickup.recovery) g_pickup.results.emplace(delivery.request.number,delivery);
                if (!defer_action(MSG_PICKUP_ACK,bytes(delivery.request))) return false;
                g_pickup.requested={}; g_pickup.delivery={}; g_pickup.grant={}; g_pickup.recovery=false;
            }
        }
    }
    if (!g_pickup.outgoing.empty() && !g_peer.out_len) {
        const auto& frame=g_pickup.outgoing.front();
        if (!queue_frame(frame.first,frame.second.data(),u16(frame.second.size()))) return false;
        g_pickup.outgoing.pop_front();
    }
    return true;
}
static bool flush_peer(CoopPeer& peer = g_peer)
{
	while (peer.out_len)
	{
		int sent = send(peer.sock, (const char*)peer.outbuf, (int)peer.out_len, 0);
		if (sent > 0)
		{
			u32 left = peer.out_len - (u32)sent;
			if (left)
				MoveMemory(peer.outbuf, peer.outbuf + sent, left);
			peer.out_len = left;
			continue;
		}
		int err = WSAGetLastError();
		if (sent < 0 && err == WSAEWOULDBLOCK)
			return true;
		return false;
	}
	return true;
}

static void become_idle()
{
    g_peer_bullets.clear();
    coop_world_journal_end();
    reset_world();
	release_ids();
	clear_peer_buffers();
	close_sock(g_listen);
	for (auto& peer : g_refused)
		close_sock(peer.sock);
	g_level[0] = 0;
	g_state = ST_IDLE;
	g_session_host = false;
	g_have_other = false;
	g_player = 0;
	g_other = 0;
	g_map = 0;
	g_world_scope = coop_world::Scope{};
	g_map_owner = 0;
	g_next_player = 1;
	g_remote_appearance = coop_wire::Appearance();
	g_last_pose = 0;
	g_local_dead = false;
	g_remote_dead = false;
    g_menu_client = false;
    g_peer_identity[0] = 0;
}

static bool loading_snapshot_in_use()
{
    return g_menu_client && g_world_phase == W_LOADING && coop_world_native_load_pending();
}

static bool cancel_pending_load()
{
    if (!loading_snapshot_in_use())
        return false;
    clear_peer_buffers();
    g_state = ST_CANCELLING_LOAD;
    Msg("* coop connection closed during native load; retaining snapshot until unload");
    FlushLog();
    return true;
}

static void on_peer_lost()
{
    if (cancel_pending_load())
        return;
    coop_world_abort();
    reset_world();
	coop_destroy_replica();
	g_remote_dead = false;
    g_peer_identity[0] = 0;
	bool handshake = g_peer.phase == PH_CONNECTING || g_peer.phase == PH_WAIT_HELLO || g_peer.phase == PH_WAIT_JOIN ||
		g_peer.phase == PH_WAIT_WELCOME || g_peer.phase == PH_WAIT_ID_READY ||
		g_peer.phase == PH_WAIT_APPEARANCE || g_peer.phase == PH_WAIT_REPLICA_READY ||
        g_peer.phase == PH_WAIT_MENU_WELCOME || g_peer.phase == PH_WAIT_WORLD;
	bool live = g_peer.phase == PH_LIVE;
	bool host = g_session_host;
	clear_peer_buffers();
	if (!host || g_state == ST_LEAVING)
	{
		// Клиент без живой сессии ещё не получил реплику. Обрыв до Welcome хвоста не оставляет.
		if (handshake)
			Msg("* coop drop before spawn");
		else if (live)
			Msg("* coop session close");
		become_idle();
		return;
	}
	if (handshake)
		Msg("* coop drop before spawn");
	if (live)
		Msg("* coop leave");
	g_have_other = false;
	g_other = 0;
	g_self_replica = g_other_replica = u16(-1);
	// The host keeps all issued numbers held until its session is Closed.
	g_state = ST_HOSTING;
}

// После последнего кадра закрываем только отправку и дочитываем вход.
// Иначе непрочитанный Join после Refuse может превратить закрытие в TCP reset.
static bool drain_close(CoopPeer& peer)
{
	if ((u32)(GetTickCount() - peer.started) >= COOP_CLOSE_MS)
	{
		if (peer.out_len)
			Msg("! coop close before output drained");
		return true;
	}
	if (!flush_peer(peer))
		return true;
	if (peer.out_len)
		return false;
	if (!peer.send_shutdown)
	{
		if (shutdown(peer.sock, 1) != 0) // SD_SEND, Winsock 1
			return true;
		peer.send_shutdown = true;
	}
	u8 discarded[1024];
	for (u32 read = 0; read < COOP_READ_BUDGET;)
	{
		int got = recv(peer.sock, (char*)discarded, sizeof(discarded), 0);
		if (got > 0)
			read += (u32)got;
		else
			return got == 0 || WSAGetLastError() != WSAEWOULDBLOCK;
	}
	return false;
}

static void pump_close()
{
	if (drain_close(g_peer))
		on_peer_lost();
}

static void begin_close()
{
	g_peer.phase = PH_CLOSING;
	g_peer.started = GetTickCount();
	pump_close();
}

static void pump_refused()
{
	for (auto& peer : g_refused)
	{
		if (peer.sock != INVALID_SOCKET && drain_close(peer))
			close_sock(peer.sock);
	}
}

static void send_refuse_on(SOCKET sock, u16 reason)
{
	for (auto& peer : g_refused)
	{
		if (peer.sock != INVALID_SOCKET)
			continue;
		peer = CoopPeer();
		peer.sock = sock;
		peer.started = GetTickCount();
		wr_u16(peer.outbuf, 2);
		wr_u16(peer.outbuf + 2, MSG_REFUSE);
		wr_u16(peer.outbuf + 4, reason);
		peer.out_len = 6;
		pump_refused();
		return;
	}
	Msg("! coop refusal queue full");
	closesocket(sock);
}

static void refuse_peer(u16 reason)
{
	Msg("! coop refuse %s", refuse_name(reason));
	u8 body[2];
	wr_u16(body, reason);
	if (queue_frame(MSG_REFUSE, body, 2))
		begin_close();
	else
		on_peer_lost();
}

static void accept_clients()
{
	if (g_listen == INVALID_SOCKET)
		return;
	for (u32 accepted = 0; accepted < 8; ++accepted)
	{
		SOCKET incoming = accept(g_listen, NULL, NULL);
		if (incoming == INVALID_SOCKET)
			return;
		set_nonblock(incoming);
		// Уже есть рукопожатие или живой клиент. Этот сокет — третий игрок.
		if (g_peer.sock != INVALID_SOCKET)
		{
			Msg("! coop refuse third");
			send_refuse_on(incoming, REFUSE_THIRD);
			continue;
		}
        if (!coop_local_alive() || g_local_dead)
        {
            Msg("! coop join rejected: host actor is dead; leave and load before a new session");
            closesocket(incoming);
            continue;
        }
        g_peer = CoopPeer();
        g_peer.sock = incoming;
		g_peer.phase = PH_WAIT_HELLO;
		g_peer.started = GetTickCount();
	}
}

static bool finish_connect()
{
	if (g_peer.phase != PH_CONNECTING)
		return true;
	fd_set write_set;
	fd_set error_set;
	FD_ZERO(&write_set);
	FD_ZERO(&error_set);
	FD_SET(g_peer.sock, &write_set);
	FD_SET(g_peer.sock, &error_set);
	timeval wait;
	wait.tv_sec = 0;
	wait.tv_usec = 0;
	int ready = select(0, NULL, &write_set, &error_set, &wait);
	if (ready == 0)
		return true;
	if (ready < 0)
		return false;
	int err = 0;
	int len = sizeof(err);
	if (getsockopt(g_peer.sock, SOL_SOCKET, SO_ERROR, (char*)&err, &len) != 0)
		return false;
	if (err != 0 || FD_ISSET(g_peer.sock, &error_set))
	{
		Msg("! coop connect failed %d", err);
		return false;
	}
    if (g_menu_client)
    {
        u8 hello[2]; wr_u16(hello, COOP_PROTO);
        if (!queue_frame(MSG_HELLO, hello, 2) || !queue_frame(MSG_MENU_JOIN, (const u8*)g_identity, 32)) return false;
        g_peer.phase = PH_WAIT_MENU_WELCOME;
        Msg("* coop menu connected; waiting for host world offer");
        return flush_peer();
    }
    const char* level = g_level;
    u16 name_len = (u16)xr_strlen(level);
	u8 hello[2];
	wr_u16(hello, COOP_PROTO);
	u8 join[2 + COOP_MAX_NAME + COOP_ID_BYTES];
	wr_u16(join, name_len);
	CopyMemory(join + 2, level, name_len);
	if (!ids_valid() || g_id_server->CoopIDs().Snapshot(join + 2 + name_len, COOP_ID_BYTES) != g_id_epoch)
		return false;
	if (!queue_frame(MSG_HELLO, hello, 2) || !queue_frame(MSG_JOIN, join, (u16)(2 + name_len + COOP_ID_BYTES)))
		return false;
	g_peer.phase = PH_WAIT_WELCOME;
	Msg("* coop hello level=%s", level);
	return flush_peer();
}

static void apply_welcome(const u8* body, u16 body_len)
{
	if (body_len != 30)
	{
		Msg("! coop welcome frame rejected");
		on_peer_lost();
		return;
	}
	u16 self_id = rd_u16(body);
	u16 host_id = rd_u16(body + 2);
	u16 map_id = rd_u16(body + 4);
	u16 owner = rd_u16(body + 6);
	u16 proto = rd_u16(body + 8);
	u16 self_replica = rd_u16(body + 10);
	u16 other_replica = rd_u16(body + 12);
    coop_world::Scope scope;
    if (!coop_world_wire::decode(body + 14, 16, scope) || scope.map != map_id ||
        scope.authority_epoch != 1 || (g_world_scope.valid() && !(scope == g_world_scope)))
    { Msg("! coop welcome world scope rejected"); on_peer_lost(); return; }
	// Клиент авторитетом этой карты не становится. Чужой map_owner не записываем.
	if (proto != COOP_PROTO || self_id == 0 || map_id != COOP_MAP_ID || owner == 0 || owner == self_id || host_id != owner)
	{
		Msg("! coop welcome rejected proto=%u map=%u owner=%u self=%u host=%u", proto, map_id, owner, self_id, host_id);
		on_peer_lost();
		return;
	}
	if (!ids_valid() || self_replica == other_replica ||
		!g_id_server->CoopIDs().Reserve(self_replica, g_id_epoch) ||
		!g_id_server->CoopIDs().Reserve(other_replica, g_id_epoch))
	{
		refuse_peer(REFUSE_TAKEN_ID);
		return;
	}
	g_player = self_id;
	g_other = host_id;
	g_self_replica = self_replica;
	g_other_replica = other_replica;
	g_map = map_id;
    g_world_scope = scope;
	g_map_owner = owner;
	g_session_host = false;
	g_peer.phase = PH_WAIT_ID_READY;
	u8 ready[4];
	wr_u16(ready, self_replica);
	wr_u16(ready + 2, other_replica);
	if (!queue_frame(MSG_ID_READY, ready, sizeof(ready)))
		on_peer_lost();
	else
		Msg("* coop ids reserved self=%u other=%u, waiting for host", self_replica, other_replica);
}

static bool reserve_replica_ids(const u8* remote_used)
{
	if (!ids_valid())
		return false;
	u8 local_used[COOP_ID_BYTES];
	if (g_id_server->CoopIDs().Snapshot(local_used, sizeof(local_used)) != g_id_epoch)
		return false;
	u16 chosen[2];
	u32 count = 0;
	// u32 cannot wrap from 65534 to 0; 0 and 0xffff are never candidates.
	for (u32 id = 1; id < 65535 && count < 2; ++id)
	{
		u8 bit = u8(1u << (id % 8));
		if ((remote_used[id / 8] | local_used[id / 8]) & bit)
			continue;
		if (g_id_server->CoopIDs().Reserve(u16(id), g_id_epoch))
			chosen[count++] = u16(id);
	}
	if (count != 2)
	{
		Msg("! coop object id space exhausted; no spawn");
		return false;
	}
	g_self_replica = chosen[0];
	g_other_replica = chosen[1];
	return true;
}

static void send_welcome(const u8* remote_used)
{
	if (g_next_player == 0 || g_next_player == g_player)
	{
		Msg("! coop player id space exhausted");
		on_peer_lost();
		return;
	}
	if (!reserve_replica_ids(remote_used))
	{
		on_peer_lost();
		return;
	}
	u16 client_id = g_next_player;
	u8 body[30];
	wr_u16(body, client_id);
	wr_u16(body + 2, g_player);
	wr_u16(body + 4, COOP_MAP_ID);
	// map_owner — player_id хоста, отдельное поле от роли сокета.
	wr_u16(body + 6, g_player);
	wr_u16(body + 8, COOP_PROTO);
	wr_u16(body + 10, g_other_replica);
	wr_u16(body + 12, g_self_replica);
    std::array<uint8_t,16> scope;
    if (!coop_world_wire::encode(g_world_scope, scope)) { on_peer_lost(); return; }
    CopyMemory(body + 14, scope.data(), scope.size());
	if (!queue_frame(MSG_WELCOME, body, sizeof(body)) || !flush_peer())
	{
		Msg("* coop drop before spawn");
		on_peer_lost();
		return;
	}
	g_next_player++;
	g_other = client_id;
	g_map = COOP_MAP_ID;
	g_map_owner = g_player;
	g_peer.phase = PH_WAIT_ID_READY;
	Msg("* coop offer player=%u self_replica=%u other_replica=%u", client_id, g_self_replica, g_other_replica);
}

static bool send_appearance()
{
    coop_wire::Appearance appearance;
    if (!coop_capture_appearance(appearance) || !coop_validate_appearance(appearance))
    {
        refuse_peer(REFUSE_VISUAL);
        return false;
    }
    u8 body[1024];
    coop_wire::Writer writer(body, sizeof(body));
    writer.appearance(appearance);
    if (!writer.ok || !queue_frame(MSG_APPEARANCE, body, u16(writer.size)))
    {
        on_peer_lost();
        return false;
    }
    g_peer.phase = PH_WAIT_APPEARANCE;
    return true;
}

static bool start_window()
{
    if(!coop_world_export_window(g_tail_checkpoint,g_tail_bytes,g_tail_after,g_tail_head))return false;
    g_tail_offset=0;g_window_active=true;g_window_started=g_window_last=GetTickCount();
    u8 offer[24];coop_world_wire::put(offer,g_tail_after,8);coop_world_wire::put(offer+8,g_tail_head,8);
    coop_world_wire::write32(offer+16,u32(g_tail_bytes.size()));coop_world_wire::write32(offer+20,coop_world_wire::checksum(g_tail_bytes.data(),g_tail_bytes.size()));
    if(!queue_frame(MSG_TAIL_BEGIN,offer,24))return false;
    g_world_phase=W_TAIL_SENDING;return true;
}
static bool send_window()
{
    for(unsigned budget=0;budget<16;++budget) {
        if(!flush_peer())return false;if(g_peer.out_len)break;
        if(g_tail_offset==g_tail_bytes.size()) {
            if(!queue_frame(MSG_TAIL_END,nullptr,0) || !coop_world_window_sent(g_tail_checkpoint,g_tail_after,g_tail_head))return false;
            g_tail_bytes.clear();g_world_phase=W_TAIL_WAIT_APPLIED;break;
        }
        const u32 count=(std::min)(u32(4096),u32(g_tail_bytes.size())-g_tail_offset);
        u8 chunk[4100];coop_world_wire::write32(chunk,g_tail_offset);CopyMemory(chunk+4,g_tail_bytes.data()+g_tail_offset,count);
        if(!queue_frame(MSG_TAIL_CHUNK,chunk,u16(count+4)))return false;g_tail_offset+=count;
    }
    return true;
}
static bool write_window_phase(const coop_world::RootSpawnReplayPlan& plan)
{
    return coop_world_apply_root_spawn_plan(g_world_scope,plan);
}
static bool finish_window_application()
{
    if(!g_window_replay.applying())return true;
    coop_world::SelectedReplayFailure failure;
    const u32 started=coop_presentation_time_ms();
    const auto can_start_phase=[&] {
        return g_peer.phase!=PH_LIVE || u32(coop_presentation_time_ms()-started)<3;
    };
    const int complete=g_window_replay.advance(write_window_phase,[]{return coop_world_finish_root_removals(g_world_scope);},failure,can_start_phase);
    if(complete<0) {
        Msg("! coop window completion rejected error=%u sequence=%llu life=%u",unsigned(failure.error),(unsigned long long)failure.sequence,failure.life);
        FlushLog();return false;
    }
    if(!complete)return true;
    const bool live=g_peer.phase==PH_LIVE;
        std::array<uint8_t,32> cp;coop_world_wire::encode_journal_checkpoint(g_tail_range.checkpoint,cp);
        u8 ack[48];CopyMemory(ack,cp.data(),32);coop_world_wire::put(ack+32,g_tail_after,8);coop_world_wire::put(ack+40,g_tail_head,8);
        if(!queue_frame(MSG_TAIL_APPLIED,ack,48))return false;
        g_world_phase=live?W_LOADED:W_WAIT_CONFIRM;
        Msg("* coop window applied snapshot=%llu after=%llu head=%llu records=%u live=%u",
            (unsigned long long)g_tail_range.checkpoint.snapshot_id,(unsigned long long)g_tail_after,(unsigned long long)g_tail_head,unsigned(g_tail_range.records.size()),live?1:0);
    return true;
}
static bool receive_window(u16 type,const u8* body,u16 size)
{
    const bool live=g_peer.phase==PH_LIVE;
    if(!g_session_host && type==MSG_TAIL_BEGIN && size==24 && g_window_replay.active() &&
        ((!live && g_world_phase==W_WAIT_CONFIRM) || (live && g_world_phase==W_LOADED))) {
        g_tail_after=coop_world_wire::get(body,8);g_tail_head=coop_world_wire::get(body+8,8);
        if(g_tail_after!=g_window_replay.applied() || g_tail_head<g_tail_after || g_tail_head-g_tail_after>coop_world_wire::journal_record_limit)return false;
        g_tail_receiver.clear();
        if(!g_tail_receiver.begin(g_window_replay.state().checkpoint,g_tail_after,coop_world_wire::read32(body+16),coop_world_wire::read32(body+20)))return false;
        g_window_started=GetTickCount();g_world_phase=W_TAIL_RECEIVING;return true;
    }
    if(!g_session_host && g_world_phase==W_TAIL_RECEIVING && type==MSG_TAIL_CHUNK && size>4)
        return g_tail_receiver.append(coop_world_wire::read32(body),body+4,size-4);
    if(!g_session_host && g_world_phase==W_TAIL_RECEIVING && type==MSG_TAIL_END && !size) {
        if(!g_tail_receiver.finish(g_tail_range) || g_tail_range.head!=g_tail_head)return false;
        coop_world::SelectedReplayFailure failure;
        if(!g_window_replay.prepare(g_tail_range,write_window_phase,failure,live)) {
            Msg("! coop window apply rejected error=%u sequence=%llu life=%u",unsigned(failure.error),(unsigned long long)failure.sequence,failure.life);
            for(const auto& record:g_tail_range.records)if(record.sequence==failure.sequence) {
                char hex[129]={};const char* digits="0123456789abcdef";
                const size_t count=std::min<size_t>(record.payload.size(),64);
                for(size_t i=0;i<count;++i){hex[i*2]=digits[record.payload[i]>>4];hex[i*2+1]=digits[record.payload[i]&15];}
                Msg("! coop rejected record kind=%u bytes=%u prefix=%s",unsigned(record.kind),unsigned(record.payload.size()),hex);
            }
            FlushLog();return false;
        }
        if(g_window_replay.phase_count()>1) {
            Msg("* coop ordered window snapshot=%llu after=%llu head=%llu phases=%u",(unsigned long long)g_tail_range.checkpoint.snapshot_id,
                (unsigned long long)g_tail_after,(unsigned long long)g_tail_head,unsigned(g_window_replay.phase_count()));
            if(live)return true; // pump_peer's caller advances it once this frame.
        }
        return finish_window_application();
    }
    if(g_session_host && g_world_phase==W_TAIL_WAIT_APPLIED && type==MSG_TAIL_APPLIED && size==48) {
        coop_world_wire::SnapshotCheckpoint cp;
        if(!coop_world_wire::decode_journal_checkpoint(body,32,cp) || !(cp==g_tail_checkpoint) ||
            coop_world_wire::get(body+32,8)!=g_tail_after || coop_world_wire::get(body+40,8)!=g_tail_head ||
            !coop_world_window_ack(cp,g_tail_after,g_tail_head))return false;
        if(!live && !queue_frame(MSG_WORLD_CONFIRMED,nullptr,0))return false;
        g_world_phase=W_LOADED;
        Msg("* coop window ACK snapshot=%llu after=%llu head=%llu live=%u",(unsigned long long)cp.snapshot_id,
            (unsigned long long)g_tail_after,(unsigned long long)g_tail_head,live?1:0);return true;
    }
    return false;
}

static bool handle_frame(u16 type, const u8* body, u16 body_len)
{
    if (g_session_host && !coop_world_window_ok()) { Msg("! coop bootstrap journal tail lost; reconnect required");on_peer_lost();return false; }
    if(type==MSG_TAIL_BEGIN || type==MSG_TAIL_CHUNK || type==MSG_TAIL_END || type==MSG_TAIL_APPLIED) {
        if(g_window_active && (g_peer.phase==PH_WAIT_WORLD || g_peer.phase==PH_LIVE) && receive_window(type,body,body_len)) {
            g_boot_received=GetTickCount();return true;
        }
        Msg("! coop unexpected CJR2 frame %u",type);on_peer_lost();return false;
    }
    // Heartbeat queued before CharacterReady may arrive during id admission.
    if (g_character_valid && g_peer.phase != PH_LIVE && type == MSG_BOOT_HEARTBEAT && !body_len) {
        g_boot_received = GetTickCount(); return true;
    }
	if (g_session_host && g_peer.phase == PH_WAIT_HELLO)
	{
		if (type != MSG_HELLO || body_len != 2)
		{
			Msg("! coop hello frame rejected");
			on_peer_lost();
			return false;
		}
		u16 proto = rd_u16(body);
		if (proto != COOP_PROTO)
		{
			refuse_peer(REFUSE_PROTOCOL);
			return false;
		}
		g_peer.phase = PH_WAIT_JOIN;
		return true;
	}
    if (g_session_host && g_peer.phase == PH_WAIT_JOIN && type == MSG_MENU_JOIN)
    {
        if (!coop_valid_identity((const char*)body, body_len)) { refuse_peer(REFUSE_IDENTITY); return false; }
        CopyMemory(g_peer_identity, body, 32); g_peer_identity[32] = 0; xr_strlwr(g_peer_identity);
        if (!xr_strcmp(g_peer_identity, g_identity)) { refuse_peer(REFUSE_IDENTITY); return false; }
        const u16 length = u16(xr_strlen(g_level));
        u8 offer[50 + COOP_MAX_NAME]; CopyMemory(offer, g_identity, 32); wr_u16(offer + 32, length);
        CopyMemory(offer + 34, g_level, length);
        std::array<uint8_t,16> scope;
        if (!coop_world_wire::encode(g_world_scope, scope)) { on_peer_lost(); return false; }
        CopyMemory(offer + 34 + length, scope.data(), scope.size());
        if (!queue_frame(MSG_MENU_WELCOME, offer, u16(50 + length))) { on_peer_lost(); return false; }
        g_peer.phase = PH_WAIT_WORLD;
        g_boot_received = g_boot_sent = GetTickCount();
        g_world_phase = W_CHARACTER_OFFER; g_world_started = GetTickCount();
        Msg("* coop menu peer identified; checking character for world level=%s", g_level);
        return true;
    }
    if (!g_session_host && g_peer.phase == PH_WAIT_MENU_WELCOME && type == MSG_MENU_WELCOME)
    {
        if (body_len < 51 || !coop_valid_identity((const char*)body, 32)) { on_peer_lost(); return false; }
        const u16 length = rd_u16(body + 32);
        if (!length || length > COOP_MAX_NAME || 50u + length != body_len || memchr(body + 34, 0, length))
        { on_peer_lost(); return false; }
        coop_world::Scope scope;
        if (!coop_world_wire::decode(body + 34 + length, 16, scope) ||
            scope.map != COOP_MAP_ID || scope.authority_epoch != 1)
        { on_peer_lost(); return false; }
        CopyMemory(g_peer_identity, body, 32); g_peer_identity[32] = 0; xr_strlwr(g_peer_identity);
        if (!xr_strcmp(g_peer_identity, g_identity)) { on_peer_lost(); return false; }
        CopyMemory(g_level, body + 34, length); g_level[length] = 0;
        g_world_scope = scope;
        g_peer.phase = PH_WAIT_WORLD; g_state = ST_AWAIT_WORLD;
        g_boot_received = g_boot_sent = GetTickCount();
        g_world_phase = W_CHARACTER_OFFER; g_world_started = GetTickCount();
        Msg("* coop waiting for character offer level=%s", g_level);
        return true;
    }
    if (g_peer.phase == PH_WAIT_WORLD)
    {
        if (type == MSG_BOOT_HEARTBEAT && body_len == 0) { g_boot_received = GetTickCount(); return true; }
        if ((type == MSG_LEAVE && g_session_host && body_len == 0) ||
            (type == MSG_SESSION_CLOSE && !g_session_host && body_len == 0))
        { on_peer_lost(); return false; }
        bool valid = false;
        if (!g_session_host && g_world_phase == W_CHARACTER_OFFER && type == MSG_CHARACTER_REQUEST && body_len == 1 && body[0] >= 1 && body[0] <= 3) {
            g_character_eco = body[0]; g_character_ui_pending = true;
            g_world_phase = W_AWAIT_CHARACTER; g_state = ST_AWAIT_CHARACTER; valid = true;
        } else if (g_session_host && g_world_phase == W_AWAIT_CHARACTER && type == MSG_CHARACTER_CREATE) {
            coop_character_wire::Choice choice;
            if (coop_character_wire::decode(body, body_len, choice) && coop_character_validate(choice, g_level, g_character)) {
                const auto data = coop_character_wire::encode(g_character);
                valid = queue_frame(MSG_CHARACTER_ACCEPTED, data.data(), u16(data.size()));
                if (valid) { g_character_valid = true; g_world_phase = W_SNAPSHOT; g_world_started = GetTickCount(); }
            }
        } else if (!g_session_host && (g_world_phase == W_CHARACTER_OFFER || g_world_phase == W_WAIT_ACCEPT) && type == MSG_CHARACTER_ACCEPTED) {
            coop_character_wire::Profile profile;
            if (coop_character_wire::decode(body,body_len,profile) && !xr_strcmp(profile.level,g_level) &&
                ((g_world_phase == W_CHARACTER_OFFER && profile.returning) ||
                 (g_world_phase == W_WAIT_ACCEPT && !profile.returning && coop_character_wire::encode(profile.choice) == coop_character_wire::encode(g_character.choice)))) {
                g_character = profile; g_character_valid = true; g_world_phase = W_RECEIVING;
                g_state = ST_AWAIT_WORLD; g_world_started = GetTickCount(); valid = true;
            }
        } else if (g_session_host && g_world_phase == W_LOADED && type == MSG_CHARACTER_READY && !body_len && g_character_valid) {
            g_peer.phase = PH_WAIT_JOIN; g_peer.started = GetTickCount(); valid = true;
        }
        if (valid) { g_boot_received = GetTickCount(); return true; }
        if (!g_session_host && g_world_phase == W_RECEIVING) {
            if (type == MSG_WORLD_BEGIN) {
                valid = g_bundle.begin(g_world_scope,body,body_len,g_world);
            }
            else if (type == MSG_WORLD_CHUNK) valid = g_bundle.append(body, body_len,g_world);
            else if (type == MSG_WORLD_END && g_bundle.finish(body_len,g_world) && coop_world_install(g_world, g_world_scope)) {
                Msg("* coop bundle received snapshot=%llu base=%llu bytes=%u verified=1 applied=0",
                    static_cast<unsigned long long>(g_bundle.manifest.checkpoint().snapshot_id),
                    static_cast<unsigned long long>(g_bundle.manifest.checkpoint().base_sequence),
                    static_cast<unsigned>(g_bundle.baseline.size()));
                valid = coop_world::decode_snapshot_ids(g_world.files[2].data(),g_world.files[2].size(),g_client_catalog) && queue_frame(MSG_WORLD_LOADING, nullptr, 0);
                if (valid) {
                    g_world.clear(); g_world_phase = W_LOADING; g_state = ST_LOADING_WORLD;
                    g_world_start_pending = true; g_world_started = GetTickCount();
                }
            }
        } else if (g_session_host && g_world_phase == W_WAIT_LOADING && type == MSG_WORLD_LOADING && !body_len) {
            g_world_phase = W_LOADING; g_world_started = GetTickCount(); valid = true;
        } else if (g_session_host && g_world_phase==W_LOADING && type==MSG_WORLD_LOADED) {
            coop_world_wire::SnapshotCheckpoint requested;
            if(coop_world_wire::decode_journal_checkpoint(body,body_len,requested) && requested.scope==g_world_scope) {
                g_tail_checkpoint=requested;valid=start_window();
            }
        } else if (!g_session_host && g_world_phase==W_WAIT_CONFIRM && type==MSG_WORLD_CONFIRMED && !body_len && g_tail_receiver.complete()) {
            g_world_phase = W_APPLY_CHARACTER; g_state = ST_AWAIT_CHARACTER; valid = g_character_valid;
            g_world_started = GetTickCount();
            Msg("* coop host world loaded; applying accepted character");
        }
        if (valid) { g_boot_received = GetTickCount(); return true; }
        Msg("! coop unexpected world bootstrap frame %u", type); on_peer_lost(); return false;
    }
	if (g_session_host && g_peer.phase == PH_WAIT_JOIN)
	{
		if (type != MSG_JOIN || body_len < 2)
		{
			Msg("! coop join frame rejected");
			on_peer_lost();
			return false;
		}
        if (!g_character_valid || !g_window_active || g_world_phase!=W_LOADED) {
            if (!loaded_join_diagnostic()) {
                Msg("! coop peer must load the host world from the main menu");
                refuse_peer(REFUSE_LEVEL);
                return false;
            }
            Msg("* coop diagnostic loaded-level peer; world replication disabled");
        }
		u16 name_len = rd_u16(body);
		if (name_len > COOP_MAX_NAME || (u32)name_len + 2u + COOP_ID_BYTES != body_len || memchr(body + 2, 0, name_len))
		{
			Msg("! coop join frame rejected");
			on_peer_lost();
			return false;
		}
		char remote[COOP_MAX_NAME + 1];
		if (name_len)
			CopyMemory(remote, body + 2, name_len);
		remote[name_len] = 0;
		const char* local = g_level;
		if (remote[0] == 0 || xr_strcmp(local, remote) != 0)
		{
			Msg("! coop refuse level local=%s remote=%s", local, remote);
			refuse_peer(REFUSE_LEVEL);
			return false;
		}
		send_welcome(body + 2 + name_len);
		return g_peer.sock != INVALID_SOCKET;
	}
	if (!g_session_host && g_peer.phase == PH_WAIT_WELCOME && type == MSG_WELCOME)
	{
		apply_welcome(body, body_len);
		return g_peer.sock != INVALID_SOCKET;
	}
	if (type == MSG_REFUSE && body_len == 2 &&
		((!g_session_host && (g_peer.phase == PH_WAIT_WELCOME || g_peer.phase == PH_WAIT_MENU_WELCOME)) || g_peer.phase == PH_WAIT_ID_READY ||
         g_peer.phase == PH_WAIT_APPEARANCE || g_peer.phase == PH_WAIT_REPLICA_READY))
	{
		u16 reason = rd_u16(body);
		Msg("! coop refuse %s", refuse_name(reason));
		on_peer_lost();
		return false;
	}
	if (g_peer.phase == PH_WAIT_ID_READY && type == MSG_ID_READY && body_len == 4 && ids_valid())
	{
		u16 client_replica = g_session_host ? g_other_replica : g_self_replica;
		u16 host_replica = g_session_host ? g_self_replica : g_other_replica;
		if (rd_u16(body) != client_replica || rd_u16(body + 2) != host_replica)
		{
			Msg("! coop id confirmation mismatch");
			on_peer_lost();
			return false;
		}
		if (g_session_host && (!queue_frame(MSG_ID_READY, body, body_len) || !flush_peer()))
		{
			on_peer_lost();
			return false;
		}
        return send_appearance();
    }
    if (g_peer.phase == PH_WAIT_APPEARANCE && type == MSG_APPEARANCE)
    {
        coop_wire::Appearance appearance;
        coop_wire::Reader reader(body, body_len);
        reader.appearance(appearance);
        if (!reader.done()) { on_peer_lost(); return false; }
        if (!coop_validate_appearance(appearance)) { refuse_peer(REFUSE_VISUAL); return false; }
        g_remote_appearance = appearance;
        u8 ready[2]; wr_u16(ready, g_other_replica);
        if (!queue_frame(MSG_REPLICA_READY, ready, sizeof(ready))) { on_peer_lost(); return false; }
        g_peer.phase = PH_WAIT_REPLICA_READY;
        return true;
    }
    if (g_peer.phase == PH_WAIT_REPLICA_READY && type == MSG_REPLICA_READY && body_len == 2 &&
        rd_u16(body) == g_self_replica && ids_valid())
    {
        if (!coop_create_replica(g_id_server, g_id_epoch, g_other_replica, g_remote_appearance))
        {
            refuse_peer(REFUSE_TAKEN_ID);
            return false;
        }
        g_last_pose = coop_presentation_time_ms() - 100;
        g_have_other = true;
        g_peer.phase = PH_LIVE;
		g_state = ST_INMAP;
        if (g_session_host && g_character_valid && !coop_character_store(g_peer_identity,g_character)) {
            Msg("! coop failed to commit character profile"); on_peer_lost(); return false;
        }
        if (g_session_host && !coop_world_window_ok()) { Msg("! coop bootstrap journal tail lost before commit");on_peer_lost();return false; }
        // Keep the cursor: the next live window starts at the last applied ACK.
		Msg("* coop welcome player=%u map=%u map_owner=%u self_replica=%u replica=%u",
			g_player, g_map, g_map_owner, g_self_replica, g_other_replica);
		return true;
	}
	if (g_peer.phase != PH_LIVE)
	{
		Msg("! coop unexpected handshake frame %u", type);
		on_peer_lost();
		return false;
	}
	if (type == MSG_LEAVE && g_session_host && body_len == 0)
	{
		on_peer_lost();
		return false;
	}
	if (type == MSG_SESSION_CLOSE && !g_session_host && body_len == 0)
	{
		Msg("* coop session close");
		// Уровень не перезагружается: закрывается только сокет.
		g_peer.phase = PH_NONE;
		on_peer_lost();
		return false;
	}
    if(type==MSG_STALKER_VIEW) {
        coop_stalker_view::Frame frame;
        if(g_session_host || !g_window_active || !coop_stalker_view::decode(body,body_len,frame) ||
            !(frame.scope==g_world_scope) || frame.snapshot!=pickup_snapshot()) {
            Msg("! coop stalker view rejected");on_peer_lost();return false;
        }
        coop_stalker_view::receive(frame);return true;
    }
    if(type==MSG_HARVEST) {
        if(coop_harvest::receive(body,body_len))return true;
        Msg("! coop harvest message rejected");on_peer_lost();return false;
    }
    if (type==MSG_MEDKIT_RETURN) {
        if (receive_return(body,body_len)) return true;
        Msg("! coop medkit return rejected"); on_peer_lost(); return false;
    }
    if (type==MSG_SHOT || type==MSG_SHOT_RESULT) {
        if (coop_shot::receive(type,body,body_len)) return true;
        Msg("! coop shot frame rejected type=%u",unsigned(type)); on_peer_lost(); return false;
    }
    if (type>=MSG_PICKUP_REQUEST && type<=MSG_PICKUP_RECOVER) {
        if (receive_pickup(type,body,body_len)) return true;
        Msg("! coop pickup frame rejected type=%u",unsigned(type)); on_peer_lost(); return false;
    }
    if (type == MSG_POSE)
    {
        coop_wire::Pose pose;
        coop_wire::Reader reader(body, body_len); reader.pose(pose);
        if (!reader.done()) { on_peer_lost(); return false; }
        if (!g_remote_dead) {
            coop_apply_pose(pose);
            if (g_session_host && g_character_valid) {
                g_pickup.have_pose=true; g_pickup.last_pose=GetTickCount();
                g_pickup.crouched=(pose.movement&1)!=0;
                g_character.x = pose.x; g_character.y = pose.y; g_character.z = pose.z; g_character.yaw = pose.yaw;
                if (!coop_character_store(g_peer_identity,g_character)) { on_peer_lost(); return false; }
            }
        }
        return true;
    }
    if (type == MSG_DIED && body_len == 0)
    {
        if (!g_remote_dead)
        {
            g_remote_dead = true;
            coop_freeze_replica();
            Msg("* coop player died player=%u replica=%u; session continues", g_other, g_other_replica);
        }
        return true;
    }
	Msg("! coop unexpected live frame %u", type);
	on_peer_lost();
	return false;
}

static bool parse_frames()
{
	while (g_peer.sock != INVALID_SOCKET && g_peer.in_len >= 4)
	{
		u16 body_len = rd_u16(g_peer.inbuf);
		u16 type = rd_u16(g_peer.inbuf + 2);
		if (body_len > COOP_MAX_BODY)
		{
			Msg("! coop frame too large %u", body_len);
			on_peer_lost();
			return false;
		}
		if (g_peer.in_len < 4u + body_len)
			return true;
		const u8* body = g_peer.inbuf + 4;
		u32 used = 4u + body_len;
		u8 copy[COOP_MAX_BODY];
		if (body_len)
			CopyMemory(copy, body, body_len);
		u32 left = g_peer.in_len - used;
		if (left)
			MoveMemory(g_peer.inbuf, g_peer.inbuf + used, left);
		g_peer.in_len = left;
		if (!handle_frame(type, copy, body_len))
			return false;
	}
	return g_peer.sock != INVALID_SOCKET;
}

static void pump_peer()
{
	if (g_peer.sock == INVALID_SOCKET)
		return;
	if (g_peer.phase == PH_CLOSING)
	{
		pump_close();
		return;
	}
	// Не вызываем recv/send на ещё не подключённом сокете.
	if (g_peer.phase == PH_CONNECTING)
		return;
	if (!flush_peer())
	{
		on_peer_lost();
		return;
	}
	// Разбираем перед каждым recv: склейка кадров не переполняет буфер.
	// Бюджет ограничивает работу за кадр даже при непрерывном входном потоке.
	u32 received = 0;
	while (parse_frames() && received < COOP_READ_BUDGET)
	{
		u32 room = (u32)sizeof(g_peer.inbuf) - g_peer.in_len;
		int got = recv(g_peer.sock, (char*)g_peer.inbuf + g_peer.in_len, (int)room, 0);
		if (got > 0)
		{
			g_peer.in_len += (u32)got;
			received += (u32)got;
			continue;
		}
		if (got == 0)
		{
			if (g_peer.in_len)
				Msg("! coop truncated frame at EOF");
			on_peer_lost();
			return;
		}
		if (WSAGetLastError() != WSAEWOULDBLOCK)
		{
			on_peer_lost();
			return;
		}
		break;
	}
	if (g_peer.sock != INVALID_SOCKET && g_peer.phase != PH_CLOSING && !flush_peer())
		on_peer_lost();
}

static void listen_on_port()
{
	SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (sock == INVALID_SOCKET)
	{
		Msg("! coop listen socket failed %d", WSAGetLastError());
		return;
	}
	BOOL reuse = TRUE;
	setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, (const char*)&reuse, sizeof(reuse));
	sockaddr_in addr;
	ZeroMemory(&addr, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = htonl(INADDR_ANY);
	addr.sin_port = htons(COOP_PORT);
	if (bind(sock, (sockaddr*)&addr, sizeof(addr)) != 0 || listen(sock, 4) != 0)
	{
		Msg("! coop listen failed %d", WSAGetLastError());
		closesocket(sock);
		return;
	}
	set_nonblock(sock);
    uint64_t session = 0;
    if (!coop_new_world_session(session)) {
        Msg("! coop cannot generate world session identity"); closesocket(sock); return;
    }
	g_world_scope = {session, COOP_MAP_ID, 1};
    if (!coop_world_journal_begin(g_world_scope)) {
        Msg("! coop cannot start authority journal");
        g_world_scope = {}; closesocket(sock); return;
    }
	g_listen = sock;
	g_session_host = true;
	g_player = 1;
	g_next_player = 2;
	g_map = COOP_MAP_ID;
	g_map_owner = g_player;
	g_have_other = false;
	g_state = ST_HOSTING;
	Msg("* coop listening on port %u level=%s", COOP_PORT, current_level_name());
}

static void coop_host()
{
	if (g_state != ST_IDLE)
	{
		Msg("! coop host refused: not Idle");
		return;
	}
    if (!coop_local_alive()) { Msg("! coop requires a living actor; load before joining"); return; }
    const char* level = current_level_name();
    if (!level[0] || xr_strlen(level) > COOP_MAX_NAME)
	{
		Msg("! coop host needs a level");
		return;
	}
	if (!coop_read_identity(g_identity) || !ensure_wsa())
		return;
	if (!bind_ids())
		return;
	xr_strcpy(g_level, level);
	listen_on_port();
	if (g_state == ST_IDLE)
		release_ids();
}

static bool parse_ipv4(const char* text, u32& address)
{
	unsigned a = 0, b = 0, c = 0, d = 0;
	char tail = 0;
	if (sscanf(text, "%u.%u.%u.%u%c", &a, &b, &c, &d, &tail) != 4)
		return false;
	if (a > 255 || b > 255 || c > 255 || d > 255)
		return false;
	address = htonl((a << 24) | (b << 16) | (c << 8) | d);
	return true;
}

static void coop_join(const char* ip, int port)
{
	if (g_state != ST_IDLE)
	{
		Msg("! coop join refused: not Idle");
		return;
	}
    const bool from_menu = !g_pGameLevel;
    if (from_menu && !coop_main_menu_ready()) {
        Msg("! coop join: wait for the main menu to open");
        return;
    }
    if (!from_menu && !loaded_join_diagnostic()) {
        Msg("! coop join requires the main menu; exit the current level before joining");
        return;
    }
    if (!from_menu && !coop_local_alive()) { Msg("! coop requires a living actor; return to menu before joining"); return; }
    const char* level = current_level_name();
    if (!from_menu && (!level[0] || xr_strlen(level) > COOP_MAX_NAME))
	{
		Msg("! coop join needs a level");
		return;
	}
	if (port <= 0 || port > 65535)
	{
		Msg("! coop join port rejected");
		return;
	}
	u32 address = 0;
	if (!parse_ipv4(ip, address))
	{
		Msg("! coop join address rejected");
		return;
	}
	if (!coop_read_identity(g_identity) || !ensure_wsa())
		return;
	SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (sock == INVALID_SOCKET)
	{
		Msg("! coop connect socket failed %d", WSAGetLastError());
		return;
	}
	set_nonblock(sock);
	sockaddr_in addr;
	ZeroMemory(&addr, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_addr.s_addr = address;
	addr.sin_port = htons((u16)port);
	int rc = connect(sock, (sockaddr*)&addr, sizeof(addr));
	if (rc != 0 && WSAGetLastError() != WSAEWOULDBLOCK)
	{
		Msg("! coop connect failed %d", WSAGetLastError());
		closesocket(sock);
		return;
	}
	g_peer = CoopPeer();
	g_peer.sock = sock;
	g_peer.started = GetTickCount();
	xr_strcpy(g_level, level);
	if (!from_menu && !bind_ids())
	{
		become_idle();
		return;
	}
	g_peer.phase = (rc == 0) ? PH_NONE : PH_CONNECTING;
	g_session_host = false;
    g_menu_client = from_menu;
	g_state = ST_JOINING;
	Msg("* coop joining %s %d", ip, port);
	if (rc == 0)
	{
		g_peer.phase = PH_CONNECTING;
		if (!finish_connect())
			on_peer_lost();
	}
}

static void coop_leave()
{
	if (g_state == ST_IDLE || g_state == ST_LEAVING || g_state == ST_CANCELLING_LOAD)
		return;
    if (!g_shutdown_in_progress) {
        if (cancel_pending_load())
            return;
        coop_world_abort();
    }
	coop_destroy_replica();
	g_state = ST_LEAVING;
	close_sock(g_listen);
	bool host = g_session_host;
	bool live = g_peer.phase == PH_LIVE || g_peer.phase == PH_WAIT_WORLD;
	Msg(host ? "* coop session close" : "* coop leave");
	if (g_peer.sock != INVALID_SOCKET && live)
	{
		u16 type = host ? MSG_SESSION_CLOSE : MSG_LEAVE;
		if (queue_frame(type, NULL, 0))
		{
			begin_close();
			return;
		}
	}
	g_state = ST_CLOSED;
	become_idle();
}

static bool shared_map_ready()
{
    if(!g_pGameLevel || g_state!=ST_INMAP || g_peer.phase!=PH_LIVE || !g_character_valid ||
        !g_window_active || !g_world_scope.valid())return false;
    if(g_session_host)return g_tail_checkpoint.valid() && g_tail_checkpoint.scope==g_world_scope && coop_world_window_ok();
    return g_bundle.complete && g_window_replay.active() &&
        g_window_replay.state().checkpoint==g_bundle.manifest.checkpoint() &&
        g_window_replay.state().checkpoint.scope==g_world_scope;
}

static void coop_status()
{
	if (g_state == ST_IDLE)
	{
		Msg("* coop status Idle common_world=0");
		return;
	}
	char other[16];
	char self_id[16];
	char map_text[16];
	char owner_text[16];
	if (g_have_other)
		xr_sprintf(other, sizeof(other), "%u", g_other);
	else
		xr_strcpy(other, "none");
	if (g_player)
		xr_sprintf(self_id, sizeof(self_id), "%u", g_player);
	else
		xr_strcpy(self_id, "none");
	if (g_map)
		xr_sprintf(map_text, sizeof(map_text), "%u", g_map);
	else
		xr_strcpy(map_text, "none");
	if (g_map_owner)
		xr_sprintf(owner_text, sizeof(owner_text), "%u", g_map_owner);
	else
		xr_strcpy(owner_text, "none");
	char self_replica[16], replica[16];
	if (g_self_replica != u16(-1))
		xr_sprintf(self_replica, sizeof(self_replica), "%u", g_self_replica);
	else
		xr_strcpy(self_replica, "none");
	if (g_other_replica != u16(-1))
		xr_sprintf(replica, sizeof(replica), "%u", g_other_replica);
	else
		xr_strcpy(replica, "none");
	Msg("* coop status %s player=%s map=%s map_owner=%s other=%s self_replica=%s replica=%s protocol=%u session_host=%u reserved=%u body=%s name=%s self_dead=%u other_dead=%u bootstrap=%u level=%s",
		state_name(g_state), self_id, map_text, owner_text, other, self_replica, replica,
		COOP_PROTO, g_session_host ? 1 : 0, ids_valid() ? g_id_server->CoopIDs().ReservedCount() : 0,
        coop_has_replica() ? (g_remote_dead ? "frozen" : "visible") : "none", coop_replica_name(),
        g_local_dead ? 1 : 0, g_remote_dead ? 1 : 0, g_peer.phase == PH_WAIT_WORLD ? 1 : 0, g_level);
    if (g_peer.phase == PH_WAIT_WORLD) Msg("* coop world=%s character=%u returning=%u", world_phase_name(), g_character_valid ? 1 : 0, g_character.returning ? 1 : 0);
    const bool ready=shared_map_ready();
    Msg("* coop world_scope=%016llx/%u/%u common_world=%u", static_cast<unsigned long long>(g_world_scope.session),
        g_world_scope.map, g_world_scope.authority_epoch, unsigned(ready));
    coop_world_binding_status(g_world_scope,ready);
    coop_stalker_view::status();
    coop_world_journal_status();
    Msg("* coop window active=%u applied=%llu after=%llu head=%llu phase=%s",g_window_active?1:0,
        (unsigned long long)(g_session_host?((g_world_phase==W_TAIL_SENDING || g_world_phase==W_TAIL_WAIT_APPLIED)?g_tail_after:g_tail_head):g_window_replay.applied()),(unsigned long long)g_tail_after,(unsigned long long)g_tail_head,world_phase_name());
    Msg("* coop bundle_rx complete=%u snapshot=%llu base=%llu bytes=%u applied=%u",
        g_bundle.complete?1:0,static_cast<unsigned long long>(g_bundle.manifest.checkpoint().snapshot_id),
        static_cast<unsigned long long>(g_bundle.manifest.checkpoint().base_sequence),static_cast<unsigned>(g_bundle.baseline.size()),unsigned(!g_session_host && ready));
}

class CCC_CoopHost : public IConsole_Command
{
public:
	CCC_CoopHost(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; }

	virtual void Execute(LPCSTR)
	{
		coop_host();
	}
};

class CCC_CoopJoin : public IConsole_Command
{
public:
	CCC_CoopJoin(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = false; }

	virtual void Execute(LPCSTR args)
	{
		char ip[64];
		int port = COOP_PORT;
		ip[0] = 0;
		if (!args || sscanf(args, "%63s %d", ip, &port) < 1 || !ip[0])
		{
			InvalidSyntax();
			return;
		}
		coop_join(ip, port);
	}

	virtual void Info(TInfo& I)
	{
		xr_strcpy(I, "<ipv4> [port]");
	}
};

class CCC_CoopLeave : public IConsole_Command
{
public:
	CCC_CoopLeave(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; }

	virtual void Execute(LPCSTR)
	{
		coop_leave();
	}
};

class CCC_CoopStatus : public IConsole_Command
{
public:
	CCC_CoopStatus(LPCSTR N) : IConsole_Command(N) { bEmptyArgsHandled = true; }

	virtual void Execute(LPCSTR)
	{
		coop_status();
	}
};

void coop_register_commands()
{
	static CCC_CoopHost host_cmd("host");
	static CCC_CoopJoin join_cmd("join");
	static CCC_CoopLeave leave_cmd("leave");
	static CCC_CoopStatus status_cmd("status");
	Console->AddCommand(&host_cmd);
	Console->AddCommand(&join_cmd);
	Console->AddCommand(&leave_cmd);
	Console->AddCommand(&status_cmd);
}

void coop_tick()
{
    if (g_state == ST_CANCELLING_LOAD) {
        if (!coop_world_native_load_pending()) {
            coop_world_abort(); // queues disconnect once; net_Stop releases the installed snapshot
            if (!g_pGameLevel)
                become_idle();
        }
        return;
    }
	if (g_state == ST_IDLE)
		return;
	if (g_state == ST_LEAVING)
	{
		pump_close();
		return;
	}
	// Уход в меню и новая игра снимают уровень. Сессию закрываем, карту сами не грузим.
	if (!g_menu_client && (!g_pGameLevel || xr_strcmp(current_level_name(), g_level) != 0 || !ids_valid()))
	{
		Msg("! coop level unloaded, session closed");
		coop_leave();
		return;
	}
    if (g_peer.sock != INVALID_SOCKET && g_peer.phase != PH_LIVE && g_peer.phase != PH_CLOSING && !g_menu_client && !coop_local_alive())
    {
        Msg("! coop actor died during handshake");
        on_peer_lost();
        return;
    }
    coop_world_capture_ready();
    coop_world_sample_poses();
    if (g_session_host && !coop_world_window_ok()) { Msg("! coop bootstrap journal tail lost; reconnect required");on_peer_lost();return; }
    pump_refused();
    if (g_peer.sock != INVALID_SOCKET && g_peer.phase != PH_LIVE && g_peer.phase != PH_CLOSING && g_peer.phase != PH_WAIT_WORLD &&
		(u32)(GetTickCount() - g_peer.started) >= COOP_HANDSHAKE_MS)
	{
		Msg("! coop handshake timeout");
		on_peer_lost();
		return;
	}
	accept_clients();
	if (g_peer.phase == PH_CONNECTING && !finish_connect())
	{
		on_peer_lost();
		return;
	}
    pump_peer();
    if (g_state == ST_CANCELLING_LOAD)
        return;
    if(!g_session_host && g_window_replay.applying() && !finish_window_application()){on_peer_lost();return;}
    if (g_menu_client && g_pGameLevel && g_world_phase != W_LOADING && g_world_phase != W_WAIT_CONFIRM && g_world_phase != W_LOADED && g_world_phase != W_APPLY_CHARACTER && g_world_phase != W_TAIL_RECEIVING)
    {
        Msg("! coop menu connection cancelled by unrelated local game start");
        coop_shutdown(); return;
    }
    if (g_peer.phase == PH_WAIT_WORLD)
    {
        const u32 now = GetTickCount();
        const bool loading = g_world_phase == W_LOADING;
        if ((!loading && u32(now - g_boot_received) >= 30000) ||
            (g_world_phase != W_LOADED && u32(now - g_world_started) >= (g_world_phase == W_AWAIT_CHARACTER ? 900000u : 300000u)))
        { Msg("! coop bootstrap timeout"); on_peer_lost(); return; }
        if (g_session_host && g_world_phase == W_CHARACTER_OFFER && !g_peer.out_len) {
            int found = coop_character_lookup(g_peer_identity,g_character);
            if (found < 0 || (found && xr_strcmp(g_character.level,g_level))) {
                Msg("! coop saved character unavailable on current host map"); on_peer_lost(); return;
            }
            if (found) {
                g_character.returning = true; g_character_valid = true;
                const auto data = coop_character_wire::encode(g_character);
                if (!queue_frame(MSG_CHARACTER_ACCEPTED,data.data(),u16(data.size()))) { on_peer_lost(); return; }
                g_world_phase = W_SNAPSHOT;
            } else {
                int eco = coop_character_economy(); u8 value = u8(eco);
                if (eco < 1 || eco > 3 || !queue_frame(MSG_CHARACTER_REQUEST,&value,1)) { on_peer_lost(); return; }
                g_world_phase = W_AWAIT_CHARACTER;
            }
        }
        if (g_character_ui_pending && coop_main_menu_ready()) {
            g_character_ui_pending = false; g_character_context = true;
            if (!coop_character_show(g_level,g_character_eco)) { Msg("! coop cannot open character selection"); on_peer_lost(); return; }
        }
        if (!g_session_host && g_world_phase == W_APPLY_CHARACTER && coop_character_can_apply()) {
            if (!g_character_applying) {
                g_character_context = true;
                if (!coop_character_apply(g_character)) { Msg("! coop character apply failed"); on_peer_lost(); return; }
                g_character_applying = true;
                g_character_apply_started = coop_character_time();
                Msg("* coop character apply started after loading screen");
            } else {
                const int ready = coop_character_applied();
                if (ready < 0 || u32(coop_character_time()-g_character_apply_started) > 15000) {
                    Msg("! coop character inventory apply failed/timeout result=%d active_ms=%u", ready, u32(coop_character_time()-g_character_apply_started));
                    on_peer_lost(); return;
                }
                if (ready == 1) {
                    if (!bind_ids()) { on_peer_lost(); return; }
                    const u16 n = u16(xr_strlen(g_level)); u8 join[2+COOP_MAX_NAME+COOP_ID_BYTES];
                    wr_u16(join,n); CopyMemory(join+2,g_level,n);
                    if (g_id_server->CoopIDs().Snapshot(join+2+n,COOP_ID_BYTES) != g_id_epoch ||
                        !queue_frame(MSG_CHARACTER_READY,nullptr,0) || !queue_frame(MSG_JOIN,join,u16(2+n+COOP_ID_BYTES))) { on_peer_lost(); return; }
                    g_menu_client = false; g_world_phase = W_LOADED; g_peer.phase = PH_WAIT_WELCOME;
                    g_peer.started = now; g_state = ST_JOINING;
                }
            }
        }
        if (g_session_host && g_world_phase == W_SNAPSHOT && !g_peer.out_len) {
            std::array<uint8_t,coop_world_wire::SnapshotBundleManifest::wire_bytes> manifest;
            if (!coop_world_snapshot(g_world) || !coop_world_export_bundle(g_world,g_world_scope,manifest,g_world_baseline) ||
                !coop_world_window_begin(g_world_scope) ||
                !queue_frame(MSG_WORLD_BEGIN, manifest.data(), u16(manifest.size())))
            { Msg("! coop cannot prepare world pair"); on_peer_lost(); return; }
            g_world_phase = W_SENDING;
        }
        if (g_session_host && g_world_phase == W_SENDING) {
            for (unsigned budget = 0; budget != 16; ++budget) {
                if (!flush_peer()) { on_peer_lost(); return; }
                if (g_peer.out_len) break;
                if (g_world_file == coop_world_wire::file_count+1) {
                    if (!queue_frame(MSG_WORLD_END, nullptr, 0)) { on_peer_lost(); return; }
                    g_world.clear();g_world_baseline.clear();g_world_phase = W_WAIT_LOADING; break;
                }
                const auto& file = g_world_file==coop_world_wire::file_count ? g_world_baseline : g_world.files[g_world_file];
                const u32 count = (std::min)(coop_world_wire::chunk_size, u32(file.size()) - g_world_offset);
                u8 chunk[coop_world_wire::chunk_size + 5]; chunk[0] = u8(g_world_file);
                coop_world_wire::write32(chunk + 1, g_world_offset);
                CopyMemory(chunk + 5, file.data() + g_world_offset, count);
                if (!queue_frame(MSG_WORLD_CHUNK, chunk, u16(count + 5))) { on_peer_lost(); return; }
                g_world_offset += count;
                if (g_world_offset == file.size()) { ++g_world_file; g_world_offset = 0; }
            }
        }
        if (g_menu_client && g_world_phase == W_LOADING) {
            if (g_world_start_pending) {
                if (!flush_peer()) { on_peer_lost(); return; }
                if (!g_peer.out_len) {
                    if (g_character_context) { coop_character_close(); g_character_context = false; }
                    g_world_start_pending = false;
                    if (!coop_world_start()) { Msg("! coop world start refused: previous world not unloaded"); on_peer_lost(); return; }
                }
            } else if (coop_world_ready()) {
                if (!coop_world_bindings_ready()) { Msg("! coop snapshot identity binding failed"); on_peer_lost(); return; }
                coop_world_compare_loaded(g_world_scope,g_bundle.baseline);
                if (!coop_world_apply_loaded_scalars(g_world_scope,g_bundle.baseline)) { Msg("! coop initial scalar restore failed"); on_peer_lost(); return; }
                if (!coop_world_apply_loaded_poses(g_world_scope,g_bundle.baseline)) { Msg("! coop initial pose restore failed"); on_peer_lost(); return; }
                coop_world::SelectedBaseline baseline;
                if(!coop_world::decode_selected_baseline(g_bundle.baseline.data(),g_bundle.baseline.size(),baseline) || !g_window_replay.begin(baseline,g_client_catalog,coop_pickup::is_storage_box,coop_pickup::is_squad_section,coop_world_external_terrain)) {
                    Msg("! coop window baseline rejected");on_peer_lost();return;
                }
                g_window_active=true;
                std::array<uint8_t,32> loaded_checkpoint;
                if (!g_bundle.complete || !coop_world_wire::encode_journal_checkpoint(g_bundle.manifest.checkpoint(),loaded_checkpoint) ||
                    xr_strcmp(current_level_name(), g_level) || !queue_frame(MSG_WORLD_LOADED,loaded_checkpoint.data(),u16(loaded_checkpoint.size())))
                { Msg("! coop loaded wrong world level"); on_peer_lost(); return; }
                g_world_phase = W_WAIT_CONFIRM; g_boot_received = now;
            }
        }
        if (!g_peer.out_len && u32(now - g_boot_sent) >= 1000)
        {
            if (!queue_frame(MSG_BOOT_HEARTBEAT, nullptr, 0) || !flush_peer()) { on_peer_lost(); return; }
            g_boot_sent = now;
        }
    }
    if (!coop_harvest::tick()) { Msg("! coop harvest delivery failed"); on_peer_lost(); return; }
    if (!tick_pickup()) { Msg("! coop pickup delivery failed"); on_peer_lost(); return; }
    if (g_peer.phase == PH_LIVE && g_window_active && g_session_host && g_world_phase==W_LOADED &&
        u32(GetTickCount()-g_window_last)>=100 && coop_world_window_changed()) {
        if(!start_window()){on_peer_lost();return;}
    }
    if(g_window_active && (g_world_phase==W_TAIL_SENDING || g_world_phase==W_TAIL_WAIT_APPLIED || g_world_phase==W_TAIL_RECEIVING) &&
        u32(GetTickCount()-g_window_started)>=30000) { Msg("! coop window timeout");on_peer_lost();return; }
    if(g_window_active && g_session_host && g_world_phase==W_TAIL_SENDING && !send_window()){on_peer_lost();return;}
    if (g_peer.phase == PH_LIVE)
    {
        coop_update_replica();
        if (!g_local_dead && !coop_local_alive())
        {
            if (!queue_frame(MSG_DIED, nullptr, 0)) { on_peer_lost(); return; }
            g_local_dead = true;
            Msg("* coop local player died; waiting for leave, no respawn in this slice");
            if (!flush_peer()) { on_peer_lost(); return; }
        }
        const u32 now = coop_presentation_time_ms();
        const u32 view_elapsed=now-g_last_stalker_view;
        if(g_session_host && g_window_active && !g_peer.out_len && view_elapsed>=coop_stalker_view::slice_ms) {
            g_last_stalker_view=now-view_elapsed%coop_stalker_view::slice_ms;
            coop_stalker_view::Frame frame;frame.scope=g_world_scope;frame.snapshot=pickup_snapshot();
            coop_stalker_view::capture(frame);
            if(!frame.rows.empty()) {
                std::vector<u8> bytes;
                if(!coop_stalker_view::encode(frame,bytes) || !queue_frame(MSG_STALKER_VIEW,bytes.data(),u16(bytes.size())) ||
                    !flush_peer()){on_peer_lost();return;}
            }
        }
        // Under backpressure skip stale poses; never grow a pose queue.
        if (!g_local_dead && !g_peer.out_len && u32(now - g_last_pose) >= 100)
        {
            coop_wire::Pose pose;
            if (coop_capture_pose(pose))
            {
                u8 body[512]; coop_wire::Writer writer(body, sizeof(body)); writer.pose(pose);
                if (!writer.ok || !queue_frame(MSG_POSE, body, u16(writer.size)) || !flush_peer())
                    on_peer_lost();
                else g_last_pose = now - (now-g_last_pose)%100;
            }
        }
    }
}

void coop_shutdown()
{
	g_shutdown_in_progress = true;
	coop_leave();
	// Деструктор/начало загрузки не обещают следующего OnFrame.
	become_idle();
	g_shutdown_in_progress = false;
}

bool coop_level_change_locked()
{
    return g_state==ST_INMAP || g_state==ST_CANCELLING_LOAD ||
        (g_menu_client && (g_bundle.complete || loading_snapshot_in_use()));
}

bool coop_reject_level_change()
{
    if (coop_level_change_locked()) {
        Msg("! coop level change unavailable in the current host world");
        return true;
    }
    if (g_state!=ST_IDLE) coop_shutdown();
    return false;
}

bool coop_reject_load()
{
    if (g_state == ST_CANCELLING_LOAD || loading_snapshot_in_use())
        return true;
	if (g_state != ST_INMAP)
	{
		if (g_state != ST_IDLE)
			coop_shutdown();
		return false;
	}
	Msg("! coop reject load from InMap");
	return true;
}

bool coop_suppress_game_over()
{
    return g_state == ST_INMAP;
}

bool coop_character_submit(const char* name, const char* faction, const char* spawn, const char* icon, const char* gear)
{
    if (g_session_host || g_peer.phase != PH_WAIT_WORLD || g_world_phase != W_AWAIT_CHARACTER || g_pGameLevel) return false;
    coop_character_wire::Choice c;
    if (!coop_character_wire::copy(c.name,name) || !coop_character_wire::copy(c.faction,faction) ||
        !coop_character_wire::copy(c.spawn,spawn) || !coop_character_wire::copy(c.icon,icon) ||
        !coop_character_wire::copy(c.gear,gear) || !c.valid()) return false;
    const auto data = coop_character_wire::encode(c);
    if (data.size() > coop_character_wire::max_body || !queue_frame(MSG_CHARACTER_CREATE,data.data(),u16(data.size()))) return false;
    g_character.choice = c; g_world_phase = W_WAIT_ACCEPT; g_state = ST_AWAIT_WORLD; g_world_started = GetTickCount();
    return true;
}

void coop_character_cancel()
{
    coop_leave();
}

