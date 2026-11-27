#include <cstdint>
#include <cstring>
#include <vector>
#include <cstdio>
#include <cstdlib>
using std::memcpy;
// Dirty constructor state models NET_Packet: its constructor does not set count.
// construct() and the importer's call below are extracted from production code.
struct NET_Packet {
    struct {uint8_t data[16384];unsigned count;} B;
    unsigned r_pos=999;
    NET_Packet(){std::memset(B.data,0xee,sizeof(B.data));B.count=7;}
    void w(const void*,unsigned){std::puts("FAIL appended an uninitialized packet");std::exit(1);}
#include "b12-packet-construct-native.h"
};
int main(){
    const std::vector<uint8_t> bytes={1,0,77,69,68,75,73,84,0};
#include "b12-packet-load-native.h"
    if(packet.B.count!=bytes.size()||packet.r_pos||std::memcmp(packet.B.data,bytes.data(),bytes.size()))return 1;
    std::puts("PASS native packet loading replaces dirty count and preserves message header");
}
