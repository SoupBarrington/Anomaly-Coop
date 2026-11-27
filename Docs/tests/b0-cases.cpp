#include "coop_pose_interpolator.h"
// Appended to a generated translation unit containing the CURRENT coop_session.cpp.
// No copy of the protocol implementation is maintained in this test.
#undef send
#undef GetTickCount
static void check(bool ok, const char* message) { if (!ok) throw std::runtime_error(message); }
static void tick(int n = 5) { for (int i = 0; i < n; ++i) { coop_tick(); Sleep(1); } }
static bool logged(const char* part) {
    for (const auto& line : test_logs) if (line.find(part) != std::string::npos) return true;
    return false;
}
static std::vector<u8> frame(u16 type, const std::vector<u8>& body = {}) {
    std::vector<u8> data(body.size() + 4); wr_u16(data.data(), (u16)body.size());
    wr_u16(data.data() + 2, type); std::copy(body.begin(), body.end(), data.begin() + 4); return data;
}
static std::vector<u8> join_body(const std::string& name) {
    std::vector<u8> data(name.size() + 2 + COOP_ID_BYTES); wr_u16(data.data(), (u16)name.size());
    std::copy(name.begin(), name.end(), data.begin() + 2); return data;
}
static void write_socket(SOCKET s, const std::vector<u8>& data) {
    size_t offset = 0;
    while (offset < data.size()) {
        int n = ::send(s, (const char*)data.data() + offset, (int)(data.size() - offset), 0);
        check(n > 0, "test send failed"); offset += n;
    }
}
static std::vector<u8> read_socket(SOCKET s, size_t count) {
    std::vector<u8> data(count); size_t offset = 0;
    while (offset < count) {
        int n = recv(s, (char*)data.data() + offset, (int)(count - offset), 0);
        check(n > 0, "missing or truncated reply"); offset += n;
    }
    return data;
}
struct Socket {
    SOCKET value = INVALID_SOCKET;
    ~Socket() { if (value != INVALID_SOCKET) closesocket(value); }
    operator SOCKET() const { return value; }
};
static SOCKET connect_to(u16 port) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); check(s != INVALID_SOCKET, "socket");
    sockaddr_in addr = {}; addr.sin_family = AF_INET; addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); addr.sin_port = htons(port);
    if (connect(s, (sockaddr*)&addr, sizeof(addr)) != 0) { closesocket(s); throw std::runtime_error("connect"); }
    int timeout = 1000; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&timeout, sizeof(timeout));
    BOOL yes = TRUE; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (char*)&yes, sizeof(yes)); return s;
}
static SOCKET listener(u16& port) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in addr = {}; addr.sin_family = AF_INET; addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    check(bind(s, (sockaddr*)&addr, sizeof(addr)) == 0, "bind"); check(listen(s, 4) == 0, "listen");
    int size = sizeof(addr); getsockname(s, (sockaddr*)&addr, &size); port = ntohs(addr.sin_port); return s;
}
// Ephemeral port avoids touching a user's game on 5447; host state is otherwise real.
static u16 start_host() {
    u16 port = 0; g_listen = listener(port); set_nonblock(g_listen);
    g_state = ST_HOSTING; g_session_host = true; g_player = 1; g_next_player = 2;
    g_map = 1; g_map_owner = 1; uint64_t nonce=0; check(coop_new_world_session(nonce),"world nonce"); g_world_scope={nonce,1,1}; xr_strcpy(g_level, test_level.c_str()); check(bind_ids(),"bind ids"); coop_read_identity(g_identity); return port;
}
static std::vector<u8> appearance_body() {
    coop_wire::Appearance a; coop_capture_appearance(a); u8 data[1024];
    coop_wire::Writer w(data,sizeof(data)); w.appearance(a); return {data,data+w.size};
}
static std::vector<u8> pose_body() {
    coop_wire::Pose p; u8 data[512]; coop_wire::Writer w(data,sizeof(data)); w.pose(p); return {data,data+w.size};
}
static std::vector<u8> read_frame(SOCKET s,u16 type) {
    auto h=read_socket(s,4);
    if(rd_u16(h.data()+2)==MSG_BOOT_HEARTBEAT && type!=MSG_BOOT_HEARTBEAT) { check(rd_u16(h.data())==0,"heartbeat payload"); return read_frame(s,type); }
    check(rd_u16(h.data()+2)==type,"unexpected reply type");
    return read_socket(s,rd_u16(h.data()));
}
static void finish_replica(SOCKET s, bool drain = true) {
    check(!test_body && g_state!=ST_INMAP,"body before appearance validation");
    if(drain) read_frame(s,MSG_APPEARANCE);
    write_socket(s,frame(MSG_APPEARANCE,appearance_body())); tick();
    check(g_peer.phase==PH_WAIT_REPLICA_READY && !test_body,"body before peer ready");
    if(drain) read_frame(s,MSG_REPLICA_READY);
    u8 b[2]; wr_u16(b,g_self_replica); write_socket(s,frame(MSG_REPLICA_READY,{b,b+2})); tick();
    check(test_body && g_state==ST_INMAP,"replica commit");
}
static void confirm(SOCKET s, const std::vector<u8>& reply) {
    check(g_peer.phase==PH_WAIT_ID_READY && g_state!=ST_INMAP,"premature InMap");
    write_socket(s,frame(MSG_ID_READY,std::vector<u8>(reply.begin()+14,reply.begin()+18)));
    tick(); auto ready=read_socket(s,8);
    check(rd_u16(ready.data()+2)==MSG_ID_READY && g_state!=ST_INMAP,"id commit");
    finish_replica(s);
}
static void handshake(SOCKET s) {
    write_socket(s, frame(MSG_HELLO, {COOP_PROTO, 0})); write_socket(s, frame(MSG_JOIN, join_body(test_level)));
    tick(); auto reply = read_socket(s,34);
    check(rd_u16(reply.data() + 2) == MSG_WELCOME && rd_u16(reply.data() + 4) == 2, "Welcome");
    confirm(s,reply);
    check(g_state == ST_INMAP && g_other == 2 && !shared_map_ready(), "preloaded host peer must not claim shared map");
}
static void reset() {
    Core.Params="-coop_loaded_join";
    coop_pickup::test_mail={}; coop_pickup::test_claims=coop_pickup::test_grants=0; coop_pickup::test_retired=false;
    test_start_queued = test_level_loading = false; test_disconnects = 0;
    test_removal_waiting=false;
    test_block_send = false; test_send_limit = 0; coop_shutdown(); test_clock_offset = 0;
    test_server.pool.Clear(); Level().Server=&test_server;
    test_level = "l01_escape"; g_pGameLevel = (void*)1; test_logs.clear(); test_visual_valid=true; test_send_pose=false; test_pose_count=0; test_alive=true; test_frozen=false; test_freezes=0;
    test_profile.clear(); test_character_valid=true; test_character_shown=false; test_character_apply_result=1;
    test_character_can_run=true;test_character_clock=0;test_rng_ok=true;test_bindings_ready=true;test_world_start_ok=true;test_scalars_ok=true;test_poses_ok=true;test_tail_apply_ok=test_tail_ack_ok=test_tail_sent_ok=true;test_tail_applies=test_tail_deaths=test_tail_parents=0;test_removal_status=1;test_window_after=0;test_window_changes=false;test_tail_begin_ok=true;test_tail_valid=true;test_tail_active=false;test_tail_releases=0;
}
static unsigned passed_groups = 0;
template<class F> static void run(const char* name, F test) {
    reset(); test(); printf("PASS %s\n", name); reset(); ++passed_groups;
}
static void append_scope(std::vector<u8>& body, coop_world::Scope scope={123,1,1}) {
    std::array<uint8_t,16> bytes; check(coop_world_wire::encode(scope,bytes),"scope encode"); body.insert(body.end(),bytes.begin(),bytes.end());
}
static void welcome_body(u8* body, u16 self = 2) {
    wr_u16(body, self); wr_u16(body+2, 1); wr_u16(body+4, 1); wr_u16(body+6, 1); wr_u16(body+8, COOP_PROTO);
    wr_u16(body+10,10); wr_u16(body+12,11);
    std::array<uint8_t,16> scope; coop_world_wire::encode(coop_world::Scope{123,1,1},scope); memcpy(body+14,scope.data(),16);
}
static std::vector<u8> checkpoint_body(const coop_world_wire::SnapshotCheckpoint& cp) {
    std::array<u8,32> bytes;check(coop_world_wire::encode_journal_checkpoint(cp,bytes),"checkpoint encode");return {bytes.begin(),bytes.end()};
}
static void receive_host_tail(SOCKET s,const coop_world_wire::SnapshotCheckpoint& cp,bool live=false) {
    auto offer=read_frame(s,MSG_TAIL_BEGIN);check(offer.size()==24,"tail offer");
    coop_world_wire::JournalWindowReceiver receiver;coop_world_wire::JournalWindow range;
    const auto size=coop_world_wire::read32(offer.data()+16);
    check(receiver.begin(cp,coop_world_wire::get(offer.data(),8),size,coop_world_wire::read32(offer.data()+20)),"tail begin");
    while(receiver.received()<size){auto chunk=read_frame(s,MSG_TAIL_CHUNK);check(chunk.size()>4 && receiver.append(coop_world_wire::read32(chunk.data()),chunk.data()+4,chunk.size()-4),"tail chunk");}
    read_frame(s,MSG_TAIL_END);check(receiver.finish(range),"tail end");
    check(range.head==coop_world_wire::get(offer.data()+8,8) && range.records.size()==1,"tail range");
    auto receipt=checkpoint_body(cp);receipt.resize(48);coop_world_wire::put(receipt.data()+32,range.after,8);coop_world_wire::put(receipt.data()+40,range.head,8);
    write_socket(s,frame(MSG_TAIL_APPLIED,receipt));tick();if(!live)read_frame(s,MSG_WORLD_CONFIRMED);
}
static void send_client_tail(SOCKET s,coop_world_wire::SnapshotCheckpoint cp,unsigned fault=0) {
    coop_world_wire::JournalWindow range;range.checkpoint=cp;range.after=g_window_replay.applied();range.head=range.after;
    if(fault==2)++range.checkpoint.snapshot_id;
    std::vector<u8> bytes;check(coop_world_wire::encode_journal_window(range,bytes),"encode fake tail");
    std::vector<u8> offer(24);coop_world_wire::put(offer.data(),range.after,8);coop_world_wire::put(offer.data()+8,range.head+(fault==4?1:0),8);
    coop_world_wire::write32(offer.data()+16,u32(bytes.size()));coop_world_wire::write32(offer.data()+20,coop_world_wire::checksum(bytes.data(),bytes.size())^(fault==1?1:0));
    if(fault==5){write_socket(s,frame(MSG_WORLD_CONFIRMED));tick();return;}
    write_socket(s,frame(MSG_TAIL_BEGIN,offer));tick();
    std::vector<u8> chunk(4+bytes.size());coop_world_wire::write32(chunk.data(),fault==3?1:0);std::copy(bytes.begin(),bytes.end(),chunk.begin()+4);
    if(!fault) {
        std::vector<u8> first(14);std::copy(bytes.begin(),bytes.begin()+10,first.begin()+4);
        write_socket(s,frame(MSG_TAIL_CHUNK,first));write_socket(s,frame(MSG_TAIL_CHUNK,first));
        std::vector<u8> rest(4+bytes.size()-10);coop_world_wire::write32(rest.data(),10);std::copy(bytes.begin()+10,bytes.end(),rest.begin()+4);
        write_socket(s,frame(MSG_TAIL_CHUNK,rest));
    } else write_socket(s,frame(MSG_TAIL_CHUNK,chunk));
    if(fault!=3)write_socket(s,frame(MSG_TAIL_END));tick();
    if(!fault){auto receipt=read_frame(s,MSG_TAIL_APPLIED);check(receipt.size()==48 && coop_world_wire::get(receipt.data()+32,8)==range.after && coop_world_wire::get(receipt.data()+40,8)==range.head,"applied ACK");check(test_tail_applies>0,"ACK before apply");write_socket(s,frame(MSG_WORLD_CONFIRMED));tick();}
}
static void send_live_window(SOCKET s,const coop_world_wire::JournalWindow& window) {
    std::vector<u8> bytes;check(coop_world_wire::encode_journal_window(window,bytes),"live encode");
    std::vector<u8> offer(24);coop_world_wire::put(offer.data(),window.after,8);coop_world_wire::put(offer.data()+8,window.head,8);
    coop_world_wire::write32(offer.data()+16,u32(bytes.size()));coop_world_wire::write32(offer.data()+20,coop_world_wire::checksum(bytes.data(),bytes.size()));
    write_socket(s,frame(MSG_TAIL_BEGIN,offer));tick();
    std::vector<u8> chunk(4+bytes.size());std::copy(bytes.begin(),bytes.end(),chunk.begin()+4);
    write_socket(s,frame(MSG_TAIL_CHUNK,chunk));write_socket(s,frame(MSG_TAIL_END));tick();
}
int main(int argc, char** argv) {
    try {
        check(ensure_wsa(), "Winsock startup");
        // Optional headless host for testing the external PowerShell client.
        if (argc == 2 && std::string(argv[1]) == "--serve") {
            coop_host(); check(g_state == ST_HOSTING, "host port unavailable");
            DWORD end = ::GetTickCount();
            while (::GetTickCount() - end < 30000) { coop_tick(); Sleep(1); }
            reset(); return 0;
        }
        run("fragmented handshake and coalesced burst", [] {
            Socket s{connect_to(start_host())}; tick();
            auto hello = frame(MSG_HELLO, {COOP_PROTO,0});
            for (u8 b : hello) { write_socket(s, {b}); tick(1); }
            auto data = frame(MSG_JOIN, join_body(test_level));
            write_socket(s,data); tick(); auto reply=read_socket(s,34); confirm(s,reply); data.clear();
            auto pose = frame(MSG_POSE, pose_body());
            for (int i=0; i<1000; ++i) data.insert(data.end(), pose.begin(), pose.end());
            write_socket(s, data); tick();
            check(g_state == ST_INMAP && test_pose_count==1000, "burst disconnected");
            check(!logged("buffer full"), "buffer full");
        });
        run("wrong protocol", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{99,0})); tick();
            auto r=read_socket(s,6); shutdown(s,SD_SEND); tick();
            check(rd_u16(r.data()+4)==REFUSE_PROTOCOL && g_state==ST_HOSTING,"protocol refusal");
        });
        run("Refuse survives late Join and FIN", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{99,0})); tick();
            write_socket(s,frame(MSG_JOIN,join_body(test_level))); shutdown(s,SD_SEND); tick();
            auto r=read_socket(s,6); check(rd_u16(r.data()+4)==REFUSE_PROTOCOL,"late Join reset refusal");
        });
        run("wrong level", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));
            write_socket(s,frame(MSG_JOIN,join_body("wrong"))); tick();
            auto r=read_socket(s,6); check(rd_u16(r.data()+4)==REFUSE_LEVEL,"level refusal");
        });
        run("embedded NUL and extra Join bytes", [] {
            for (int mode=0; mode<2; ++mode) {
                reset(); Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));
                auto body=join_body(mode ? test_level : test_level + std::string("\0suffix",7));
                if(mode) body.push_back(1); write_socket(s,frame(MSG_JOIN,body)); tick();
                check(g_state==ST_HOSTING && g_peer.sock==INVALID_SOCKET,"bad Join accepted");
            }
        });
        run("third client keeps live peer", [] {
            u16 port=start_host(); Socket s{connect_to(port)}; handshake(s);
            Socket third{connect_to(port)}; tick(); auto r=read_socket(third,6);
            check(rd_u16(r.data()+4)==REFUSE_THIRD && g_state==ST_INMAP,"third refusal");
        });
        run("silent handshake timeout releases slot", [] {
            u16 port=start_host(); Socket s{connect_to(port)}; tick();
            test_clock_offset += COOP_HANDSHAKE_MS; tick();
            check(g_peer.sock==INVALID_SOCKET && g_state==ST_HOSTING,"timeout");
            Socket next{connect_to(port)}; handshake(next);
        });
        run("EOF in partial header and body", [] {
            for(int size=1; size<=5; ++size) {
                reset(); Socket s{connect_to(start_host())}; tick(); auto data=frame(MSG_HELLO,{COOP_PROTO,0}); data.resize(size);
                write_socket(s,data); shutdown(s,SD_SEND); tick();
                check(g_peer.sock==INVALID_SOCKET && logged("truncated frame"),"partial EOF retained");
            }
        });
        run("Leave before FIN and reconnect gets new player", [] {
            u16 port=start_host(); Socket s{connect_to(port)}; handshake(s);
            write_socket(s,frame(MSG_LEAVE)); shutdown(s,SD_SEND); tick();
            check(g_state==ST_HOSTING && !g_have_other,"leave cleanup");
            Socket next{connect_to(port)}; tick(); write_socket(next,frame(MSG_HELLO,{COOP_PROTO,0}));
            write_socket(next,frame(MSG_JOIN,join_body(test_level))); tick(); auto r=read_socket(next,34); confirm(next,r);
            check(rd_u16(r.data()+4)==3,"player id reused");
        });
        run("unexpected live Hello closes peer", [] {
            Socket s{connect_to(start_host())}; handshake(s); write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0})); tick();
            check(g_state==ST_HOSTING && !g_have_other,"unexpected Hello");
        });
        run("oversized frame rejected from header", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,{255,255,1,0}); tick();
            check(g_peer.sock==INVALID_SOCKET && logged("frame too large"),"oversized");
        });
        run("partial send and blocked SessionClose drain", [] {
            Socket s{connect_to(start_host())}; handshake(s);
            test_send_limit=2; coop_leave(); check(g_state==ST_LEAVING && g_peer.out_len==2,"partial close");
            test_send_limit=0; test_block_send=false; tick(); auto r=read_socket(s,4);
            shutdown(s,SD_SEND); tick();
            check(rd_u16(r.data()+2)==MSG_SESSION_CLOSE && g_state==ST_IDLE,"close lost");
        });
        run("blocked Refuse drains before closing", [] {
            Socket s{connect_to(start_host())}; tick(); test_block_send=true;
            write_socket(s,frame(MSG_HELLO,{99,0})); tick(); check(g_peer.phase==PH_CLOSING,"refusal not pending");
            test_block_send=false; tick(); auto r=read_socket(s,6); shutdown(s,SD_SEND); tick();
            check(rd_u16(r.data()+4)==REFUSE_PROTOCOL && g_state==ST_HOSTING,"refusal lost");
        });
        run("blocked third Refuse drains independently", [] {
            u16 port=start_host(); Socket s{connect_to(port)}; handshake(s); Socket third{connect_to(port)};
            test_block_send=true; tick(); check(g_state==ST_INMAP,"live peer affected");
            test_block_send=false; tick(); auto r=read_socket(third,6); check(rd_u16(r.data()+4)==REFUSE_THIRD,"third lost");
        });
        run("close deadline", [] {
            Socket s{connect_to(start_host())}; handshake(s); test_block_send=true; coop_leave();
            test_clock_offset+=COOP_CLOSE_MS; tick(); check(g_state==ST_IDLE,"close stuck");
        });
        run("load and transition guards", [] {
            start_host(); check(!coop_reject_load() && g_state==ST_IDLE,"Hosting load");
            Socket s{connect_to(start_host())}; handshake(s);
            check(coop_reject_load() && coop_reject_level_change() && g_state==ST_INMAP,"InMap guards");
        });
        run("level changes during handshake cancel", [] {
            Socket s{connect_to(start_host())}; tick(); test_level="l02_garbage"; tick();
            check(g_state==ST_IDLE,"old level handshake");
        });
        run("failed nonblocking connect", [] {
            u16 port; Socket spare{listener(port)}; closesocket(spare.value); spare.value=INVALID_SOCKET;
            coop_join("127.0.0.1",port); DWORD started=::GetTickCount();
            while(g_state!=ST_IDLE && ::GetTickCount()-started<6000) tick(1);
            check(g_state==ST_IDLE && logged("connect failed"),"connect not recovered");
        });
        run("client welcome, repeated welcome, zero id", [] {
            for(int mode=0; mode<3; ++mode) {
                reset(); u16 port; Socket host{listener(port)}; coop_join("127.0.0.1",port);
                Socket s{accept(host,NULL,NULL)}; tick(); u8 body[30]; welcome_body(body,mode==2?0:2);
                write_socket(s,frame(MSG_WELCOME,std::vector<u8>(body,body+30))); tick();
                if(mode==2) check(g_state==ST_IDLE,"zero player id");
                else {
                    check(g_state==ST_JOINING && g_peer.phase==PH_WAIT_ID_READY,"client needs commit");
                    write_socket(s,frame(MSG_ID_READY,{10,0,11,0})); tick();
                    finish_replica(s,false);
                    check(g_state==ST_INMAP && g_player==2 && g_map_owner==1,"client InMap");
                    if(mode==1) write_socket(s,frame(MSG_WELCOME,std::vector<u8>(body,body+30)));
                    else { write_socket(s,frame(MSG_SESSION_CLOSE)); shutdown(s,SD_SEND); }
                    tick(); check(g_state==ST_IDLE,"client close/repeated welcome");
                }
            }
        });
        run("client handshake timeout and pre-InMap load", [] {
            u16 port; Socket host{listener(port)}; coop_join("127.0.0.1",port); Socket s{accept(host,NULL,NULL)}; tick();
            check(g_state==ST_JOINING,"joining"); test_clock_offset+=COOP_HANDSHAKE_MS; tick();
            check(g_state==ST_IDLE,"client timeout"); coop_join("127.0.0.1",port);
            check(!coop_level_change_locked() && !coop_reject_level_change() && g_state==ST_IDLE,"Joining transition");
        });
        run("Idle remains inert", [] {
            coop_tick(); coop_leave(); check(!coop_reject_load() && !coop_reject_level_change(),"Idle guards");
            check(g_state==ST_IDLE && g_listen==INVALID_SOCKET && g_peer.sock==INVALID_SOCKET,"Idle side effect");
        });
        run("occupied union and reservations survive peer leave", [] {
            test_server.pool.Generate(1); test_server.pool.Generate(3);
            u16 port=start_host(); Socket s{connect_to(port)}; tick();
            auto body=join_body(test_level); body[2+test_level.size()] |= 4; // client owns id 2
            write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0})); write_socket(s,frame(MSG_JOIN,body)); tick();
            auto r=read_socket(s,34); check(rd_u16(r.data()+14)==5 && rd_u16(r.data()+16)==4,"occupied union"); confirm(s,r);
            write_socket(s,frame(MSG_LEAVE)); shutdown(s,SD_SEND); tick();
            check(test_server.pool.ReservedCount()==2,"host prematurely freed ids");
            Socket next{connect_to(port)}; tick(); write_socket(next,frame(MSG_HELLO,{COOP_PROTO,0}));
            write_socket(next,frame(MSG_JOIN,body)); tick(); auto r2=read_socket(next,34);
            check(rd_u16(r2.data()+14)==7 && rd_u16(r2.data()+16)==6,"issued id reused");
            coop_shutdown(); check(test_server.pool.ReservedCount()==0,"Closed leaked ids");
        });
        run("id exhaustion does not wrap or assert", [] {
            Socket s{connect_to(start_host())}; tick(); auto body=join_body(test_level);
            std::fill(body.begin()+2+test_level.size(),body.end(),u8(255));
            write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0})); write_socket(s,frame(MSG_JOIN,body)); tick();
            check(g_state==ST_HOSTING && logged("object id space exhausted"),"exhaustion");
        });
        run("reservation excludes local allocator and protects actor", [] {
            auto& ids=test_server.pool; u32 epoch=ids.Epoch(); check(!ids.Reserve(0,epoch) && !ids.Reserve(65535,epoch),"special ids");
            check(ids.Reserve(1,epoch),"reserve"); check(ids.Generate(65535)==0,"actor id changed");
            check(ids.Generate(65535)==2,"allocated held id");
            ids.Free(1,0); check(!ids.Reserve(1,epoch),"Free bypassed reservation");
            ids.Release(epoch); check(ids.Reserve(1,epoch),"released id unavailable");
        });
        run("client detects race and releases partial reservation", [] {
            u16 port; Socket host{listener(port)}; coop_join("127.0.0.1",port); Socket s{accept(host,NULL,NULL)}; tick();
            test_server.pool.Generate(11); // became busy AFTER Join snapshot
            u8 body[30]; welcome_body(body); write_socket(s,frame(MSG_WELCOME,std::vector<u8>(body,body+30))); tick();
            check(g_state!=ST_INMAP && g_peer.phase==PH_CLOSING && logged("refuse taken_id"),"collision admitted");
            shutdown(s,SD_SEND); tick(); check(g_state==ST_IDLE && test_server.pool.ReservedCount()==0,"partial reserve leaked");
            u8 bits[8192]; test_server.pool.Snapshot(bits,sizeof(bits));
            check((bits[1]&8)!=0 && (bits[1]&4)==0,"released local object instead of reserve");
        });
        run("missing and invalid IdReady never commits", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));
            write_socket(s,frame(MSG_JOIN,join_body(test_level))); tick(); read_socket(s,34);
            write_socket(s,frame(MSG_ID_READY,{0,0,0,0})); tick();
            check(g_state==ST_HOSTING && !g_have_other && test_server.pool.ReservedCount()==2,"invalid commit");
        });
        run("allocator reset invalidates session without freeing new ids", [] {
            Socket s{connect_to(start_host())}; handshake(s); test_server.pool.Clear(); test_server.pool.Generate(1); tick();
            test_clock_offset+=COOP_CLOSE_MS; tick();
            u8 bits[8192]; test_server.pool.Snapshot(bits,sizeof(bits));
            check(g_state==ST_IDLE && (bits[0]&2),"freed new epoch id");
        });
        run("protocol 1 refused", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{1,0})); tick();
            auto r=read_socket(s,6); check(rd_u16(r.data()+4)==REFUSE_PROTOCOL,"accepted old protocol");
        });
        run("last two valid ids and no wrap", [] {
            Socket s{connect_to(start_host())}; tick(); auto body=join_body(test_level);
            std::fill(body.begin()+2+test_level.size(),body.end(),u8(255));
            body.back() &= u8(0x9f); // only 65533,65534 free
            write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0})); write_socket(s,frame(MSG_JOIN,body)); tick();
            auto r=read_socket(s,34); check(rd_u16(r.data()+14)==65534 && rd_u16(r.data()+16)==65533,"last ids");
            confirm(s,r);
        });
        run("IdReady timeout holds host ids until Closed", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));
            write_socket(s,frame(MSG_JOIN,join_body(test_level))); tick(); read_socket(s,34);
            test_clock_offset+=COOP_HANDSHAKE_MS; tick();
            check(g_state==ST_HOSTING && test_server.pool.ReservedCount()==2,"pending timeout reused ids");
            coop_shutdown(); check(test_server.pool.ReservedCount()==0,"timeout cleanup");
        });
        run("concurrent local allocation and reservations stay unique", [] {
            auto& ids=test_server.pool; u32 epoch=ids.Epoch(); std::vector<u16> local, remote;
            std::thread allocator([&] { for(int i=0;i<2000;++i) local.push_back(ids.Generate(65535)); });
            std::thread reserver([&] { for(u16 i=1;i<2001;++i) if(ids.Reserve(i,epoch)) remote.push_back(i); });
            allocator.join(); reserver.join(); local.insert(local.end(),remote.begin(),remote.end());
            std::sort(local.begin(),local.end());
            check(std::adjacent_find(local.begin(),local.end())==local.end(),"duplicate id under concurrency");
        });
        run("switch free/reclaim cannot expose temporary free id", [] {
            auto& ids=test_server.pool; u32 epoch=ids.Epoch(); ids.Generate(17); std::atomic<bool> freed(false);
            std::thread switching([&] {
                xrCriticalSectionGuard guard(ids.SwitchLock());
                ids.Free(17,0); freed=true; Sleep(20); ids.Generate(17);
            });
            while(!freed) Sleep(1);
            bool stolen=ids.Reserve(17,epoch); switching.join();
            check(!stolen,"reserved switching object's id");
        });
        run("protocol 2 refused", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{2,0})); tick();
            check(rd_u16(read_socket(s,6).data()+4)==REFUSE_PROTOCOL,"accepted stage 3");
        });
        run("replica hold attach detach protects allocator", [] {
            auto& p=test_server.pool; auto e=p.Epoch();
            check(!p.Attach(1,e),"attached free id"); check(p.Reserve(1,e) && p.Attach(1,e),"attach");
            check(!p.Attach(1,e),"duplicate body"); p.Release(e);
            check(p.ReservedCount()==1,"released live body"); p.Detach(1,e); p.Release(e);
            check(p.ReservedCount()==0,"hold leaked");
        });
        run("missing visual rejects before body", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));
            write_socket(s,frame(MSG_JOIN,join_body(test_level))); tick(); auto w=read_socket(s,34);
            write_socket(s,frame(MSG_ID_READY,{w.begin()+14,w.begin()+18})); tick(); read_frame(s,MSG_ID_READY); read_frame(s,MSG_APPEARANCE);
            test_visual_valid=false; write_socket(s,frame(MSG_APPEARANCE,appearance_body())); tick();
            check(rd_u16(read_frame(s,MSG_REFUSE).data())==REFUSE_VISUAL && !test_body,"visual refusal");
        });
        run("bad appearance and ready timeout never spawn", [] {
            for(int mode=0; mode<3; ++mode) {
                reset(); Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));
                write_socket(s,frame(MSG_JOIN,join_body(test_level))); tick(); auto w=read_socket(s,34);
                write_socket(s,frame(MSG_ID_READY,{w.begin()+14,w.begin()+18})); tick(); read_frame(s,MSG_ID_READY); read_frame(s,MSG_APPEARANCE);
                auto a=appearance_body(); if(mode==0) a.push_back(0); write_socket(s,frame(MSG_APPEARANCE,a)); tick();
                if(mode==1) { write_socket(s,frame(MSG_REPLICA_READY,{0,0})); tick(); }
                if(mode==2) { test_clock_offset+=COOP_HANDSHAKE_MS; tick(); }
                check(!test_body && g_state==ST_HOSTING,"bad appearance/ready spawned");
            }
        });
        run("pose validation rejects NaN and trailing bytes", [] {
            for(int mode=0; mode<3; ++mode) {
                reset(); Socket s{connect_to(start_host())}; handshake(s); auto p=pose_body();
                if(mode==0) { p[0]=0; p[1]=0; p[2]=192; p[3]=127; }
                if(mode==1) p.push_back(0);
                if(mode==2) p[20]=255;
                write_socket(s,frame(MSG_POSE,p)); tick(); check(!test_body && g_state==ST_HOSTING,"invalid pose survived");
            }
        });
        run("pose names and finite coordinates roundtrip", [] {
            coop_wire::Pose p; p.x=17.25f; p.pitch=-0.5f; p.movement=3; strcpy_s(p.clips[0],"walk_cycle");
            u8 b[512]; coop_wire::Writer w(b,sizeof(b)); w.pose(p);
            coop_wire::Pose q; coop_wire::Reader r(b,w.size); r.pose(q);
            check(r.done() && q.x==p.x && q.pitch==p.pitch && !strcmp(q.clips[0],"walk_cycle"),"pose roundtrip");
            for(unsigned n=0;n<w.size;++n) { coop_wire::Reader truncated(b,n); truncated.pose(q); check(!truncated.done(),"truncated pose"); }
        });
        run("pose send rate and backpressure", [] {
            Socket s{connect_to(start_host())}; handshake(s); test_send_pose=true; tick(1); read_frame(s,MSG_POSE);
            const u32 last=g_last_pose; tick(1); check(g_last_pose==last,"faster than 10Hz");
            test_block_send=true; test_clock_offset+=100; tick(1); auto pending=g_peer.out_len;
            check(pending>0,"expected pending pose"); test_clock_offset+=1000; tick(5);
            check(g_peer.out_len==pending && test_body,"pose queue grew");
        });
        run("leave destroys replica before releasing ids", [] {
            Socket s{connect_to(start_host())}; handshake(s); coop_shutdown();
            check(!test_body && test_server.pool.ReservedCount()==0,"body/hold survived shutdown");
        });
        run("display interpolation is continuous and never extrapolates", [] {
            CCoopPoseInterpolator smooth; coop_wire::Pose a,b; a.x=10; b.x=11;
            smooth.receive(a,1000); check(smooth.sample(1000).x==10,"initial snap");
            smooth.receive(b,1100); check(smooth.sample(1100).x==10,"packet caused jump");
            check(std::fabs(smooth.sample(1150).x-10.5f)<.001f,"not interpolated");
            check(smooth.sample(1300).x==11 && smooth.sample(5000).x==11,"extrapolation");
            b.x=12; smooth.receive(b,1150); check(std::fabs(smooth.sample(1150).x-10.5f)<.001f,"mid-flight discontinuity");
        });
        run("angle interpolation takes short arc and clock wraps", [] {
            CCoopPoseInterpolator smooth; coop_wire::Pose a,b; a.yaw=3.1f; b.yaw=-3.1f;
            smooth.receive(a,0xfffffff0u); smooth.receive(b,0xfffffff0u);
            check(std::fabs(std::fabs(smooth.sample(34).yaw)-3.14159265f)<.001f,"angle crossed through zero");
            check(std::fabs(smooth.sample(84).yaw-3.1831853f)<.001f,"clock wrap");
        });
        run("teleport resets interpolation", [] {
            CCoopPoseInterpolator smooth; coop_wire::Pose a,b; b.x=200;
            smooth.receive(a,10); smooth.receive(b,20); check(smooth.sample(20).x==200,"teleport slid through geometry");
        });
        run("protocol 3 refused before replica", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{3,0})); tick();
            check(rd_u16(read_frame(s,MSG_REFUSE).data())==REFUSE_PROTOCOL,"accepted stage4");
        });
        run("remote death freezes once and ignores late pose", [] {
            Socket s{connect_to(start_host())}; handshake(s);
            write_socket(s,frame(MSG_POSE,pose_body())); tick(); check(test_pose_count==1,"initial pose");
            write_socket(s,frame(MSG_DIED)); tick();
            check(test_frozen && test_body && g_state==ST_INMAP && !g_local_dead,"death closed or killed local");
            write_socket(s,frame(MSG_DIED)); write_socket(s,frame(MSG_POSE,pose_body())); tick();
            check(test_freezes==1 && test_pose_count==1,"duplicate death or resurrection");
            check(coop_suppress_game_over(),"co-op game over not suppressed");
        });
        run("local death emitted once and no more pose", [] {
            Socket s{connect_to(start_host())}; handshake(s); test_alive=false; test_send_pose=true; tick();
            read_frame(s,MSG_DIED); const auto stamp=g_last_pose;
            test_clock_offset+=1000; tick(); check(g_last_pose==stamp && g_local_dead && g_state==ST_INMAP,"pose after local death");
            u_long bytes=1; ioctlsocket(s,FIONREAD,&bytes); check(bytes==0,"repeated death");
        });
        run("blocked death drains exactly once", [] {
            Socket s{connect_to(start_host())}; handshake(s); test_block_send=true; test_alive=false; tick();
            check(g_peer.out_len==4 && g_local_dead && g_state==ST_INMAP,"death not queued");
            tick(); check(g_peer.out_len==4,"duplicate pending death"); test_block_send=false; tick(); read_frame(s,MSG_DIED);
        });
        run("malformed Died cannot freeze", [] {
            Socket s{connect_to(start_host())}; handshake(s); write_socket(s,frame(MSG_DIED,{1})); tick();
            check(g_state==ST_HOSTING && !test_body && !test_frozen,"bad death accepted");
        });
        run("death before handshake commit rejected", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_DIED)); tick();
            check(g_state==ST_HOSTING && !test_body && !test_frozen,"pre-live death accepted");
        });
        run("frozen body removed on EOF and rejoin is fresh", [] {
            u16 port=start_host(); Socket s{connect_to(port)}; handshake(s); u16 old=g_other_replica;
            write_socket(s,frame(MSG_DIED)); tick(); shutdown(s,SD_SEND); tick();
            check(!test_body && !g_remote_dead && g_state==ST_HOSTING,"frozen EOF cleanup");
            Socket next{connect_to(port)}; write_socket(next,frame(MSG_HELLO,{COOP_PROTO,0}));
            write_socket(next,frame(MSG_JOIN,join_body(test_level))); tick(); auto w=read_socket(next,34); confirm(next,w);
            check(g_other==3 && g_other_replica!=old && !g_remote_dead,"rejoin inherited death/id");
        });
        run("dead actor cannot start or finish handshake", [] {
            test_alive=false; coop_host(); coop_join("127.0.0.1",5447); check(g_state==ST_IDLE,"dead actor opened session");
            test_alive=true; Socket s{connect_to(start_host())}; tick(); test_alive=false; tick();
            check(g_state==ST_HOSTING && g_peer.sock==INVALID_SOCKET,"dead handshake survived");
        });
        run("Idle retains single-player game over", [] {
            check(!coop_suppress_game_over(),"Idle suppresses game over");
            start_host(); check(!coop_suppress_game_over(),"Hosting suppresses offline death");
            coop_shutdown(); check(!coop_suppress_game_over(),"shutdown suppresses game over");
        });
        run("menu host offer uses no replica ids", [] {
            Socket s{connect_to(start_host())}; tick(); const std::string id(32,'2');
            write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0})); write_socket(s,frame(MSG_MENU_JOIN,{id.begin(),id.end()})); tick();
            auto offer=read_frame(s,MSG_MENU_WELCOME);
            check(g_peer.phase==PH_WAIT_WORLD && g_state==ST_HOSTING && !test_body && test_server.pool.ReservedCount()==0,"premature bootstrap objects");
            check(rd_u16(offer.data()+32)==test_level.size(),"world map name");
            write_socket(s,frame(MSG_LEAVE)); tick(); check(g_state==ST_HOSTING && g_peer.sock==INVALID_SOCKET,"menu leave");
        });
        run("cash reward is bounded and stable under repeated delivery", [] {
            const coop_pickup::Request receipt{{12345,1,1},2,3,44,0};
            const auto amount=coop_pickup::wallet_roll(receipt,"50,100");
            check(amount>=50 && amount<=100 && amount==coop_pickup::wallet_roll(receipt," 50 , 100 "),"range rerolled");
            check(coop_pickup::wallet_roll(receipt,"500")==500,"fixed amount");
            for(const char* bad:{"","-1","0,4","10,5","50,","10,20 extra","2147483648"})
                check(coop_pickup::wallet_roll(receipt,bad)<0,"invalid payout accepted");
        });
        run("join before the first main menu dialog remains Idle", [] {
            g_pGameLevel=nullptr;test_menu_ready=false;coop_join("127.0.0.1",5447);test_menu_ready=true;
            check(g_state==ST_IDLE && g_peer.sock==INVALID_SOCKET && !shared_map_ready(),"early join opened a session");
        });
        run("menu client without Level reaches AwaitWorld", [] {
            u16 port; Socket host{listener(port)}; g_pGameLevel=nullptr; test_alive=false;
            coop_join("127.0.0.1",port); Socket s{accept(host,NULL,NULL)}; tick();
            read_frame(s,MSG_HELLO); auto id=read_frame(s,MSG_MENU_JOIN); check(id.size()==32,"persistent identity");
            std::vector<u8> offer(34+test_level.size(),'2'); wr_u16(offer.data()+32,u16(test_level.size()));
            std::copy(test_level.begin(),test_level.end(),offer.begin()+34);
            append_scope(offer); write_socket(s,frame(MSG_MENU_WELCOME,offer)); tick();
            check(g_state==ST_AWAIT_WORLD && !g_id_server && !test_body,"menu needs Level or spawned body");
            test_clock_offset+=11000; write_socket(s,frame(MSG_BOOT_HEARTBEAT)); tick();
            check(g_state==ST_AWAIT_WORLD,"old handshake timer killed menu");
            write_socket(s,frame(MSG_SESSION_CLOSE)); tick(); check(g_state==ST_IDLE,"host close in menu");
        });
        run("duplicate and malformed persistent identity rejected", [] {
            for(int mode=0;mode<3;++mode) {
                reset(); Socket s{connect_to(start_host())}; tick(); std::string id(32,mode==0?'1':mode==1?'z':'0');
                write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0})); write_socket(s,frame(MSG_MENU_JOIN,{id.begin(),id.end()})); tick();
                check(rd_u16(read_frame(s,MSG_REFUSE).data())==REFUSE_IDENTITY,"bad identity admitted");
            }
        });
        run("menu peer heartbeat timeout releases slot", [] {
            Socket s{connect_to(start_host())}; tick(); std::string id(32,'2');
            write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0})); write_socket(s,frame(MSG_MENU_JOIN,{id.begin(),id.end()})); tick(); read_frame(s,MSG_MENU_WELCOME);
            test_clock_offset+=30000; tick(); check(g_state==ST_HOSTING && g_peer.sock==INVALID_SOCKET,"bootstrap slot stuck");
        });
        run("menu peer occupies single slot", [] {
            u16 port=start_host(); Socket s{connect_to(port)}; tick(); std::string id(32,'2');
            write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0})); write_socket(s,frame(MSG_MENU_JOIN,{id.begin(),id.end()})); tick(); read_frame(s,MSG_MENU_WELCOME);
            Socket third{connect_to(port)}; tick(); check(rd_u16(read_frame(third,MSG_REFUSE).data())==REFUSE_THIRD,"third admitted while bootstrap");
        });
        run("old protocol 4 refused", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{4,0})); tick();
            check(rd_u16(read_frame(s,MSG_REFUSE).data())==REFUSE_PROTOCOL,"accepted old stage5");
        });
        run("world codec ordered pair and CRC", [] {
            coop_world_wire::Pair source, target; coop_world_snapshot(source); u8 manifest[80]; size_t manifest_size=0;
            check(source.manifest(manifest,manifest_size) && target.begin(manifest,manifest_size),"manifest");
            for(unsigned i=0;i<coop_world_wire::file_count;++i) {
                std::vector<u8> chunk(5+source.files[i].size()); chunk[0]=u8(i);
                std::copy(source.files[i].begin(),source.files[i].end(),chunk.begin()+5);
                check(target.append(chunk.data(),chunk.size()),"chunk");
            }
            check(target.finish(0) && target.files[0]==source.files[0] && target.files[1]==source.files[1],"pair mismatch");
            check(!target.finish(0) && !target.begin(manifest,manifest_size),"duplicate transfer accepted");
        });
        run("world codec rejects lengths offsets corruption and truncation", [] {
            coop_world_wire::Pair source; coop_world_snapshot(source); u8 manifest[80]; size_t manifest_size=0; source.manifest(manifest,manifest_size);
            for(int mode=0;mode<9;++mode) {
                coop_world_wire::Pair target; u8 offer[80]; memcpy(offer,manifest,manifest_size);
                if(mode==0) coop_world_wire::write32(offer,0);
                if(mode==1) coop_world_wire::write32(offer+8,coop_world_wire::max_file+1);
                if(mode<2) { check(!target.begin(offer,manifest_size),"size accepted"); continue; }
                check(target.begin(offer,manifest_size),"manifest rejected");
                std::vector<u8> chunk(25,1); chunk[0]=0; coop_world_wire::write32(chunk.data()+1,0);
                if(mode==2) chunk[0]=1;
                if(mode==3) coop_world_wire::write32(chunk.data()+1,0xffffffff);
                if(mode==4) chunk.back()=3;
                if(mode==5) chunk.push_back(1);
                if(mode==6) chunk.resize(5);
                if(mode==7) { check(!target.finish(0),"truncated end"); continue; }
                if(mode==8) { check(target.append(chunk.data(),chunk.size()),"first chunk"); }
                check(!target.append(chunk.data(),chunk.size()),"bad chunk accepted");
            }
        });
        run("world host sends pair then waits through loading", [] {
            Socket s{connect_to(start_host())}; tick(); std::string id(32,'2');
            write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0})); write_socket(s,frame(MSG_MENU_JOIN,{id.begin(),id.end()})); tick();
            read_frame(s,MSG_MENU_WELCOME); read_frame(s,MSG_CHARACTER_REQUEST);
            write_socket(s,frame(MSG_CHARACTER_CREATE,coop_character_wire::encode(sample_choice())));tick();
            read_frame(s,MSG_CHARACTER_ACCEPTED); auto offer=read_frame(s,MSG_WORLD_BEGIN);
            coop_world_wire::Pair target;coop_world_wire::BundleReceiver receiver;
            check(receiver.begin(g_world_scope,offer.data(),offer.size(),target),"offer");
            for(unsigned i=0;i<coop_world_wire::file_count+1;++i) { auto c=read_frame(s,MSG_WORLD_CHUNK); check(receiver.append(c.data(),c.size(),target),"host chunk"); }
            read_frame(s,MSG_WORLD_END); check(receiver.finish(0,target),"end");
            write_socket(s,frame(MSG_WORLD_LOADING)); tick(); test_clock_offset+=40000; tick();
            check(g_world_phase==W_LOADING && !test_body,"loading timeout too short");
            write_socket(s,frame(MSG_WORLD_LOADED,checkpoint_body(receiver.manifest.checkpoint()))); tick();
            receive_host_tail(s,receiver.manifest.checkpoint());
            check(g_world_phase==W_LOADED && test_server.pool.ReservedCount()==0,"premature identity admission");
            check(test_tail_active,"tail released at file delivery/world loaded");
        });
        run("lost bootstrap tail aborts without incoming frames", [] {
            Socket s{connect_to(start_host())};tick();g_peer.phase=PH_WAIT_WORLD;g_world_phase=W_LOADING;
            test_tail_active=true;test_tail_valid=false;tick();
            check(g_state==ST_HOSTING && g_peer.sock==INVALID_SOCKET && !test_tail_active && test_tail_releases==1,"lost tail kept bootstrap");
        });
        run("tail pin failure aborts snapshot sending", [] {
            Socket s{connect_to(start_host())};tick();g_peer.phase=PH_WAIT_WORLD;g_world_phase=W_SNAPSHOT;
            g_world_started=g_boot_received=GetTickCount();test_tail_begin_ok=false;tick();
            check(g_state==ST_HOSTING && g_peer.sock==INVALID_SOCKET && !test_tail_active,"pin failure admitted snapshot");
        });
        run("window cursor survives admission and releases on leave", [] {
            Socket s{connect_to(start_host())};tick();test_tail_active=true;handshake(s);
            check(test_tail_active && test_tail_releases==0,"cursor lost on live admission");coop_leave();test_clock_offset+=COOP_CLOSE_MS;tick();check(!test_tail_active,"cursor survived leave");
        });
        run("world loading has absolute deadline", [] {
            Socket s{connect_to(start_host())}; tick(); g_peer.phase=PH_WAIT_WORLD; g_world_phase=W_LOADING;
            g_world_started=GetTickCount(); g_boot_received=GetTickCount(); test_clock_offset+=300001;
            write_socket(s,frame(MSG_BOOT_HEARTBEAT)); tick();
            check(g_state==ST_HOSTING && g_peer.sock==INVALID_SOCKET,"unbounded load");
        });
        run("client world load preserves socket until confirmation", [] {
            u16 port; Socket host{listener(port)}; g_pGameLevel=nullptr; test_alive=false;
            coop_join("127.0.0.1",port); Socket s{accept(host,NULL,NULL)}; tick();
            read_frame(s,MSG_HELLO); read_frame(s,MSG_MENU_JOIN);
            std::vector<u8> offer(34+test_level.size(),'2'); wr_u16(offer.data()+32,u16(test_level.size()));
            std::copy(test_level.begin(),test_level.end(),offer.begin()+34); append_scope(offer); write_socket(s,frame(MSG_MENU_WELCOME,offer)); tick();
            coop_character_wire::Profile profile; coop_character_validate(sample_choice(),test_level.c_str(),profile); profile.returning=true;
            write_socket(s,frame(MSG_CHARACTER_ACCEPTED,coop_character_wire::encode(profile)));tick();
            coop_world_wire::Pair source; coop_world_snapshot(source); u8 manifest[80]; size_t manifest_size=0; source.manifest(manifest,manifest_size);
            std::array<uint8_t,coop_world_wire::SnapshotBundleManifest::wire_bytes> bundle_manifest;std::vector<u8> baseline;
            check(coop_world_export_bundle(source,g_world_scope,bundle_manifest,baseline),"bundle fixture");
            std::vector<u8> scoped_manifest(bundle_manifest.begin(),bundle_manifest.end());
            write_socket(s,frame(MSG_WORLD_BEGIN,scoped_manifest));
            for(unsigned i=0;i<coop_world_wire::file_count;++i) {
                std::vector<u8> chunk(5+source.files[i].size()); chunk[0]=u8(i);
                std::copy(source.files[i].begin(),source.files[i].end(),chunk.begin()+5); write_socket(s,frame(MSG_WORLD_CHUNK,chunk));
            }
            std::vector<u8> csb(5+baseline.size());csb[0]=3;std::copy(baseline.begin(),baseline.end(),csb.begin()+5);
            write_socket(s,frame(MSG_WORLD_CHUNK,csb));
            write_socket(s,frame(MSG_WORLD_END)); tick(); read_frame(s,MSG_WORLD_LOADING);
            check(test_world_installed && test_world_started && g_state==ST_LOADING_WORLD,"load not started");
            g_pGameLevel=(void*)1; test_alive=true; test_clock_offset+=40000; test_world_ready=true; tick();
            check(g_world_phase==W_WAIT_CONFIRM && !test_body && !shared_map_ready(),"socket lost or premature shared map");
            auto loaded=read_frame(s,MSG_WORLD_LOADED);coop_world_wire::SnapshotCheckpoint checkpoint;
            check(coop_world_wire::decode_journal_checkpoint(loaded.data(),loaded.size(),checkpoint),"loaded checkpoint");send_client_tail(s,checkpoint);
            check(g_state==ST_JOINING && g_peer.phase==PH_WAIT_WELCOME && !test_body,"character apply did not open id handshake");
            read_frame(s,MSG_CHARACTER_READY);read_frame(s,MSG_JOIN);
            u8 welcome[30];welcome_body(welcome);
            write_socket(s,frame(MSG_BOOT_HEARTBEAT));write_socket(s,frame(MSG_WELCOME,{welcome,welcome+30}));tick();
            read_frame(s,MSG_ID_READY);write_socket(s,frame(MSG_ID_READY,{10,0,11,0}));tick();finish_replica(s);
            check(g_state==ST_INMAP && test_body && shared_map_ready(),"menu client did not reach committed shared map");
            write_socket(s,frame(MSG_SESSION_CLOSE)); tick(); check(g_state==ST_IDLE && !test_world_started,"loaded world abort");
        });
        run("snapshot remains available while a cancelled native start drains", [] {
            for (bool local_leave : {false, true}) {
                reset();
                g_pGameLevel = nullptr;
                u16 port;
                Socket host{listener(port)};
                coop_join("127.0.0.1", port);
                Socket peer{accept(host, NULL, NULL)};
                tick();
                g_peer.phase = PH_WAIT_WORLD;
                g_world_phase = W_LOADING;
                g_state = ST_LOADING_WORLD;
                test_world_installed = test_world_started = test_start_queued = true;
                if (local_leave)
                    coop_leave();
                else
                    close_sock(peer.value);
                tick();
                check(g_state == ST_CANCELLING_LOAD && g_peer.sock == INVALID_SOCKET, "transport not revoked");
                check(coop_reject_load() && coop_reject_level_change(), "another load can release snapshot");
                check(test_world_installed && test_world_started && !test_disconnects, "queued start lost its files");
                g_pGameLevel = (void*)1;
                test_level_loading = true;
                test_start_queued = false;
                tick();
                check(test_world_installed && !test_disconnects && !test_body, "native loading interrupted");
                test_level_loading = false;
                tick();
                check(g_state == ST_CANCELLING_LOAD && test_world_installed && test_disconnects == 1,
                    "disconnect not deferred exactly once");
                coop_shutdown(); // CLevel::net_Stop
                check(g_state == ST_IDLE && !test_world_installed && !test_body, "cancelled world retained");
            }
        });
        run("unsolicited world data rejected", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_WORLD_BEGIN,std::vector<u8>(16,1))); tick();
            check(g_peer.sock==INVALID_SOCKET && !test_body,"unsolicited world accepted");
        });
        run("old menu protocol 5 refused", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{5,0})); tick();
            check(rd_u16(read_frame(s,MSG_REFUSE).data())==REFUSE_PROTOCOL,"accepted old menu protocol");
        });
        run("world filename rejects paths commands and embedded NUL", [] {
            coop_world_wire::Pair source; coop_world_snapshot(source); u8 manifest[80]; size_t size=0;
            check(source.manifest(manifest,size),"valid snapshot name");
            const std::vector<std::string> invalid = {
                "../user_save", "coop_boot_0123456789abcdef0123456789abcde/",
                "coop_boot_0123456789abcdef0123456789abcde)",
                "coop_boot_0123456789abcdef0123456789abcdez",
                std::string("coop_boot_0123456789abcdef0123456789abcdef\0x",44)
            };
            for (const auto& name : invalid) {
                std::vector<u8> offer(manifest,manifest+coop_world_wire::manifest_prefix); offer.insert(offer.end(),name.begin(),name.end());
                coop_world_wire::Pair target; check(!target.begin(offer.data(),offer.size()),"unsafe snapshot basename accepted");
            }
            coop_world_wire::Pair target; check(target.begin(manifest,size),"safe basename rejected");
        });
        run("character codec roundtrip and malformed inputs", [] {
            auto c=sample_choice(); auto bytes=coop_character_wire::encode(c); coop_character_wire::Choice decoded;
            check(coop_character_wire::decode(bytes.data(),bytes.size(),decoded),"choice decode");
            check(!strcmp(decoded.gear,c.gear),"gear changed");
            auto bad=bytes;bad.push_back(0);check(!coop_character_wire::decode(bad.data(),bad.size(),decoded),"trailing data accepted");
            bad=bytes;bad[2]=0;check(!coop_character_wire::decode(bad.data(),bad.size(),decoded),"embedded NUL accepted");
            bad=bytes;bad[0]=255;bad[1]=255;check(!coop_character_wire::decode(bad.data(),bad.size(),decoded),"huge name accepted");
            strcpy(c.faction,"../actor");bad=coop_character_wire::encode(c);check(!coop_character_wire::decode(bad.data(),bad.size(),decoded),"section path accepted");
            coop_character_wire::Profile p,q;coop_character_validate(sample_choice(),test_level.c_str(),p);p.returning=true;p.x=12.5f;
            check(coop_character_wire::unhex(coop_character_wire::hex(p).c_str(),q) && q.returning && q.x==12.5f,"saved profile roundtrip");
            p.money=-1;bad=coop_character_wire::encode(p);check(!coop_character_wire::decode(bad.data(),bad.size(),q),"negative grant accepted");
            check(!coop_character_wire::unhex("nothex",q),"bad stored profile");
        });
        run("menu character UI submit is bounded and single use", [] {
            u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
            coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
            std::vector<u8> offer(34+test_level.size(),'2');wr_u16(offer.data()+32,u16(test_level.size()));
            std::copy(test_level.begin(),test_level.end(),offer.begin()+34);append_scope(offer); write_socket(s,frame(MSG_MENU_WELCOME,offer));
            write_socket(s,frame(MSG_CHARACTER_REQUEST,{1}));tick();
            check(test_character_shown && g_state==ST_AWAIT_CHARACTER && !g_pGameLevel && !g_id_server,"menu choice requires level");
            auto c=sample_choice();check(coop_character_submit(c.name,c.faction,c.spawn,c.icon,c.gear),"submit");tick();
            auto body=read_frame(s,MSG_CHARACTER_CREATE);coop_character_wire::Choice decoded;
            check(coop_character_wire::decode(body.data(),body.size(),decoded),"bad submitted wire");
            check(!coop_character_submit(c.name,c.faction,c.spawn,c.icon,c.gear),"duplicate submission");
            write_socket(s,frame(MSG_SESSION_CLOSE));tick();check(g_state==ST_IDLE && !test_character_shown,"choice UI not closed");
        });
        run("host rejects disallowed loadout without snapshot or ids", [] {
            Socket s{connect_to(start_host())};std::string id(32,'2');
            write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));write_socket(s,frame(MSG_MENU_JOIN,{id.begin(),id.end()}));tick();
            read_frame(s,MSG_MENU_WELCOME);read_frame(s,MSG_CHARACTER_REQUEST);test_character_valid=false;
            write_socket(s,frame(MSG_CHARACTER_CREATE,coop_character_wire::encode(sample_choice())));tick();
            check(g_peer.sock==INVALID_SOCKET && !test_body && test_server.pool.ReservedCount()==0 && test_profile.empty(),"invalid choice admitted");
        });
        run("character ready before loaded rejected", [] {
            Socket s{connect_to(start_host())};std::string id(32,'2');
            write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));write_socket(s,frame(MSG_MENU_JOIN,{id.begin(),id.end()}));tick();
            write_socket(s,frame(MSG_CHARACTER_READY));tick();check(g_peer.sock==INVALID_SOCKET && test_server.pool.ReservedCount()==0,"early ready admitted");
        });
        run("menu character reaches replica and returns at saved position", [] {
            u16 port=start_host();Socket s{connect_to(port)};std::string id(32,'2');
            write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));write_socket(s,frame(MSG_MENU_JOIN,{id.begin(),id.end()}));tick();
            read_frame(s,MSG_MENU_WELCOME);read_frame(s,MSG_CHARACTER_REQUEST);
            write_socket(s,frame(MSG_CHARACTER_CREATE,coop_character_wire::encode(sample_choice())));tick();
            read_frame(s,MSG_CHARACTER_ACCEPTED);read_frame(s,MSG_WORLD_BEGIN);
            for(unsigned i=0;i<coop_world_wire::file_count+1;++i) read_frame(s,MSG_WORLD_CHUNK);
            read_frame(s,MSG_WORLD_END);
            check(test_profile.empty() && !test_body,"profile committed before load");
            write_socket(s,frame(MSG_WORLD_LOADING));write_socket(s,frame(MSG_WORLD_LOADED,checkpoint_body({g_world_scope,1,0})));tick();receive_host_tail(s,{g_world_scope,1,0});
            write_socket(s,frame(MSG_CHARACTER_READY));write_socket(s,frame(MSG_JOIN,join_body(test_level)));tick();
            auto welcome=read_socket(s,34);confirm(s,welcome);check(!test_profile.empty() && g_state==ST_INMAP && shared_map_ready(),"character commit missing");
            coop_wire::Pose pose;pose.x=21;pose.y=4;pose.z=35;u8 data[512];coop_wire::Writer writer(data,sizeof(data));writer.pose(pose);
            write_socket(s,frame(MSG_POSE,{data,data+writer.size}));tick();
            write_socket(s,frame(MSG_LEAVE));tick();check(!test_body && g_state==ST_HOSTING,"leave");
            Socket again{connect_to(port)};write_socket(again,frame(MSG_HELLO,{COOP_PROTO,0}));write_socket(again,frame(MSG_MENU_JOIN,{id.begin(),id.end()}));tick();
            read_frame(again,MSG_MENU_WELCOME);auto accepted=read_frame(again,MSG_CHARACTER_ACCEPTED);coop_character_wire::Profile profile;
            check(coop_character_wire::decode(accepted.data(),accepted.size(),profile) && profile.returning && profile.x==21 && profile.z==35,"return profile/position lost");
            check(!test_body && g_world_phase!=W_AWAIT_CHARACTER,"return spawned early or required new choice");
        });
        run("return on another host map refused", [] {
            Socket s{connect_to(start_host())};coop_character_wire::Profile p;coop_character_validate(sample_choice(),"l02_garbage",p);test_profile=coop_character_wire::hex(p);
            std::string id(32,'2');write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));write_socket(s,frame(MSG_MENU_JOIN,{id.begin(),id.end()}));tick();
            check(g_peer.sock==INVALID_SOCKET && !test_body,"other map return silently relocated");
        });
        run("old world protocol 6 refused", [] {
            Socket s{connect_to(start_host())};tick();write_socket(s,frame(MSG_HELLO,{6,0}));tick();
            check(rd_u16(read_frame(s,MSG_REFUSE).data())==REFUSE_PROTOCOL,"accepted incompatible B0.2");
        });
        run("failed or stalled character application cannot reserve ids", [] {
            for(int result : {-1,0}) {
                reset();u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
                coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();
                g_pGameLevel=(void*)1;test_alive=true;g_peer.phase=PH_WAIT_WORLD;g_state=ST_AWAIT_CHARACTER;
                strcpy(g_level,test_level.c_str());g_world_phase=W_APPLY_CHARACTER;g_character_valid=true;
                g_world_started=GetTickCount();g_boot_received=GetTickCount();test_character_apply_result=result;tick();
                if(result==0){test_character_clock+=15001;tick();}
                check(g_state==ST_IDLE && !test_body && test_server.pool.ReservedCount()==0,"failed application admitted");
            }
        });
        run("character apply waits for loading and excludes paused time", [] {
            u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
            coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();
            g_pGameLevel=(void*)1;test_alive=true;g_peer.phase=PH_WAIT_WORLD;g_state=ST_AWAIT_CHARACTER;
            strcpy(g_level,test_level.c_str());g_world_phase=W_APPLY_CHARACTER;g_character_valid=true;
            g_world_started=GetTickCount();g_boot_received=GetTickCount();test_character_can_run=false;
            test_character_apply_result=0;test_clock_offset+=20000;write_socket(s,frame(MSG_BOOT_HEARTBEAT));tick();
            check(!g_character_applying && g_state==ST_AWAIT_CHARACTER,"applied while loading");
            test_character_can_run=true;tick();check(g_character_applying,"did not apply when ready");
            test_character_can_run=false;test_clock_offset+=20000;write_socket(s,frame(MSG_BOOT_HEARTBEAT));tick();
            check(g_state==ST_AWAIT_CHARACTER && !test_body,"paused wall time killed apply");
            test_character_can_run=true;test_character_clock+=15001;tick();
            check(g_state==ST_IDLE && test_server.pool.ReservedCount()==0,"active timeout disabled");
        });
        run("world scope survives peer reconnect but not host restart", [] {
            const u16 port=start_host();const auto original=g_world_scope;
            Socket s{connect_to(port)};handshake(s);
            write_socket(s,frame(MSG_LEAVE));tick();
            check(g_state==ST_HOSTING && g_world_scope==original,"peer leave reset world scope");
            Socket again{connect_to(port)};tick();write_socket(again,frame(MSG_HELLO,{COOP_PROTO,0}));
            write_socket(again,frame(MSG_JOIN,join_body(test_level)));tick();
            auto welcome=read_frame(again,MSG_WELCOME);coop_world::Scope received;
            check(welcome.size()==30 && coop_world_wire::decode(welcome.data()+14,16,received) && received==original,"reconnect got another world scope");
            coop_shutdown();check(!g_world_scope.valid(),"scope survived shutdown");
            start_host();check(g_world_scope.valid() && !(g_world_scope==original),"host restart reused scope");
        });
        run("menu scope rejects missing invalid and unsupported assignment", [] {
            for(unsigned mode=0;mode<6;++mode) {
                reset();u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
                coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();
                read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
                std::vector<u8> offer(34+test_level.size(),'2');wr_u16(offer.data()+32,u16(test_level.size()));
                std::copy(test_level.begin(),test_level.end(),offer.begin()+34);const size_t offset=offer.size();append_scope(offer);
                if(mode==0) offer.resize(offset);
                if(mode==1) offer.push_back(0);
                if(mode==2) std::fill(offer.begin()+offset,offer.begin()+offset+8,u8(0));
                if(mode==3) offer[offset+8]=2;
                if(mode==4) offer[offset+12]=2;
                if(mode==5) offer.pop_back();
                write_socket(s,frame(MSG_MENU_WELCOME,offer));tick();
                check(g_state==ST_IDLE && !g_world_scope.valid() && !test_world_installed,"bad scope entered bootstrap");
            }
        });
        run("snapshot from a different scope rejected before installation", [] {
            for(unsigned mode=0;mode<4;++mode) {
                reset();u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
                coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();
                read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
                g_world_scope={123,1,1};g_peer.phase=PH_WAIT_WORLD;g_world_phase=W_RECEIVING;
                coop_world_wire::Pair source;coop_world_snapshot(source);u8 manifest[80];size_t count=0;
                check(source.manifest(manifest,count),"fixture manifest");
                auto scope=g_world_scope;if(mode==0) ++scope.session;if(mode==1) ++scope.map;if(mode==2) ++scope.authority_epoch;
                std::array<uint8_t,coop_world_wire::SnapshotBundleManifest::wire_bytes> bundle;std::vector<u8> baseline;
                check(coop_world_export_bundle(source,scope,bundle,baseline),"foreign bundle fixture");
                std::vector<u8> body(bundle.begin(),bundle.end());if(mode==3)body.pop_back();
                write_socket(s,frame(MSG_WORLD_BEGIN,body));tick();
                check(g_state==ST_IDLE && !test_world_installed && !test_world_started && !g_world.begun,"foreign snapshot accepted");
            }
        });
        run("final Welcome cannot replace bootstrap world scope", [] {
            u16 port;Socket host{listener(port)};coop_join("127.0.0.1",port);
            Socket s{accept(host,NULL,NULL)};tick();g_world_scope={999,1,1};
            u8 body[30];welcome_body(body);write_socket(s,frame(MSG_WELCOME,{body,body+30}));tick();
            check(g_state==ST_IDLE && !test_body && test_server.pool.ReservedCount()==0,"different final world scope reserved ids");
        });
        run("protocol 7 refused before scope negotiation", [] {
            Socket s{connect_to(start_host())};tick();write_socket(s,frame(MSG_HELLO,{7,0}));tick();
            check(rd_u16(read_frame(s,MSG_REFUSE).data())==REFUSE_PROTOCOL,"old protocol accepted");
        });
        run("protocol 8 refused before identity table transfer", [] {
            Socket s{connect_to(start_host())};tick();write_socket(s,frame(MSG_HELLO,{8,0}));tick();
            check(rd_u16(read_frame(s,MSG_REFUSE).data())==REFUSE_PROTOCOL,"old scope-only protocol accepted");
        });
        run("incomplete identity bindings abort before WorldLoaded", [] {
            u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
            coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();
            read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
            g_peer.phase=PH_WAIT_WORLD;g_world_phase=W_LOADING;g_world_start_pending=false;
            g_pGameLevel=(void*)1;test_world_ready=true;test_world_started=true;test_bindings_ready=false;
            strcpy(g_level,test_level.c_str());tick();
            check(g_state==ST_IDLE && !test_world_started && test_server.pool.ReservedCount()==0,"bad table admitted to world");
        });
        run("initial scalar restore failure aborts before WorldLoaded", [] {
            u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
            coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();
            read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
            g_peer.phase=PH_WAIT_WORLD;g_world_phase=W_LOADING;g_world_start_pending=false;
            g_pGameLevel=(void*)1;test_world_ready=true;test_world_started=true;test_scalars_ok=false;
            strcpy(g_level,test_level.c_str());tick();
            check(g_state==ST_IDLE && !test_world_started && test_server.pool.ReservedCount()==0,"failed scalar restore admitted to world");
        });
        run("initial pose restore failure aborts before WorldLoaded", [] {
            u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
            coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();
            read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
            g_peer.phase=PH_WAIT_WORLD;g_world_phase=W_LOADING;g_world_start_pending=false;
            g_pGameLevel=(void*)1;test_world_ready=true;test_world_started=true;test_poses_ok=false;
            strcpy(g_level,test_level.c_str());tick();
            check(g_state==ST_IDLE && !test_world_started && test_server.pool.ReservedCount()==0,"failed pose restore admitted to world");
        });
        run("third snapshot component is mandatory and CRC checked", [] {
            coop_world_wire::Pair source,target;coop_world_snapshot(source);u8 manifest[96];size_t count=0;
            check(source.manifest(manifest,count) && target.begin(manifest,count),"triple manifest");
            for(unsigned i=0;i<2;++i) {
                std::vector<u8> chunk(5+source.files[i].size());chunk[0]=u8(i);
                std::copy(source.files[i].begin(),source.files[i].end(),chunk.begin()+5);
                check(target.append(chunk.data(),chunk.size()),"save component");
            }
            check(!target.finish(0),"missing identity table admitted");
            std::vector<u8> chunk(5+source.files[2].size());chunk[0]=2;
            std::copy(source.files[2].begin(),source.files[2].end(),chunk.begin()+5);chunk.back()^=1;
            check(!target.append(chunk.data(),chunk.size()) && !target.finish(0),"corrupt table admitted");
            coop_world_wire::write32(manifest+16,coop_world_wire::identity_limit+1);
            coop_world_wire::Pair oversized;check(!oversized.begin(manifest,count),"unbounded table accepted");
        });
        run("world gate refusal aborts bootstrap immediately", [] {
            reset();g_pGameLevel=nullptr;
            u16 port; Socket host{listener(port)};
            coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();
            g_peer.phase=PH_WAIT_WORLD;g_state=ST_LOADING_WORLD;
            g_world_phase=W_LOADING;g_world_start_pending=true;
            g_world_started=GetTickCount();g_boot_received=GetTickCount();test_world_start_ok=false;
            tick();
            check(g_state==ST_IDLE && !test_world_started && !g_world_start_pending,"refused gate left bootstrap pending");
        });
        run("protocol 9 refused before online manifest negotiation", [] {
            Socket s{connect_to(start_host())};tick();write_socket(s,frame(MSG_HELLO,{9,0}));tick();
            check(rd_u16(read_frame(s,MSG_REFUSE).data())==REFUSE_PROTOCOL,"old identity-only protocol accepted");
        });
        run("protocol 10 refused before bundle transfer", [] {
            Socket s{connect_to(start_host())};tick();write_socket(s,frame(MSG_HELLO,{10,0}));tick();
            check(rd_u16(read_frame(s,MSG_REFUSE).data())==REFUSE_PROTOCOL,"old bundleless protocol accepted");
        });
        run("bundle faults never install or start world", [] {
            for(unsigned mode=0;mode<6;++mode) {
                reset();u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
                coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();
                read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
                g_world_scope={123,1,1};g_peer.phase=PH_WAIT_WORLD;g_world_phase=W_RECEIVING;
                coop_world_wire::Pair source;coop_world_snapshot(source);
                std::array<uint8_t,coop_world_wire::SnapshotBundleManifest::wire_bytes> manifest;std::vector<u8> baseline;
                check(coop_world_export_bundle(source,g_world_scope,manifest,baseline),"fixture");
                write_socket(s,frame(MSG_WORLD_BEGIN,{manifest.begin(),manifest.end()}));tick();
                if(mode==0){write_socket(s,frame(MSG_WORLD_END));tick();}
                else {
                    for(unsigned i=0;i<coop_world_wire::file_count;++i) {
                        std::vector<u8> chunk(5+source.files[i].size());chunk[0]=u8(i);
                        std::copy(source.files[i].begin(),source.files[i].end(),chunk.begin()+5);
                        write_socket(s,frame(MSG_WORLD_CHUNK,chunk));tick();
                    }
                    std::vector<u8> csb(5+baseline.size());csb[0]=3;std::copy(baseline.begin(),baseline.end(),csb.begin()+5);
                    if(mode==1)csb.back()^=1;
                    if(mode==2)coop_world_wire::write32(csb.data()+1,1);
                    if(mode==3)csb[0]=2;
                    if(mode==4)csb.pop_back();
                    if(mode==5){write_socket(s,frame(MSG_LEAVE));tick();}
                    else {write_socket(s,frame(MSG_WORLD_CHUNK,csb));tick();if(g_peer.sock!=INVALID_SOCKET){write_socket(s,frame(MSG_WORLD_END));tick();}}
                }
                check(g_state==ST_IDLE && !test_world_installed && !test_world_started && !g_bundle.begun && g_bundle.baseline.empty(),"bad bundle installed or retained");
            }
        });
        run("protocol 14 refused before death support", [] {
            Socket s{connect_to(start_host())};tick();write_socket(s,frame(MSG_HELLO,{14,0}));tick();
            check(rd_u16(read_frame(s,MSG_REFUSE).data())==REFUSE_PROTOCOL,"protocol14 accepted");
        });
        run("journal receive faults abort loaded client before character", [] {
            for(unsigned fault=1;fault<=5;++fault) {
                reset();u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
                coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
                g_world_scope={123,1,1};g_peer.phase=PH_WAIT_WORLD;g_world_phase=W_WAIT_CONFIRM;g_character_valid=true;
                g_pGameLevel=(void*)1;test_world_started=true;test_alive=true;g_world_started=g_boot_received=GetTickCount();
                coop_world_wire::Pair pair;coop_world_snapshot(pair);std::array<u8,coop_world_wire::SnapshotBundleManifest::wire_bytes> manifest;std::vector<u8> baseline;
                check(coop_world_export_bundle(pair,g_world_scope,manifest,baseline) && g_bundle.manifest.decode(manifest.data(),manifest.size()),"fixture bundle");g_bundle.complete=true;coop_world::SelectedBaseline loaded;check(coop_world::decode_selected_baseline(baseline.data(),baseline.size(),loaded)&&g_window_replay.begin(loaded,{}),"replay fixture");g_window_active=true;
                send_client_tail(s,{g_world_scope,1,0},fault);
                check(g_state==ST_IDLE && !test_world_started && !test_body && !g_tail_receiver.complete() && g_tail_receiver.received()==0 && g_tail_range.records.empty(),"bad tail admitted");
            }
        });
        run("wrong tail receipt cannot confirm world", [] {
            Socket s{connect_to(start_host())};tick();g_peer.phase=PH_WAIT_WORLD;g_world_phase=W_TAIL_WAIT_APPLIED;g_character_valid=true;
            g_tail_checkpoint={g_world_scope,1,0};g_tail_head=7;test_tail_active=true;g_window_active=true;
            auto receipt=checkpoint_body(g_tail_checkpoint);receipt.resize(48);coop_world_wire::put(receipt.data()+40,8,8);
            write_socket(s,frame(MSG_TAIL_APPLIED,receipt));tick();check(g_state==ST_HOSTING && g_peer.sock==INVALID_SOCKET && !test_tail_active,"wrong receipt confirmed");
        });
        run("failed runtime tail unloads without ACK", [] {
            u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
            coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
            g_world_scope={123,1,1};g_peer.phase=PH_WAIT_WORLD;g_world_phase=W_WAIT_CONFIRM;g_character_valid=true;
            g_pGameLevel=(void*)1;test_world_started=true;test_alive=true;g_world_started=g_boot_received=GetTickCount();
            coop_world_wire::Pair pair;coop_world_snapshot(pair);std::array<u8,coop_world_wire::SnapshotBundleManifest::wire_bytes> manifest;std::vector<u8> baseline;
            check(coop_world_export_bundle(pair,g_world_scope,manifest,baseline) && g_bundle.manifest.decode(manifest.data(),manifest.size()),"fixture bundle");g_bundle.complete=true;coop_world::SelectedBaseline loaded;check(coop_world::decode_selected_baseline(baseline.data(),baseline.size(),loaded)&&g_window_replay.begin(loaded,{}),"replay fixture");g_window_active=true;
            test_tail_apply_ok=false;send_client_tail(s,{g_world_scope,1,0},6);
            check(test_tail_applies==1 && g_state==ST_IDLE && !test_world_started && !test_body && g_tail_range.records.empty(),"failed apply admitted world");
            std::vector<u8> pending;char data[128];int received=0;
            while((received=recv(s,data,sizeof(data),0))>0)pending.insert(pending.end(),data,data+received);
            check(received==0 || WSAGetLastError()==WSAECONNRESET,"failed apply kept connection");
            check(pending.size()%4==0,"partial response after failure");
            for(size_t n=0;n<pending.size();n+=4)check(rd_u16(pending.data()+n)==0 && rd_u16(pending.data()+n+2)==MSG_BOOT_HEARTBEAT,"failed apply sent ACK");
        });
        run("receipt or rejected applied ACK cannot confirm world", [] {
            for(unsigned mode=0;mode<2;++mode) {
                reset();Socket s{connect_to(start_host())};tick();g_peer.phase=PH_WAIT_WORLD;g_world_phase=W_TAIL_WAIT_APPLIED;g_character_valid=true;
                g_tail_checkpoint={g_world_scope,1,0};g_tail_head=7;test_tail_active=true;g_window_active=true;
                auto receipt=checkpoint_body(g_tail_checkpoint);receipt.resize(48);coop_world_wire::put(receipt.data()+40,7,8);
                test_tail_ack_ok=false;write_socket(s,frame(mode?MSG_TAIL_APPLIED:u16(28),receipt));tick();
                check(g_state==ST_HOSTING && g_peer.sock==INVALID_SOCKET && !test_tail_active,"unapplied range confirmed");
            }
        });
        run("failed sent cursor aborts tail before confirmation", [] {
            Socket s{connect_to(start_host())};tick();g_peer.phase=PH_WAIT_WORLD;g_world_phase=W_TAIL_SENDING;g_character_valid=true;
            test_tail_sent_ok=false;test_tail_active=true;g_window_active=true;g_window_started=GetTickCount();tick();
            check(g_state==ST_HOSTING && g_peer.sock==INVALID_SOCKET && !test_tail_active,"failed sent accepted");
        });
        run("live host sends successive windows and keeps cursor", [] {
            Socket s{connect_to(start_host())};handshake(s);test_tail_active=true;g_window_active=true;
            g_tail_checkpoint={g_world_scope,1,0};g_world_phase=W_LOADED;test_window_changes=true;test_clock_offset+=100;tick();
            receive_host_tail(s,g_tail_checkpoint,true);check(test_window_after==1 && test_tail_active && g_peer.phase==PH_LIVE,"first live ACK");coop_status();check(logged("window active=1 applied=1"),"host applied status");
            test_window_changes=true;test_clock_offset+=100;tick();receive_host_tail(s,g_tail_checkpoint,true);
            check(test_window_after==2 && test_tail_active && g_world_phase==W_LOADED,"second live ACK");
            write_socket(s,frame(MSG_LEAVE));tick();check(!test_tail_active&&!g_window_active,"live disconnect leaked cursor");
        });
        run("live client accumulates windows and rejects duplicate before writer", [] {
            u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
            coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
            g_pGameLevel=(void*)1;test_alive=true;test_world_started=true;g_world_scope={123,1,1};g_peer.phase=PH_LIVE;g_state=ST_INMAP;
            g_world_phase=W_LOADED;g_window_active=true;
            coop_world::SelectedBaseline baseline;baseline.checkpoint={g_world_scope,1,0};coop_world::SelectedState kit;
            kit.life=42;kit.section=2;kit.uses=kit.max_uses=3;kit.condition=1;kit.pose[0]=kit.pose[4]=kit.pose[8]=1;baseline.rows={kit};check(g_window_replay.begin(baseline,test_catalog(baseline)),"live baseline");
            coop_world_wire::JournalWindow window{baseline.checkpoint,0,1,{{1,coop_world::JournalKind::State,42,0,{1,1,2}}}};
            send_live_window(s,window);auto ack=read_frame(s,MSG_TAIL_APPLIED);check(ack.size()==48&&coop_world_wire::get(ack.data()+40,8)==1,"live ACK1");
            std::vector<u8> condition{1,4,0,0,0,0};float value=.5f;memcpy(condition.data()+2,&value,4);
            window.after=1;window.head=2;window.records={{2,coop_world::JournalKind::State,42,0,condition}};
            send_live_window(s,window);ack=read_frame(s,MSG_TAIL_APPLIED);
            check(coop_world_wire::get(ack.data()+32,8)==1&&coop_world_wire::get(ack.data()+40,8)==2&&test_tail_applies==2,"live ACK2");
            check(g_window_replay.state().rows[0].uses==2&&g_window_replay.state().rows[0].condition==.5f,"reset to old baseline");
            // Stale BEGIN alone must fail before any repeated write.
            std::vector<u8> old(24);coop_world_wire::put(old.data(),1,8);coop_world_wire::put(old.data()+8,2,8);
            write_socket(s,frame(MSG_TAIL_BEGIN,old));tick();check(test_tail_applies==2&&g_state==ST_IDLE&&!test_world_started&&!g_window_replay.active(),"duplicate live window admitted");
        });
        run("live window ACK wait and backpressure have deadlines", [] {
            for(unsigned blocked=0;blocked<2;++blocked) {
                reset();Socket s{connect_to(start_host())};handshake(s);test_tail_active=true;g_window_active=true;
                g_tail_checkpoint={g_world_scope,1,0};g_world_phase=W_LOADED;test_window_changes=true;test_clock_offset+=100;test_block_send=blocked!=0;tick();
                check(g_world_phase==(blocked?W_TAIL_SENDING:W_TAIL_WAIT_APPLIED),"live pending phase");
                test_clock_offset+=30001;tick();check(g_state==ST_HOSTING&&g_peer.sock==INVALID_SOCKET&&!test_tail_active&&!g_window_active,"live wait not bounded");
            }
        });
        run("live death is applied once before ACK and duplicate identity has no second transition", [] {
            u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
            coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
            g_pGameLevel=(void*)1;test_alive=true;test_world_started=true;g_world_scope={123,1,1};g_peer.phase=PH_LIVE;g_state=ST_INMAP;g_world_phase=W_LOADED;g_window_active=true;
            coop_world::SelectedBaseline baseline;baseline.checkpoint={g_world_scope,1,0};coop_world::SelectedState dog;
            dog.life=42;dog.section=1;dog.health=1;dog.pose[0]=dog.pose[4]=dog.pose[8]=1;baseline.rows={dog};check(g_window_replay.begin(baseline,test_catalog(baseline)),"death baseline");
            std::vector<u8> death(18);death[0]=1;death[1]=5;coop_world::selected_put_float(death.data()+2,-1);coop_world_wire::write32(death.data()+6,50);coop_world_wire::put(death.data()+10,60,8);
            coop_world_wire::JournalWindow window{baseline.checkpoint,0,1,{{1,coop_world::JournalKind::State,42,0,death}}};
            send_live_window(s,window);auto ack=read_frame(s,MSG_TAIL_APPLIED);
            check(coop_world_wire::get(ack.data()+40,8)==1&&test_tail_deaths==1&&g_window_replay.state().rows[0].dead,"death ACK before application");
            window.after=1;window.head=2;window.records[0].sequence=2;send_live_window(s,window);ack=read_frame(s,MSG_TAIL_APPLIED);
            check(coop_world_wire::get(ack.data()+40,8)==2&&test_tail_deaths==1&&test_tail_applies==2,"repeated corpse transition");
        });
        run("live full parent events apply before ACK and failed writer has no ACK", [] {
            for(bool writer_ok:{true,false}) {
                reset();u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
                coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
                g_pGameLevel=(void*)1;test_alive=true;test_world_started=true;g_world_scope={123,1,1};g_peer.phase=PH_LIVE;g_state=ST_INMAP;g_world_phase=W_LOADED;g_window_active=true;
                coop_world::SelectedBaseline baseline;baseline.checkpoint={g_world_scope,1,0};coop_world::SelectedState kit;
                kit.life=42;kit.section=2;kit.uses=kit.max_uses=3;kit.condition=1;kit.pose[0]=kit.pose[4]=kit.pose[8]=1;baseline.rows={kit};check(g_window_replay.begin(baseline,test_catalog(baseline)),"parent baseline");
                coop_world::ParentEvent parent;parent.state=kit;parent.state.parent_life=90;parent.state.pose={};std::vector<u8> bytes;
                check(coop_world::encode_parent_event(parent,bytes),"parent codec");
                coop_world_wire::JournalWindow window{baseline.checkpoint,0,1,{{1,coop_world::JournalKind::Parent,42,90,bytes}}};
                test_tail_apply_ok=writer_ok;send_live_window(s,window);
                if(writer_ok) {
                    auto ack=read_frame(s,MSG_TAIL_APPLIED);
                    check(coop_world_wire::get(ack.data()+40,8)==1&&test_tail_parents==1&&g_window_replay.state().rows[0].parent_life==90,"parent ACK before application");
                    parent.previous=90;parent.state=kit;parent.state.pose[9]=20;check(coop_world::encode_parent_event(parent,bytes),"detach codec");
                    window.after=1;window.head=2;window.records={{2,coop_world::JournalKind::Parent,42,0,bytes}};send_live_window(s,window);ack=read_frame(s,MSG_TAIL_APPLIED);
                    check(coop_world_wire::get(ack.data()+40,8)==2&&test_tail_parents==2&&g_window_replay.state().rows[0].pose[9]==20,"detach not applied");
                } else {
                    check(g_state!=ST_INMAP&&test_tail_parents==1,"failed parent writer stayed live");
                    check(!g_window_active,"failed parent writer retained stream");
                }
            }
        });
        run("classified root deletion waits for runtime completion before ACK", [] {
            for(int outcome:{1,-1}) {
                reset();u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
                coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
                g_pGameLevel=(void*)1;test_alive=true;test_world_started=true;g_world_scope={123,1,1};g_peer.phase=PH_LIVE;g_state=ST_INMAP;g_world_phase=W_LOADED;g_window_active=true;
                coop_world::SelectedBaseline baseline;baseline.checkpoint={g_world_scope,1,0};coop_world::SelectedState kit;
                kit.life=42;kit.section=2;kit.uses=kit.max_uses=3;kit.condition=1;kit.pose[0]=kit.pose[4]=kit.pose[8]=1;baseline.rows={kit};
                check(g_window_replay.begin(baseline,test_catalog(baseline)),"removal baseline");
                coop_world_wire::JournalWindow window{baseline.checkpoint,0,1,{{1,coop_world::JournalKind::RegistryRemove,42,0,{1,2}}}};
                test_removal_status=0;send_live_window(s,window);
                check(g_window_replay.applying()&&g_window_replay.applied()==0&&test_tail_applies==1,"premature removal commit");
                u_long bytes=0;ioctlsocket(s,FIONREAD,&bytes);check(bytes==0,"ACK while engine cleanup pending");
                test_removal_status=outcome;tick();
                if(outcome==1){auto ack=read_frame(s,MSG_TAIL_APPLIED);check(coop_world_wire::get(ack.data()+40,8)==1&&g_window_replay.state().rows.empty(),"missing removal ACK");}
                else check(g_state!=ST_INMAP&&!g_window_replay.active(),"failed cleanup retained session");
            }
        });
        run("one applied ACK for attached birth, drop and deferred removal", [] {
            reset();u16 port;Socket host{listener(port)};
            g_pGameLevel=nullptr;test_alive=false;
            coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();
            read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
            g_pGameLevel=(void*)1;test_alive=true;test_world_started=true;g_world_scope={123,1,1};
            g_peer.phase=PH_LIVE;g_state=ST_INMAP;g_world_phase=W_LOADED;g_window_active=true;
            coop_world::SelectedBaseline baseline;baseline.checkpoint={g_world_scope,1,0};
            check(g_window_replay.begin(baseline,test_catalog(baseline)),"empty baseline with owner");
            coop_world::SelectedSpawnBundle kit;
            kit.descriptor.host_id=50;kit.descriptor.domain=coop_world::ObjectDomain::CommonItem;
            auto& item=kit.descriptor.state;item.life=42;item.section=2;item.parent_life=90;
            item.uses=item.max_uses=3;item.condition=1;kit.native={1,0};
            coop_world::ClassifiedReady ready;ready.domain=kit.descriptor.domain;ready.state=item;
            std::vector<u8> birth,drop;
            check(coop_world::encode_spawn_bundle(kit,ready.spawn_bundle)&&coop_world::encode_classified_ready(ready,birth),"new item codec");
            coop_world::ParentEvent event;event.previous=90;event.state=item;event.state.parent_life=0;
            event.state.pose[0]=event.state.pose[4]=event.state.pose[8]=1;
            check(coop_world::encode_parent_event(event,drop),"new item drop codec");
            using K=coop_world::JournalKind;
            coop_world_wire::JournalWindow window{baseline.checkpoint,0,4,{
                {1,K::RegistryAdd,42,0,{1,2}},{2,K::SelectedReady,42,0,birth},
                {3,K::Parent,42,0,drop},{4,K::RegistryRemove,42,0,{1,2}}}};
            test_removal_status=0;send_live_window(s,window);
            check(test_tail_applies==3&&test_tail_parents==1&&test_removal_waiting,"missing native phase");
            check(g_window_replay.applying()&&g_window_replay.applied()==0,"partial window published");
            u_long bytes=0;ioctlsocket(s,FIONREAD,&bytes);check(bytes==0,"phase ACK escaped");
            test_removal_status=1;tick();auto ack=read_frame(s,MSG_TAIL_APPLIED);
            check(coop_world_wire::get(ack.data()+32,8)==0&&coop_world_wire::get(ack.data()+40,8)==4,"wrong window ACK");
            check(!g_window_replay.applying()&&g_window_replay.applied()==4&&g_window_replay.state().rows.empty(),"final state not committed");
        });
        run("attached deletion validates previous owner and waits for destruction", [] {
            for(u32 expected_owner:{0u,90u}) {
                reset();u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
                coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();
                read_frame(s,MSG_HELLO);read_frame(s,MSG_MENU_JOIN);
                g_pGameLevel=(void*)1;test_alive=true;test_world_started=true;g_world_scope={123,1,1};
                g_peer.phase=PH_LIVE;g_state=ST_INMAP;g_world_phase=W_LOADED;g_window_active=true;
                coop_world::SelectedBaseline baseline;baseline.checkpoint={g_world_scope,1,0};
                coop_world::SelectedState kit;kit.life=42;kit.section=2;kit.parent_life=90;kit.uses=kit.max_uses=1;
                baseline.rows={kit};auto catalog=test_catalog(baseline);catalog.back().parent=90;
                check(g_window_replay.begin(baseline,catalog),"owned item baseline");
                coop_world_wire::JournalWindow window{baseline.checkpoint,0,1,{{1,coop_world::JournalKind::RegistryRemove,42,expected_owner,{1,2}}}};
                test_removal_status=0;send_live_window(s,window);
                if(!expected_owner) {
                    check(!g_window_replay.active()&&!test_tail_applies&&g_state!=ST_INMAP,"stale root removal touched inventory");
                    continue;
                }
                check(test_removal_waiting&&g_window_replay.applied()==0,"unverified removal committed");
                u_long bytes=0;ioctlsocket(s,FIONREAD,&bytes);check(!bytes,"premature attached removal ACK");
                test_removal_status=1;tick();auto ack=read_frame(s,MSG_TAIL_APPLIED);
                check(coop_world_wire::get(ack.data()+40,8)==1&&g_window_replay.state().rows.empty(),"missing confirmed removal");
            }
        });
        run("pickup claim bound to snapshot, duplicates retain original result and outbox survives a lost peer", [] {
            using namespace coop_pickup;
            Socket s{connect_to(start_host())}; handshake(s);
            g_window_active=g_character_valid=true; strcpy(g_peer_identity,"22222222222222222222222222222222");
            g_tail_checkpoint={g_world_scope,7,0}; g_pickup.have_pose=true;g_pickup.last_pose=GetTickCount();
            check(tick_pickup() && flush_peer(),"pickup mailbox startup");read_frame(s,MSG_PICKUP_RECOVER);
            Request request{g_world_scope,7,1,78};const auto buf=bytes(request);
            auto send_request=[&](){write_socket(s,frame(MSG_PICKUP_REQUEST,{buf.begin(),buf.end()}));tick();return read_frame(s,MSG_PICKUP_RESULT);};
            const auto first=send_request(); Result result;
            check(read(first.data(),first.size(),result) && result==test_mail && result.condition==.375f,"pickup receipt fields");
            check(first==send_request() && test_claims==1,"duplicate executed twice");
            auto wrong=request;wrong.snapshot++;auto invalid=bytes(wrong);
            check(!receive_pickup(MSG_PICKUP_REQUEST,invalid.data(),u16(invalid.size())),"stale snapshot admitted");
            auto conflict=request;conflict.life++;invalid=bytes(conflict);
            check(!receive_pickup(MSG_PICKUP_REQUEST,invalid.data(),u16(invalid.size())),"number reused for different life");
            reset_world();check(test_mail==result,"disconnect discarded grant");
            g_window_active=g_character_valid=true;g_tail_checkpoint={g_world_scope,8,0};
            check(tick_pickup() && flush_peer(),"queue recovery");check(read_frame(s,MSG_PICKUP_RECOVER)==first,"recovery changed grant");
            check(receive_pickup(MSG_PICKUP_ACK,buf.data(),u16(buf.size())) && !test_mail.request.valid(),"recovered ACK");
            check(receive_pickup(MSG_PICKUP_ACK,buf.data(),u16(buf.size())) && test_claims==1,"duplicate ACK");
        });
        run("equipment receipt preserves exact magazines and rejects unfunded contents", [] {
            using namespace coop_pickup;
            coop_world::EquipmentReceipt source;
            source.item.life=911;source.item.host_id=75;source.item.section="wpn_pm";source.item.visual="weapons/wpn_pm";
            source.item.upgrades={"up_a"};
            source.contents.life=911;source.contents.form=coop_world::InventoryForm::Weapon;
            source.contents.condition=.375f;source.contents.main.rounds={1,0,0};
            Result issued{{{99,1,1},12,4,911,55},Outcome::Granted,0,0,.375f,255};
            check(coop_world::encode_equipment(source,issued.equipment) && issued.valid(),"native funded gun");
            Result roundtrip;
            check(unpack(pack(issued).c_str(),roundtrip) && roundtrip==issued,"equipment receipt on disk");
            auto packet=bytes(issued);
            for(size_t i=0;i<packet.size();++i)check(!read(packet.data(),i,roundtrip),"truncated equipment accepted");
            Return moved;moved.action=issued.request;moved.action.number=5;moved.action.owner=0;moved.item=issued;
            Return decoded_return;ReturnPhase phase{};
            auto frame=bytes(moved,ReturnPhase::Withdrawn);
            check(read(frame.data(),frame.size(),decoded_return,phase) && phase==ReturnPhase::Withdrawn &&
                decoded_return==moved && moved.funded_by(issued),"equipment return lost native fields");
            auto current=source;
            current.contents.main.rounds={0,1};
            check(coop_world::encode_equipment(current,moved.item.equipment) && moved.funded_by(issued),"spent round");
            current.contents.main.rounds={1,1};
            check(coop_world::encode_equipment(current,moved.item.equipment) && !moved.funded_by(issued),"changed ammo type");
            current=source;current.item.section="wpn_bm16";
            check(coop_world::encode_equipment(current,moved.item.equipment) && !moved.funded_by(issued),"different gun");
            current=source;current.item.upgrades.clear();
            check(coop_world::encode_equipment(current,moved.item.equipment) && !moved.funded_by(issued),"changed upgrades");
            current=source;current.contents.condition=1;moved.item.condition=1;
            check(coop_world::encode_equipment(current,moved.item.equipment) && !moved.funded_by(issued),"unpaid repairs");
            moved.item.condition=issued.condition;
            source.has_magazines=true;source.bullets={3,{"ammo_upgrade","ammo_alt"}};
            source.contents.launcher=true;source.grenades={1,{"ammo_grenade"}};
            check(coop_world::encode_equipment(source,issued.equipment) && unpack(pack(issued).c_str(),roundtrip) &&
                roundtrip==issued,"native upgraded magazine persisted");
            current=source;current.contents.grenade_mode=true;current.contents.addons=2;
            std::swap(current.contents.main,current.contents.secondary);
            current.contents.main.rounds={0};current.contents.secondary.rounds={1,1,0,0};
            source.contents.addons=2;check(coop_world::encode_equipment(source,issued.equipment),"launcher receipt");
            check(coop_world::encode_equipment(current,moved.item.equipment) && moved.funded_by(issued,true),"mode swap and chamber");
            current.contents.secondary.rounds.push_back(0);
            check(!coop_world::encode_equipment(current,moved.item.equipment),"overfilled upgraded gun");
            current.contents.secondary.rounds.clear();current.contents.secondary.type=2;
            check(!coop_world::encode_equipment(current,moved.item.equipment),"empty invalid ammo selection");
            current=source;current.bullets.types[0]="other_ammo";
            check(coop_world::encode_equipment(current,moved.item.equipment) && !moved.funded_by(issued,true),"changed approved ammunition");
            current=source;current.bullets.capacity=200;
            check(coop_world::encode_equipment(current,moved.item.equipment) && !moved.funded_by(issued,true),"changed installed capacity");
            auto bad=issued;bad.uses=2;check(!bad.valid(),"mixed payload");
            bad=issued;bad.equipment.resize(coop_world::equipment_limit+1);check(!bad.valid(),"oversized payload");
        });
        run("pickup client verifies removal before one grant and decodes stored receipt exactly", [] {
            using namespace coop_pickup;
            u16 port;Socket host{listener(port)};g_pGameLevel=nullptr;test_alive=false;
            coop_join("127.0.0.1",port);Socket s{accept(host,NULL,NULL)};tick();
            read_frame(s,MSG_HELLO); read_frame(s,MSG_MENU_JOIN);
            g_pGameLevel=(void*)1;test_alive=true;g_peer.phase=PH_LIVE;g_state=ST_INMAP;
            g_window_active=g_character_valid=true;g_world_scope={123,1,1};
            strcpy(g_peer_identity,"22222222222222222222222222222222");
            Result result{{g_world_scope,7,1,78},Outcome::Granted,1,2,.375f},parsed;
            const auto packet=bytes(result);
            check(unpack(pack(result).c_str(),parsed) && result==parsed,"stored receipt lost scalar");
            for(size_t n=0;n<packet.size();++n)check(!read(packet.data(),n,parsed),"truncated pickup receipt");
            auto bad=packet;bad[37]=3;check(!read(bad.data(),bad.size(),parsed),"overfilled medkit");
            auto old_text=pack(result).substr(0,86);
            check(unpack(old_text.c_str(),parsed) && parsed==result,"protocol 26-36 pending item lost");
            old_text.erase(64,8);
            check(unpack(old_text.c_str(),parsed) && parsed==result,"protocol 25 pending item lost");
            auto army=result;army.variant=1;
            check(unpack(pack(army).c_str(),parsed) && parsed==army && !(parsed==result),"medical section lost in receipt");
            Return swapped;swapped.action=result.request;swapped.item=army;
            check(!swapped.funded_by(result),"different medical section used as funding");
            for(unsigned i=0;coop_world::consumable_section(i);++i) {
                army.variant=uint8_t(i);
                check(coop_world::consumable_variant(coop_world::consumable_section(i))==i &&
                    unpack(pack(army).c_str(),parsed) && parsed==army,"consumable receipt changed section");
            }
            army.variant=255;check(!army.valid() && !unpack(pack(army).c_str(),parsed),"unknown consumable section accepted");
            auto corpse=result;corpse.request.owner=77;
            check(unpack(pack(corpse).c_str(),parsed) && parsed==corpse && !(parsed==result),"corpse receipt lost previous owner");
            check(receive_pickup(MSG_PICKUP_RECOVER,packet.data(),u16(packet.size())),"recovery refused");
            check(tick_pickup() && test_grants==1 && flush_peer(),"recovery grant");read_frame(s,MSG_PICKUP_ACK);
            // Exercise the same delivery wait as a current-snapshot response.
            g_pickup.delivery=result;g_pickup.requested=result.request;g_pickup.started=GetTickCount();
            check(tick_pickup() && test_grants==1,"world removal not confirmed");
            test_retired=true;check(tick_pickup() && test_grants==2 && flush_peer(),"missing current grant");
            read_frame(s,MSG_PICKUP_ACK);
            check(tick_pickup() && test_grants==2,"double grant");
        });
        run("ordinary joins require the menu and host bootstrap; diagnostic switch must be explicit", [] {
            Core.Params="-dbg -coop_loaded_join_extra";
            coop_join("127.0.0.1",1);
            check(g_state==ST_IDLE && logged("requires the main menu") && g_peer.sock==INVALID_SOCKET,"loaded singleplayer admitted");
            Socket s{connect_to(start_host())};tick();
            write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));write_socket(s,frame(MSG_JOIN,join_body(test_level)));tick();
            const auto refusal=read_frame(s,MSG_REFUSE);
            check(rd_u16(refusal.data())==REFUSE_LEVEL && !test_body,"host admitted an unrelated local world");
            Core.Params="-dbg -coop_loaded_join -nointro";
            check(loaded_join_diagnostic(),"explicit diagnostic switch");
        });
        run("peer shot has a host cartridge, a single native projectile and a scoped decision", [] {
            using namespace coop_shot;
            uint32_t stamp=0;
            check(cadence(1070,1000,75,stamp) && stamp==1075 && !cadence(1070,stamp,75,stamp),"jitter accepts once");
            check(cadence(1145,1075,75,stamp) && stamp==1150,"no accumulating early-fire credit");
            check(cadence(22,0xffffffcbu,75,stamp) && stamp==22,"wrapping cadence clock");
            Socket s{connect_to(start_host())}; tick();
            g_peer.phase=PH_LIVE;g_window_active=g_character_valid=true;
            g_tail_checkpoint={g_world_scope,15,0};strcpy(g_peer_identity,"22222222222222222222222222222222");
            g_pickup.have_pose=true;g_pickup.last_pose=GetTickCount();g_character.x=0;
            Input shot{g_world_scope,15,1,{0,1.6f,0},{0,0,1}};
            auto send=[&](){auto data=encode(shot);return receive(MSG_SHOT,data.data(),u16(data.size()));};
            check(send() && test_bullets==1 && g_shots.rounds.at("fixture_ammo")==1,"native launch");
            check(send() && test_bullets==1 && g_shots.rounds.at("fixture_ammo")==1,"duplicate launched twice");
            shot.origin[0]=.5f;check(!send(),"changed duplicate accepted");shot.origin[0]=0;
            shot.number=2;check(send() && test_bullets==1,"cadence");
            g_shots.last_fire-=300;shot.number=3;shot.origin[0]=8;check(send() && test_bullets==1,"distant muzzle");
            shot.origin[0]=0;shot.snapshot++;shot.number=4;check(!send(),"stale snapshot");shot.snapshot--;
            shot.direction[1]=8;check(!send(),"invalid direction");shot.direction[1]=0;
            g_remote_dead=true;check(send() && test_bullets==1,"dead shooter");g_remote_dead=false;
            shot.number=5;shot.weapon_slot=1;
            check(send() && test_bullets==2 && !g_shots.rounds.at("fixture_ammo"),"second weapon uses same reserve");
            shot.number=6;g_shots.last_fire-=300;check(send() && test_bullets==2,"empty reserve");
            for (unsigned n=7;n<74;++n) {
                g_pickup.outgoing.clear();
                shot.number=n;check(send(),"retire old decisions");
            }
            g_pickup.outgoing.clear();shot.number=1;shot.weapon_slot=0;
            check(send() && g_pickup.outgoing.back().second.back()==1 && test_bullets==2,"lost original funded decision");
            shot.number=2;check(send() && !g_pickup.outgoing.back().second.back(),"lost original refusal");
            shot.number=74;shot.weapon_slot=127;check(send() && test_bullets==2,"unissued weapon");
            shot.number=75;shot.weapon_slot=2;shot.ammo_type=4;check(send() && test_bullets==2,"unissued ammo");
            shot.number=76;shot.ammo_type=0;
            check(send() && test_bullets==11 && g_shots.rounds.at("fixture_shell")==1,"one shell funds nine projectiles");
            check(send() && test_bullets==11 && g_shots.rounds.at("fixture_shell")==1,"duplicate shell");
            check(kit_item("a,b,c",2)=="c" && kit_item("a,b,c",3).empty(),"kit section by slot");
            impact(1,5,2,.4f);check(logged("coop shot contact number=1 life=44"),"contact identity");
            removed(1);check(!g_peer_bullets.count(1),"retired projectile");
            reset_world();check(g_shots.next==1 && impact(2,5,2,.4f)!=nullptr,"leaving cancelled an airborne shot");
            check(!impact(2,5,2,.4f),"one projectile damaged the same life twice");
            become_idle();check(g_peer_bullets.empty(),"projectile survived its world");
        });
        run("earned gun and cartridges share a finite host balance across firing and returns", [] {
            using namespace coop_shot;
            using namespace coop_pickup;
            Socket s{connect_to(start_host())};tick();
            g_peer.phase=PH_LIVE;g_window_active=g_character_valid=true;
            g_tail_checkpoint={g_world_scope,14,0};strcpy(g_peer_identity,"33333333333333333333333333333333");
            g_pickup.have_pose=true;g_pickup.last_pose=GetTickCount();
            coop_world::EquipmentReceipt gun;
            gun.item.life=91;gun.item.host_id=88;gun.item.section="wpn_mp5";gun.item.visual="weapons/mp5";
            gun.contents.life=91;gun.contents.form=coop_world::InventoryForm::Weapon;gun.contents.main.rounds={0};
            gun.contents.condition=.5f;
            gun.has_magazines=true;gun.bullets={30,{"fixture_earned_ammo"}};
            Result receipt{{g_world_scope,14,1,91,0},Outcome::Granted,0,0,.5f,255};
            check(coop_world::encode_equipment(gun,receipt.equipment) && receipt.valid(),"valid funded weapon");
            Input shot{g_world_scope,14,1,{0,1.5f,0},{0,0,1},255,0};
            shot.weapon_receipt=bytes(receipt.request);
            auto fire=[&](){const auto wire=encode(shot);return coop_shot::receive(MSG_SHOT,wire.data(),u16(wire.size()));};
            const auto baseline=test_bullets;
            check(fire() && test_bullets==baseline,"unowned gun refused");
            g_returns.issued.emplace(shot.weapon_receipt,receipt);
            check(account_delivery(receipt,true),"count loaded cartridge");
            ++shot.number;check(fire() && test_bullets==baseline+1,"issued gun spends one cartridge");
            check(fire() && test_bullets==baseline+1 && !can_return(receipt),"duplicate shot or spent balance restored");
            ++shot.number;g_shots.last_fire-=300;check(fire() && test_bullets==baseline+1,"empty gun");
            auto box=gun;box.item.section="fixture_earned_ammo";box.item.life=box.contents.life=92;
            box.has_magazines=false;box.bullets={};box.contents.form=coop_world::InventoryForm::AmmoBox;box.contents.main={};box.contents.quantity=2;box.contents.capacity=10;
            Result reserve=receipt;reserve.request.life=92;reserve.request.number=2;
            check(coop_world::encode_equipment(box,reserve.equipment) && account_delivery(reserve,true),"issued cartridge box");
            gun.contents.main.rounds={0,0};Result reloaded=receipt;
            check(coop_world::encode_equipment(gun,reloaded.equipment) && can_return(reloaded),"earned rounds moved between native items");
            ++shot.number;check(fire() && test_bullets==baseline+2 && !can_return(reloaded),"cannot return the fired round");
            gun.contents.main.rounds.pop_back();check(coop_world::encode_equipment(gun,reloaded.equipment) &&
                account_delivery(reloaded,false) && !can_return(reserve),"return consumes the remaining balance");
            g_returns.issued.clear();++shot.number;g_shots.last_fire-=300;
            check(fire() && test_bullets==baseline+2,"returned gun unavailable");
        });
        run("earned medkit return reserves one recoverable grant and publishes it once", [] {
            using namespace coop_pickup;
            using P=ReturnPhase;
            Socket s{connect_to(start_host())};handshake(s);
            g_window_active=g_character_valid=g_pickup.ready=g_pickup.have_pose=true;
            g_pickup.last_pose=GetTickCount();g_tail_checkpoint={g_world_scope,7,0};
            strcpy(g_peer_identity,"22222222222222222222222222222222");
            Result issued{{g_world_scope,6,14,78,69},Outcome::Granted,2,2,.7f};
            Return request{{g_world_scope,7,1,78,0},issued};
            request.item.uses=1;request.item.condition=.375f;
            auto send=[&](P phase) {auto data=bytes(request,phase);return receive_return(data.data(),u16(data.size()));};
            auto last=[&](){return P(g_pickup.outgoing.back().second.front());};
            check(send(P::Intent) && last()==P::Denied,"unfunded return admitted");
            g_returns.issued[bytes(issued.request)]=issued;
            g_pickup.acknowledged.insert(bytes(issued.request));
            request.action.number++;request.item.condition=.9f;
            check(send(P::Intent) && last()==P::Denied,"minted condition");
            request.item.condition=.375f;request.action.number++;
            check(send(P::Intent) && last()==P::Reserved && test_mail==request.reservation(),"missing recovery before withdrawal");
            check(send(P::Intent) && last()==P::Reserved,"duplicate reserve");
            check(send(P::Cancel) && last()==P::Cancelled && !test_mail.request.valid(),"cancel lost personal ownership");
            request.action.number++;
            check(send(P::Intent) && send(P::Withdrawn) && last()==P::Committed && test_drops==1 &&
                !test_mail.request.valid(),"world commit");
            check(send(P::Withdrawn) && send(P::Intent) && last()==P::Committed && test_drops==1,"return replayed");
            request.action.number++;
            check(send(P::Intent) && last()==P::Denied,"same receipt spent by another request");
            request.action.snapshot++;
            check(!send(P::Intent),"other snapshot spent receipt");
            request.action.snapshot--;request.action.owner=91;request.action.number++;
            g_returns.issued[bytes(issued.request)]=issued;
            check(send(P::Intent) && last()==P::Reserved,"corpse destination refused");
            test_site_valid=false;
            check(send(P::Withdrawn) && last()==P::Refunded && test_drops==1 &&
                g_pickup.delivery==request.reservation() && test_mail==g_pickup.delivery,"lost refund after corpse changed");
            auto old_ack=bytes(issued.request);
            check(receive_pickup(MSG_PICKUP_ACK,old_ack.data(),u16(old_ack.size())),"lost previously acknowledged receipt");
            check(test_mail==request.reservation(),"old ACK erased refund");
            const auto ack=bytes(test_mail.request);
            check(receive_pickup(MSG_PICKUP_ACK,ack.data(),u16(ack.size())) && !test_mail.request.valid(),"refund ACK");
            test_site_valid=true;
        });
        run("stalker presentation frames preserve lives, parts and motion identity", [] {
            coop_stalker_view::Frame frame;frame.scope={123,1,1};frame.snapshot=4;
            coop_stalker_view::Row row;row.life=30;row.model=99;row.root={1,2,3,-3.1f};
            row.parts[2]={128,1,65534,32767,1.25f};frame.rows={row};
            std::vector<u8> bytes;check(coop_stalker_view::encode(frame,bytes),"encode");
            coop_stalker_view::Frame out;
            for(size_t size=0;size<bytes.size();++size)
                check(!coop_stalker_view::decode(bytes.data(),size,out) && out.rows.empty(),"truncated view");
            check(coop_stalker_view::decode(bytes.data(),bytes.size(),out) && out.scope==frame.scope &&
                out.snapshot==4 && out.rows[0].parts[2].signature==128 && out.rows[0].parts[2].speed==1.25f &&
                out.rows[0].parts[1].signature==0 && out.rows[0].root==row.root,"view did not round trip");
            auto bad=bytes;bad[coop_stalker_view::header_bytes+28]=16;
            check(!coop_stalker_view::decode(bad.data(),bad.size(),out),"unknown partition");
            bad=bytes;std::fill(bad.end()-4,bad.end(),u8(255));
            check(!coop_stalker_view::decode(bad.data(),bad.size(),out),"invalid playback speed");
            bytes.push_back(0);check(!coop_stalker_view::decode(bytes.data(),bytes.size(),out),"trailing data");
            frame.rows.push_back(row);check(!coop_stalker_view::encode(frame,bytes),"duplicate life");
            frame.rows.resize(coop_stalker_view::max_rows+1);
            check(!coop_stalker_view::encode(frame,bytes),"unbounded view batch");
        });
        run("map trigger during returning character placement preserves bootstrap", []{
            g_menu_client=true;g_bundle.complete=true;g_state=ST_AWAIT_CHARACTER;g_world_phase=W_APPLY_CHARACTER;
            check(coop_level_change_locked() && coop_reject_level_change() && g_state==ST_AWAIT_CHARACTER && g_world_phase==W_APPLY_CHARACTER,
                "map trigger tore down the host world");
        });
        run("harvest bounds and exact inventory receipt", []{
            using namespace coop_harvest;
            Frame f;f.op=Op::Grant;f.scope={123,1,1};f.snapshot=77;f.number=1;f.life=22;
            f.knife=1;f.condition=9900;f.data="mutant_part_dog_tail=54,mutant_part_dog_tail=85";
            std::vector<u8> encoded;check(encode(f,encoded),"grant");
            Frame out; check(decode(encoded.data(),encoded.size(),out) && pack(f)==pack(out),"round trip");
            for(unsigned n=0;n<header_size;++n)check(!decode(encoded.data(),n,out),"short frame");
            for(const char* bad:{"x=100,","x=101","x=1,y=2","x=0","x=01","X=2","x=-1","x=1,x=2,x=3"}) {
                f.data=bad;check(!encode(f,encoded),"malformed grant");
            }
            f.op=Op::Offer;f.knife=f.condition=0;f.data="a=64,b=64";check(encode(f,encoded),"bounded offer");
            for(const char* bad:{"x=1,x=2","z=1,a=1","x=129","a=100,b=100","a=1,"}) {
                f.data=bad;check(!encode(f,encoded),"malformed stock");
            }
        });
        run("harvest repeated take, confirmed delivery and lost result recovery", []{
            using namespace coop_harvest;
            test_delivery.clear();test_credits=test_debits=0;
            g_session_host=true;g_peer.phase=PH_LIVE;g_world_scope={555,1,1};g_tail_checkpoint={g_world_scope,7,0};
            g_character_valid=g_window_active=g_pickup.have_pose=g_harvest.ready=true;
            g_pickup.last_pose=GetTickCount();strcpy_s(g_peer_identity,"11111111111111111111111111111111");
            Frame f;f.op=Op::Take;f.scope=g_world_scope;f.snapshot=7;f.number=1;f.life=222;f.knife=1;f.condition=10000;f.data="mutant_part_dog_tail";
            std::vector<u8> b;check(encode(f,b),"take");check(receive(b.data(),u32(b.size())) && receive(b.data(),u32(b.size())),"dedup");
            check(test_debits==1 && g_harvest.delivering && !test_delivery.empty(),"debit once");
            f.data="another_item";check(encode(f,b) && !receive(b.data(),u32(b.size())),"conflicting retry");
            g_harvest={};g_pickup.outgoing.clear();g_tail_checkpoint.snapshot_id=8;
            check(coop_harvest::tick() && g_harvest.delivering && g_pickup.outgoing.size()==1,"missing recovered delivery");
            auto recovery=g_pickup.outgoing.front().second;
            Frame recovered;check(decode(recovery.data(),recovery.size(),recovered) && recovered.op==Op::Recover && recovered.snapshot==8 &&
                !recovered.number && recovered.data=="mutant_part_dog_tail=67","recovered contents");
            recovered.op=Op::Receipt;check(encode(recovered,b) && receive(b.data(),u32(b.size())) &&
                receive(b.data(),u32(b.size())) && test_delivery.empty() && !g_harvest.delivering,"confirm once");
        });
        printf("DONE %u test groups\n", passed_groups); return 0;
    } catch(const std::exception& error) {
        fprintf(stderr,"FAIL %s\n",error.what());
        for(const auto& line:test_logs) fprintf(stderr,"%s\n",line.c_str());
        reset(); return 1;
    }
}
