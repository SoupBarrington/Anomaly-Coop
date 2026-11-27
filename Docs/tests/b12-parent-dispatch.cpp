#include "coop_world_lifecycle.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <initializer_list>
using u16=uint16_t;using u32=uint32_t;
#define MASTER_GOLD
#define CopyMemory std::memcpy
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL parent dispatch %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
enum{GE_DESTROY_REJECT=1,GE_DESTROY,GE_TRADE_SELL,GE_TRADE_BUY,GE_OWNERSHIP_TAKE,GE_OWNERSHIP_REJECT,OTHER};
struct NET_Packet{struct{u32 count=4;unsigned char data[8]{};}B;u32 r_pos=2;u32 r_tell(){return r_pos;}u16 r_u16(){u16 v;CopyMemory(&v,B.data+r_pos,2);r_pos+=2;return v;}void r_seek(u32 n){r_pos=n;}};
struct CObject{virtual ~CObject()=default;};
unsigned calls=0,begins=0,ends=0;bool completed=false;u16 captured_parent=0;
struct CGameObject:CObject{virtual void OnEvent(NET_Packet& p,u16){CHECK(!completed);CHECK(p.r_pos==2);++calls;p.r_pos=4;completed=true;}};
CGameObject owner;CObject non_game;
template<class T,class U>T smart_cast(U* p){return dynamic_cast<T>(p);}
CoopParentRuntime coop_world_begin_parent_runtime(uint16_t item,uint16_t parent){CHECK(!completed&&item==42);++begins;captured_parent=parent;CoopParentRuntime r;r.ticket=1;return r;}
void coop_world_finish_parent_runtime(CoopParentRuntime r){CHECK(completed);if(r.ticket)++ends;}
struct Objects{CObject* target=&owner;CObject* net_Find(u16){return target;}};
struct Game{void OnDestroy(CGameObject*){}};
struct CLevel{Objects Objects;::Game game;::Game& Game(){return game;}void cl_Process_Event(u16,u16,NET_Packet&);};
#include "b12-parent-dispatch-native.h"
int main(){CLevel level;
 for(u16 type:{u16(GE_TRADE_SELL),u16(GE_TRADE_BUY),u16(GE_OWNERSHIP_TAKE),u16(GE_OWNERSHIP_REJECT)}){
   NET_Packet p;u16 item=42;CopyMemory(p.B.data+2,&item,2);completed=false;calls=begins=ends=0;
   level.cl_Process_Event(123,type,p);CHECK(calls==1&&begins==1&&ends==1&&p.r_pos==4);
   CHECK(captured_parent==((type==GE_TRADE_BUY||type==GE_OWNERSHIP_TAKE)?123:65535));
 }
 NET_Packet p;completed=false;calls=begins=ends=0;level.cl_Process_Event(123,OTHER,p);CHECK(calls==1&&!begins&&!ends);
 p={};p.B.count=3;completed=false;calls=begins=ends=0;level.cl_Process_Event(123,GE_TRADE_SELL,p);CHECK(calls==1&&!begins&&!ends);
 for(auto* missing:{static_cast<CObject*>(nullptr),&non_game}){p={};level.Objects.target=missing;completed=false;calls=begins=ends=0;level.cl_Process_Event(123,GE_TRADE_SELL,p);CHECK(!calls&&!begins&&!ends);}
 std::printf("PASS native parent event dispatch: %u checks\n",checks);
}
