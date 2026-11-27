#include "coop_journal_transfer.h"
#include "coop_bootstrap_tail.h"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace coop_world;using namespace coop_world_wire;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::printf("FAIL journal transfer %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
int main(){
 const Scope scope{0x1122334455667788ull,2,3};const SnapshotCheckpoint cp{scope,9,10};
 JournalRange range;range.checkpoint=cp;range.head=12;
 range.records={{11,JournalKind::State,20,0,{1,2,3}},{12,JournalKind::RegistryParent,30,20,{4,5}}};
 std::vector<uint8_t> bytes;CHECK(encode_journal_range(range,bytes));CHECK(bytes.size()==48+42+5);
 CHECK(bytes[0]=='C' && bytes[3]=='1' && bytes[4]==0x88 && bytes[11]==0x11 && bytes[20]==9 && bytes[28]==10 && bytes[36]==12 && bytes[44]==2);
 CHECK(bytes[48]==11 && bytes[56]==2 && bytes[57]==20 && bytes[65]==3);
 JournalRange out;CHECK(decode_journal_range(bytes.data(),bytes.size(),cp,out));
 CHECK(out.checkpoint==cp && out.head==12 && out.records.size()==2 && out.records[1].kind==JournalKind::RegistryParent && out.records[1].parent_life==20 && out.records[0].payload==range.records[0].payload);
 auto sentinel=out;
 auto reject_decode=[&](const std::vector<uint8_t>& bad,const SnapshotCheckpoint& expected){
   CHECK(!decode_journal_range(bad.data(),bad.size(),expected,out));CHECK(out.head==sentinel.head && out.records[0].payload==sentinel.records[0].payload);
 };
 for(size_t n=0;n<bytes.size();++n){auto bad=bytes;bad.resize(n);reject_decode(bad,cp);}
 auto bad=bytes;bad.push_back(0);reject_decode(bad,cp);
 for(size_t offset:std::vector<size_t>{0,4,12,16,20,28,36,44,48,56,61,65}){
   bad=bytes;bad[offset]^=0x80;reject_decode(bad,cp);
 }
 // life/parent bits may still form legal IDs: reject semantic violations explicitly.
 bad=bytes;put(bad.data()+57,0,4);reject_decode(bad,cp);
 bad=bytes;put(bad.data()+61,20,4);reject_decode(bad,cp);
 auto foreign=cp;++foreign.snapshot_id;reject_decode(bytes,foreign);foreign=cp;++foreign.base_sequence;reject_decode(bytes,foreign);
 foreign=cp;++foreign.scope.authority_epoch;reject_decode(bytes,foreign);
 CHECK(!decode_journal_range(nullptr,bytes.size(),cp,out));
 auto invalid=range;invalid.records[1].sequence=11;std::vector<uint8_t> preserved{8,9};CHECK(!encode_journal_range(invalid,preserved) && preserved==std::vector<uint8_t>({8,9}));
 invalid=range;invalid.records[0].life=uint64_t(UINT32_MAX)+1;CHECK(!encode_journal_range(invalid,preserved));
 invalid=range;invalid.records[0].kind=static_cast<JournalKind>(99);CHECK(!encode_journal_range(invalid,preserved));
 invalid=range;invalid.records[0].payload.resize(journal_single_limit+1);CHECK(!encode_journal_range(invalid,preserved));
 for(unsigned id=1;id<=22;++id){JournalKind kind;CHECK(journal_kind_decode(uint8_t(id),kind));CHECK(journal_kind_wire(kind)==id);}
 JournalKind unused;CHECK(!journal_kind_decode(0,unused));CHECK(!journal_kind_decode(23,unused));
 JournalRange empty;empty.checkpoint=cp;empty.head=cp.base_sequence;std::vector<uint8_t> eb;CHECK(encode_journal_range(empty,eb)&&eb.size()==48);CHECK(decode_journal_range(eb.data(),eb.size(),cp,out)&&out.records.empty());
 auto maxcp=cp;maxcp.base_sequence=UINT64_MAX-1;JournalRange edge{maxcp,UINT64_MAX,{{UINT64_MAX,JournalKind::Destroy,1,0,{}}}};
 CHECK(encode_journal_range(edge,eb));CHECK(decode_journal_range(eb.data(),eb.size(),maxcp,out));edge.head=0;CHECK(!encode_journal_range(edge,eb));
 // Chunk delivery can be fragmented; exact repeats are not repeated records.
 JournalRangeReceiver rx;CHECK(rx.begin(cp,bytes.size(),checksum(bytes.data(),bytes.size())));
 for(size_t i=0;i<bytes.size();++i){CHECK(rx.append(i,bytes.data()+i,1));CHECK(rx.append(i,bytes.data()+i,1));}
 CHECK(rx.finish(out) && rx.complete() && out.records.size()==2);CHECK(!rx.finish(out));CHECK(!rx.complete()&&rx.failed());rx.clear();CHECK(!rx.complete()&&!rx.failed()&&rx.received()==0);
 CHECK(!rx.append(0,bytes.data(),1));CHECK(!rx.begin(cp,bytes.size(),0));rx.clear();
 CHECK(rx.begin(cp,bytes.size(),0));CHECK(!rx.finish(out));CHECK(!rx.append(0,bytes.data(),1));rx.clear();
 CHECK(!rx.begin(cp,journal_transfer_limit+1,0));rx.clear();CHECK(!rx.begin(cp,47,0));rx.clear();
 CHECK(rx.begin(cp,bytes.size(),checksum(bytes.data(),bytes.size())));CHECK(!rx.append(1,bytes.data(),1));rx.clear();
 CHECK(rx.begin(cp,bytes.size(),checksum(bytes.data(),bytes.size())));CHECK(rx.append(0,bytes.data(),20));bad=bytes;bad[0]^=1;CHECK(!rx.append(0,bad.data(),20));rx.clear();
 CHECK(rx.begin(cp,bytes.size(),checksum(bytes.data(),bytes.size())));CHECK(rx.append(0,bytes.data(),20));CHECK(!rx.append(10,bytes.data()+10,20));rx.clear();
 CHECK(rx.begin(cp,bytes.size(),0));CHECK(rx.append(0,bytes.data(),bytes.size()));CHECK(!rx.finish(out));rx.clear();
 CHECK(rx.begin(foreign,bytes.size(),checksum(bytes.data(),bytes.size())));CHECK(rx.append(0,bytes.data(),bytes.size()));CHECK(!rx.finish(out));
 rx.clear();CHECK(rx.begin(cp,bytes.size(),0));CHECK(!rx.begin(cp,bytes.size(),0));CHECK(rx.failed());
 rx.clear();CHECK(rx.begin(cp,bytes.size(),0));CHECK(!rx.append(0,bytes.data(),0));
 rx.clear();CHECK(rx.begin(cp,bytes.size(),0));CHECK(!rx.append(0,nullptr,1));
 rx.clear();CHECK(rx.begin(cp,bytes.size(),0));CHECK(!rx.append(0,bytes.data(),4097));
 rx.clear();CHECK(rx.begin(cp,bytes.size(),checksum(bytes.data(),bytes.size())));
 bad=bytes;bad.push_back(1);CHECK(!rx.append(0,bad.data(),bad.size()));
 // Payload caps and record caps are independent.
 JournalRange large;large.checkpoint=cp;large.head=cp.base_sequence+64;
 for(unsigned i=0;i<64;++i)large.records.push_back({cp.base_sequence+i+1,JournalKind::State,1,0,std::vector<uint8_t>(journal_single_limit,7)});
 CHECK(encode_journal_range(large,eb));CHECK(decode_journal_range(eb.data(),eb.size(),cp,out)&&out.records.size()==64);
 ++large.head;large.records.push_back({large.head,JournalKind::State,1,0,{1}});CHECK(!encode_journal_range(large,eb));
 large.records.clear();large.head=cp.base_sequence+journal_record_limit;
 for(size_t i=0;i<journal_record_limit;++i)large.records.push_back({cp.base_sequence+i+1,JournalKind::Destroy,1,0,{}});
 CHECK(encode_journal_range(large,eb));CHECK(decode_journal_range(eb.data(),eb.size(),cp,out));
 ++large.head;large.records.push_back({large.head,JournalKind::Destroy,1,0,{}});CHECK(!encode_journal_range(large,eb));
 // Both limits at once: a maximum legal transfer, then reject one trailing byte.
 large.records.resize(journal_record_limit);large.head=cp.base_sequence+journal_record_limit;
 for(size_t i=0;i<64;++i)large.records[i].payload.assign(journal_single_limit,6);
 CHECK(encode_journal_range(large,eb)&&eb.size()==journal_transfer_limit);
 CHECK(decode_journal_range(eb.data(),eb.size(),cp,out)&&out.records.size()==journal_record_limit);
 JournalRangeReceiver maximal;CHECK(maximal.begin(cp,eb.size(),checksum(eb.data(),eb.size())));
 for(size_t pos=0;pos<eb.size();) {const size_t n=(std::min)(size_t(4096),eb.size()-pos);CHECK(maximal.append(pos,eb.data()+pos,n));pos+=n;}
 CHECK(maximal.finish(out));eb.push_back(0);CHECK(!decode_journal_range(eb.data(),eb.size(),cp,out));
 bad=bytes;put(bad.data()+44,4097,4);put(bad.data()+36,cp.base_sequence+4097,8);CHECK(!decode_journal_range(bad.data(),bad.size(),cp,out));
 // Copy from real journal retains exact base and never marks records sent/applied.
 Journal journal(JournalLimits{3,12,8,1});CHECK(journal.begin(scope));BootstrapTail tail;CHECK(tail.begin(journal,{scope,1,0}));
 CHECK(journal.append(scope,JournalKind::State,1,0,{9})==JournalResult::Ok);
 uint64_t head=999;std::vector<JournalRecord> records;CHECK(tail.copy(journal,head,records)&&head==1&&records.size()==1&&tail.valid(journal));
 JournalRange from_journal{tail.checkpoint(),head,records};std::vector<uint8_t> packed;
 CHECK(encode_journal_range(from_journal,packed));JournalRangeReceiver copied_rx;
 CHECK(copied_rx.begin(tail.checkpoint(),packed.size(),checksum(packed.data(),packed.size())));
 CHECK(copied_rx.append(0,packed.data(),packed.size()));CHECK(copied_rx.finish(out));CHECK(tail.valid(journal)&&out.head==head&&out.records[0].sequence==1);
 const auto copied=records;CHECK(journal.append(scope,JournalKind::State,1,0,{8})==JournalResult::Ok);CHECK(records.size()==1&&records[0].payload==copied[0].payload);
 CHECK(journal.append(scope,JournalKind::State,1,0,{7})==JournalResult::Ok);CHECK(journal.append(scope,JournalKind::State,1,0,{6})==JournalResult::Ok);
 CHECK(!tail.copy(journal,head,records)&&head==1&&records.size()==1&&records[0].payload==copied[0].payload);
 tail.release(journal);CHECK(tail.begin(journal,{scope,2,4}));CHECK(tail.copy(journal,head,records)&&head==4&&records.empty());
 std::printf("PASS journal range transfer: %u checks\n",checks);
}
