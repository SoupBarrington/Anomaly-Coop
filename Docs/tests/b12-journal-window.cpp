#include "coop_journal_window.h"
#include <cstdio>
#include <cstdlib>
using namespace coop_world;
using namespace coop_world_wire;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL window %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
int main(){
 const Scope scope{1,2,3};const SnapshotCheckpoint cp{scope,4,10};
 JournalWindow input{cp,20,22,{{21,JournalKind::State,1,0,{1,1,2}},{22,JournalKind::Parent,2,1,{}}}};
 std::vector<uint8_t> bytes;CHECK(encode_journal_window(input,bytes));CHECK(bytes.size()==101);
 JournalWindow output;CHECK(decode_journal_window(bytes.data(),bytes.size(),cp,20,output));
 CHECK(output.checkpoint==cp && output.after==20 && output.head==22 && output.records.size()==2 && output.records[0].payload==input.records[0].payload);
 auto sentinel=output;sentinel.head=999;output=sentinel;
 auto rejects=[&](const std::vector<uint8_t>& b){CHECK(!decode_journal_window(b.data(),b.size(),cp,20,output));CHECK(output.head==999 && output.after==20 && output.records.size()==2);};
 for(size_t n=0;n<bytes.size();++n)rejects({bytes.begin(),bytes.begin()+n});
 auto bad=bytes;bad.push_back(0);rejects(bad);
 for(size_t offset:{size_t(0),size_t(4),size_t(20),size_t(28),size_t(36),size_t(44),size_t(52),size_t(56)}){bad=bytes;bad[offset]^=1;rejects(bad);}
 bad=bytes;bad[64]=0;rejects(bad);bad=bytes;write32(bad.data()+65,0);rejects(bad);
 bad=bytes;write32(bad.data()+69,1);rejects(bad);bad=bytes;write32(bad.data()+73,65537);rejects(bad);
 CHECK(!decode_journal_window(bytes.data(),bytes.size(),cp,19,output));CHECK(!decode_journal_window(bytes.data(),bytes.size(),cp,21,output));
 auto wrong=cp;wrong.snapshot_id++;CHECK(!decode_journal_window(bytes.data(),bytes.size(),wrong,20,output));
 wrong=cp;wrong.base_sequence=20;CHECK(!decode_journal_window(bytes.data(),bytes.size(),wrong,20,output));
 CHECK(!decode_journal_window(nullptr,bytes.size(),cp,20,output));CHECK(!decode_journal_window(bytes.data(),journal_window_limit+1,cp,20,output));
 // Old envelope cannot be mistaken for the continuation format (in either direction).
 JournalRange old{cp,11,{{11,JournalKind::State,1,0,{1,1,2}}}},old_out;
 std::vector<uint8_t> oldbytes;CHECK(encode_journal_range(old,oldbytes));CHECK(!decode_journal_window(oldbytes.data(),oldbytes.size(),cp,10,output));
 CHECK(!decode_journal_range(bytes.data(),bytes.size(),cp,old_out));
 auto encode_reject=[&](JournalWindow w){std::vector<uint8_t> unchanged{9};CHECK(!encode_journal_window(w,unchanged));CHECK(unchanged==std::vector<uint8_t>{9});};
 auto invalid=input;invalid.after=9;encode_reject(invalid);invalid=input;invalid.after=23;encode_reject(invalid);
 invalid=input;invalid.head++;encode_reject(invalid);invalid=input;invalid.records[1].sequence--;encode_reject(invalid);
 invalid=input;invalid.records[0].life=uint64_t(UINT32_MAX)+1;encode_reject(invalid);
 invalid=input;invalid.records[0].payload.resize(journal_single_limit+1);encode_reject(invalid);
 invalid=input;invalid.checkpoint.snapshot_id=0;encode_reject(invalid);
 // Empty windows and u64 boundaries do not overflow sequence arithmetic.
 JournalWindow empty{cp,22,22,{}};CHECK(encode_journal_window(empty,oldbytes));CHECK(oldbytes.size()==56);
 CHECK(decode_journal_window(oldbytes.data(),oldbytes.size(),cp,22,output) && output.records.empty());
 auto edgecp=cp;edgecp.base_sequence=UINT64_MAX-2;
 JournalWindow edge{edgecp,UINT64_MAX-1,UINT64_MAX,{{UINT64_MAX,JournalKind::State,1,0,{}}}};
 CHECK(encode_journal_window(edge,oldbytes));CHECK(decode_journal_window(oldbytes.data(),oldbytes.size(),edgecp,UINT64_MAX-1,output));
 edge.after=edge.head;edge.records.clear();CHECK(encode_journal_window(edge,oldbytes));CHECK(decode_journal_window(oldbytes.data(),oldbytes.size(),edgecp,UINT64_MAX,output));
 edge.head=0;encode_reject(edge);
 // Both payload and record caps apply independently, including an exact maximum envelope.
 JournalWindow maximum{cp,100,100+journal_record_limit,{}};
 for(size_t i=0;i<journal_record_limit;++i)maximum.records.push_back({101+i,JournalKind::State,1,0,std::vector<uint8_t>(i<64?journal_single_limit:0,7)});
 CHECK(encode_journal_window(maximum,oldbytes));CHECK(oldbytes.size()==journal_window_limit);
 CHECK(decode_journal_window(oldbytes.data(),oldbytes.size(),cp,100,output) && output.records.size()==4096);
 maximum.records[64].payload={1};encode_reject(maximum);maximum.records[64].payload.clear();
 maximum.records.push_back({++maximum.head,JournalKind::State,1,0,{}});encode_reject(maximum);
 // Actual bounded Journal: new windows start after ACK, while the snapshot base stays zero.
 Journal journal(JournalLimits{3,64,16,1});CHECK(journal.begin(scope));JournalWindowCursor cursor;
 const SnapshotCheckpoint origin{scope,50,0};CHECK(cursor.begin(journal,origin));CHECK(!cursor.begin(journal,origin));
 CHECK(!cursor.sent(journal,origin,0,0));CHECK(!cursor.acknowledge(journal,origin,0,0));
 auto append=[&](){CHECK(journal.append(scope,JournalKind::State,1,0,{1,1,2})==JournalResult::Ok);};
 append();append();JournalWindow first;CHECK(cursor.capture(journal,first));CHECK(first.after==0 && first.head==2 && first.checkpoint==origin);
 append(); // fixed head stays 2 even while host writes record 3
 CHECK(!cursor.capture(journal,output));CHECK(cursor.applied()==0 && cursor.pending());
 CHECK(!cursor.acknowledge(journal,origin,0,2));CHECK(!cursor.sent(journal,origin,0,3));CHECK(!cursor.sent(journal,origin,1,2));
 wrong=origin;++wrong.snapshot_id;CHECK(!cursor.sent(journal,wrong,0,2));
 CHECK(cursor.sent(journal,origin,0,2));CHECK(cursor.sent(journal,origin,0,2));
 CHECK(!cursor.acknowledge(journal,origin,0,1));CHECK(!cursor.acknowledge(journal,origin,0,3));CHECK(!cursor.acknowledge(journal,wrong,0,2));
 CHECK(cursor.acknowledge(journal,origin,0,2));CHECK(cursor.applied()==2 && cursor.valid(journal) && !cursor.pending());
 CHECK(!cursor.acknowledge(journal,origin,0,2));
 JournalWindow second;CHECK(cursor.capture(journal,second));CHECK(second.after==2 && second.head==3 && second.records[0].sequence==3 && second.checkpoint==origin);
 CHECK(encode_journal_window(second,oldbytes));CHECK(decode_journal_window(oldbytes.data(),oldbytes.size(),origin,2,output));
 CHECK(!decode_journal_window(bytes.data(),bytes.size(),origin,2,output));
 CHECK(!cursor.acknowledge(journal,origin,0,2));CHECK(cursor.sent(journal,origin,2,3));CHECK(cursor.acknowledge(journal,origin,2,3));
 // More than a journal's total retention can be delivered without rebasing/replaying.
 for(unsigned n=0;n<20;++n){append();JournalWindow next;CHECK(cursor.capture(journal,next));CHECK(next.checkpoint==origin && next.after==3+n && next.head==4+n && next.records.size()==1);
     CHECK(cursor.sent(journal,origin,next.after,next.head));CHECK(cursor.acknowledge(journal,origin,next.after,next.head));}
 CHECK(cursor.applied()==23 && journal.size()==3);
 CHECK(cursor.capture(journal,empty));CHECK(empty.after==23 && empty.head==23 && empty.records.empty());
 CHECK(!cursor.acknowledge(journal,origin,23,23));CHECK(cursor.sent(journal,origin,23,23));CHECK(cursor.acknowledge(journal,origin,23,23));
 // Losing an unacknowledged suffix invalidates the whole cursor; no false advancement.
 append();CHECK(cursor.capture(journal,first));CHECK(cursor.sent(journal,origin,23,24));append();append();append();
 CHECK(!cursor.valid(journal));CHECK(!cursor.acknowledge(journal,origin,23,24));CHECK(cursor.applied()==23);
 output.head=999;CHECK(!cursor.capture(journal,output) && output.head==999);cursor.release(journal);CHECK(!cursor.active());
 CHECK(!cursor.begin(journal,origin));SnapshotCheckpoint fresh{scope,51,journal.sequence()};CHECK(cursor.begin(journal,fresh));
 journal.end();CHECK(!cursor.valid(journal));CHECK(journal.begin(scope));
 JournalWindowCursor newer;CHECK(newer.begin(journal,{scope,52,0}));cursor.release(journal);CHECK(newer.valid(journal));newer.release(journal);
 // Journal can contain unencodable oversized life: reject before creating a pending window.
 CHECK(cursor.begin(journal,{scope,53,0}));CHECK(journal.append(scope,JournalKind::State,uint64_t(UINT32_MAX)+1,0,{})==JournalResult::Ok);
 output.head=999;CHECK(!cursor.capture(journal,output) && output.head==999 && !cursor.pending());cursor.release(journal);
 std::printf("PASS journal continuation windows: %u checks\n",checks);
}
