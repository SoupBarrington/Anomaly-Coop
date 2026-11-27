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
    g_map = 1; g_map_owner = 1; xr_strcpy(g_level, test_level.c_str()); check(bind_ids(),"bind ids"); return port;
}
static std::vector<u8> appearance_body() {
    coop_wire::Appearance a; coop_capture_appearance(a); u8 data[1024];
    coop_wire::Writer w(data,sizeof(data)); w.appearance(a); return {data,data+w.size};
}
static std::vector<u8> pose_body() {
    coop_wire::Pose p; u8 data[512]; coop_wire::Writer w(data,sizeof(data)); w.pose(p); return {data,data+w.size};
}
static std::vector<u8> read_frame(SOCKET s,u16 type) {
    auto h=read_socket(s,4); check(rd_u16(h.data()+2)==type,"unexpected reply type");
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
    tick(); auto reply = read_socket(s, 18);
    check(rd_u16(reply.data() + 2) == MSG_WELCOME && rd_u16(reply.data() + 4) == 2, "Welcome");
    confirm(s,reply);
    check(g_state == ST_INMAP && g_other == 2, "host InMap");
}
static void reset() {
    test_block_send = false; test_send_limit = 0; coop_shutdown(); test_clock_offset = 0;
    test_server.pool.Clear(); Level().Server=&test_server;
    test_level = "l01_escape"; g_pGameLevel = (void*)1; test_logs.clear(); test_visual_valid=true; test_send_pose=false; test_pose_count=0; test_alive=true; test_frozen=false; test_freezes=0;
}
template<class F> static void run(const char* name, F test) {
    reset(); test(); printf("PASS %s\n", name); reset();
}
static void welcome_body(u8* body, u16 self = 2) {
    wr_u16(body, self); wr_u16(body+2, 1); wr_u16(body+4, 1); wr_u16(body+6, 1); wr_u16(body+8, COOP_PROTO);
    wr_u16(body+10,10); wr_u16(body+12,11);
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
            write_socket(s,data); tick(); auto reply=read_socket(s,18); confirm(s,reply); data.clear();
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
            write_socket(next,frame(MSG_JOIN,join_body(test_level))); tick(); auto r=read_socket(next,18); confirm(next,r);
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
                Socket s{accept(host,NULL,NULL)}; tick(); u8 body[14]; welcome_body(body,mode==2?0:2);
                write_socket(s,frame(MSG_WELCOME,std::vector<u8>(body,body+14))); tick();
                if(mode==2) check(g_state==ST_IDLE,"zero player id");
                else {
                    check(g_state==ST_JOINING && g_peer.phase==PH_WAIT_ID_READY,"client needs commit");
                    write_socket(s,frame(MSG_ID_READY,{10,0,11,0})); tick();
                    finish_replica(s,false);
                    check(g_state==ST_INMAP && g_player==2 && g_map_owner==1,"client InMap");
                    if(mode==1) write_socket(s,frame(MSG_WELCOME,std::vector<u8>(body,body+14)));
                    else { write_socket(s,frame(MSG_SESSION_CLOSE)); shutdown(s,SD_SEND); }
                    tick(); check(g_state==ST_IDLE,"client close/repeated welcome");
                }
            }
        });
        run("client handshake timeout and pre-InMap load", [] {
            u16 port; Socket host{listener(port)}; coop_join("127.0.0.1",port); Socket s{accept(host,NULL,NULL)}; tick();
            check(g_state==ST_JOINING,"joining"); test_clock_offset+=COOP_HANDSHAKE_MS; tick();
            check(g_state==ST_IDLE,"client timeout"); coop_join("127.0.0.1",port);
            check(!coop_reject_level_change() && g_state==ST_IDLE,"Joining transition");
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
            auto r=read_socket(s,18); check(rd_u16(r.data()+14)==5 && rd_u16(r.data()+16)==4,"occupied union"); confirm(s,r);
            write_socket(s,frame(MSG_LEAVE)); shutdown(s,SD_SEND); tick();
            check(test_server.pool.ReservedCount()==2,"host prematurely freed ids");
            Socket next{connect_to(port)}; tick(); write_socket(next,frame(MSG_HELLO,{COOP_PROTO,0}));
            write_socket(next,frame(MSG_JOIN,body)); tick(); auto r2=read_socket(next,18);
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
            u8 body[14]; welcome_body(body); write_socket(s,frame(MSG_WELCOME,std::vector<u8>(body,body+14))); tick();
            check(g_state!=ST_INMAP && g_peer.phase==PH_CLOSING && logged("refuse taken_id"),"collision admitted");
            shutdown(s,SD_SEND); tick(); check(g_state==ST_IDLE && test_server.pool.ReservedCount()==0,"partial reserve leaked");
            u8 bits[8192]; test_server.pool.Snapshot(bits,sizeof(bits));
            check((bits[1]&8)!=0 && (bits[1]&4)==0,"released local object instead of reserve");
        });
        run("missing and invalid IdReady never commits", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));
            write_socket(s,frame(MSG_JOIN,join_body(test_level))); tick(); read_socket(s,18);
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
            auto r=read_socket(s,18); check(rd_u16(r.data()+14)==65534 && rd_u16(r.data()+16)==65533,"last ids");
            confirm(s,r);
        });
        run("IdReady timeout holds host ids until Closed", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));
            write_socket(s,frame(MSG_JOIN,join_body(test_level))); tick(); read_socket(s,18);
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
            write_socket(s,frame(MSG_JOIN,join_body(test_level))); tick(); auto w=read_socket(s,18);
            write_socket(s,frame(MSG_ID_READY,{w.begin()+14,w.begin()+18})); tick(); read_frame(s,MSG_ID_READY); read_frame(s,MSG_APPEARANCE);
            test_visual_valid=false; write_socket(s,frame(MSG_APPEARANCE,appearance_body())); tick();
            check(rd_u16(read_frame(s,MSG_REFUSE).data())==REFUSE_VISUAL && !test_body,"visual refusal");
        });
        run("bad appearance and ready timeout never spawn", [] {
            for(int mode=0; mode<3; ++mode) {
                reset(); Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{COOP_PROTO,0}));
                write_socket(s,frame(MSG_JOIN,join_body(test_level))); tick(); auto w=read_socket(s,18);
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
            write_socket(next,frame(MSG_JOIN,join_body(test_level))); tick(); auto w=read_socket(next,18); confirm(next,w);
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
        puts("DONE 52 test groups"); return 0;
    } catch(const std::exception& error) {
        fprintf(stderr,"FAIL %s\n",error.what());
        for(const auto& line:test_logs) fprintf(stderr,"%s\n",line.c_str());
        reset(); return 1;
    }
}
