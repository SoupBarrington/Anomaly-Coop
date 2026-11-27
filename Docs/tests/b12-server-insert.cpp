#include <map>
#include <cstdio>
using xrClientData=void;
struct CSE_Abstract {unsigned ID=5,ID_Parent=65535,RespawnTime=0,ID_Phantom=65535;bool m_bALifeControl=true;void* owner=nullptr;};
bool bound=true;
bool coop_world_is_bound_mirror_entity(const CSE_Abstract*){return bound;}
struct xrServer {std::map<unsigned,CSE_Abstract*> entities;void* GetServerClient(){return this;}bool InsertBoundMirrorEntity(CSE_Abstract*);};
#include "b12-server-insert-native.h"
int main(){
 for(unsigned scenario=0;scenario<8;++scenario){xrServer server;CSE_Abstract object;bound=true;
  switch(scenario){case 0:object.ID=65535;break;case 1:object.ID_Parent=4;break;case 2:object.RespawnTime=1;break;case 3:object.ID_Phantom=1;break;case 4:object.m_bALifeControl=false;break;case 5:bound=false;break;case 6:server.entities.emplace(5,&object);break;case 7:break;}
  auto before=server.entities;bool ok=server.InsertBoundMirrorEntity(&object);
  if(scenario==7){if(!ok||server.entities.at(5)!=&object||object.owner!=&server)return 1;}
  else if(ok||server.entities!=before||object.owner)return 2;
 }
 xrServer server;if(server.InsertBoundMirrorEntity(nullptr))return 3;
 CSE_Abstract parent,item;parent.ID=4;item.ID_Parent=4;
 server.entities.emplace(4,&parent);
 if(!server.InsertBoundMirrorEntity(&item) || server.entities.at(5)!=&item)return 4;
 std::puts("PASS native server insertion: bound ownership, invalid inputs, no partial writes");
}
