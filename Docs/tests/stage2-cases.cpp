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
    std::vector<u8> data(name.size() + 2); wr_u16(data.data(), (u16)name.size());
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
    g_map = 1; g_map_owner = 1; xr_strcpy(g_level, test_level.c_str()); return port;
}
static void handshake(SOCKET s) {
    write_socket(s, frame(MSG_HELLO, {1, 0})); write_socket(s, frame(MSG_JOIN, join_body(test_level)));
    tick(); auto reply = read_socket(s, 14);
    check(rd_u16(reply.data() + 2) == MSG_WELCOME && rd_u16(reply.data() + 4) == 2, "Welcome");
    check(g_state == ST_INMAP && g_other == 2, "host InMap");
}
static void reset() {
    test_block_send = false; test_send_limit = 0; coop_shutdown(); test_clock_offset = 0;
    test_level = "l01_escape"; g_pGameLevel = (void*)1; test_logs.clear();
}
template<class F> static void run(const char* name, F test) {
    reset(); test(); printf("PASS %s\n", name); reset();
}
static void welcome_body(u8* body, u16 self = 2) {
    wr_u16(body, self); wr_u16(body+2, 1); wr_u16(body+4, 1); wr_u16(body+6, 1); wr_u16(body+8, 1);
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
            auto hello = frame(MSG_HELLO, {1,0});
            for (u8 b : hello) { write_socket(s, {b}); tick(1); }
            auto data = frame(MSG_JOIN, join_body(test_level));
            auto pose = frame(MSG_POSE, {1,2,3});
            for (int i=0; i<1000; ++i) data.insert(data.end(), pose.begin(), pose.end());
            write_socket(s, data); tick(); read_socket(s,14);
            check(g_state == ST_INMAP && logged("ignores Pose"), "burst disconnected");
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
            Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{1,0}));
            write_socket(s,frame(MSG_JOIN,join_body("wrong"))); tick();
            auto r=read_socket(s,6); check(rd_u16(r.data()+4)==REFUSE_LEVEL,"level refusal");
        });
        run("embedded NUL and extra Join bytes", [] {
            for (int mode=0; mode<2; ++mode) {
                reset(); Socket s{connect_to(start_host())}; tick(); write_socket(s,frame(MSG_HELLO,{1,0}));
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
                reset(); Socket s{connect_to(start_host())}; tick(); auto data=frame(MSG_HELLO,{1,0}); data.resize(size);
                write_socket(s,data); shutdown(s,SD_SEND); tick();
                check(g_peer.sock==INVALID_SOCKET && logged("truncated frame"),"partial EOF retained");
            }
        });
        run("Leave before FIN and reconnect gets new player", [] {
            u16 port=start_host(); Socket s{connect_to(port)}; handshake(s);
            write_socket(s,frame(MSG_LEAVE)); shutdown(s,SD_SEND); tick();
            check(g_state==ST_HOSTING && !g_have_other,"leave cleanup");
            Socket next{connect_to(port)}; tick(); write_socket(next,frame(MSG_HELLO,{1,0}));
            write_socket(next,frame(MSG_JOIN,join_body(test_level))); tick(); auto r=read_socket(next,14);
            check(rd_u16(r.data()+4)==3,"player id reused");
        });
        run("unexpected live Hello closes peer", [] {
            Socket s{connect_to(start_host())}; handshake(s); write_socket(s,frame(MSG_HELLO,{1,0})); tick();
            check(g_state==ST_HOSTING && !g_have_other,"unexpected Hello");
        });
        run("oversized frame rejected from header", [] {
            Socket s{connect_to(start_host())}; tick(); write_socket(s,{1,1,1,0}); tick();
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
                Socket s{accept(host,NULL,NULL)}; tick(); u8 body[10]; welcome_body(body,mode==2?0:2);
                write_socket(s,frame(MSG_WELCOME,std::vector<u8>(body,body+10))); tick();
                if(mode==2) check(g_state==ST_IDLE,"zero player id");
                else {
                    check(g_state==ST_INMAP && g_player==2 && g_map_owner==1,"client InMap");
                    if(mode==1) write_socket(s,frame(MSG_WELCOME,std::vector<u8>(body,body+10)));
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
        puts("DONE 21 test groups"); return 0;
    } catch(const std::exception& error) {
        fprintf(stderr,"FAIL %s\n",error.what());
        for(const auto& line:test_logs) fprintf(stderr,"%s\n",line.c_str());
        reset(); return 1;
    }
}
