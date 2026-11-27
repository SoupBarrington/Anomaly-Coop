#include "coop_snapshot_ids.h"
static void test_snapshot_ids()
{
    using D=ObjectDomain;
    std::vector<SnapshotID> rows{{0,65535,101,D::Actor,"actor"},{1,0,103,D::Personal,"wpn_pm"},
        {42,65535,104,D::CommonCreature,"dog_weak"},{43,42,107,D::CommonItem,"mutant_part"},
        {44,65535,111,D::OtherMap,"dog_strong"}};
    std::vector<uint8_t> bytes;std::vector<SnapshotID> decoded;
    rows[0].online=rows[1].online=rows[2].online=rows[3].online=true;
    check(encode_snapshot_ids(rows,bytes) && decode_snapshot_ids(bytes.data(),bytes.size(),decoded),"identity table roundtrip");
    check(decoded.size()==rows.size() && decoded[2].life==104 && decoded[3].parent==42 && decoded[1].section=="wpn_pm","identity row data");
    check(bytes[0]=='C' && bytes[4]==5 && bytes[8]==0 && bytes[10]==101,"identity byte order");
    check(bytes[3]=='2' && decoded[2].online && !decoded[4].online,"online flag roundtrip");
    puts("PASS snapshot identity table exact roundtrip and wire layout");

    for (const char* ammo : {"ammo_5.45x39_fmj","ammo_11.43x23_hydro","ammo_7.62x54_7h1","ammo_og-7b"}) {
        auto ammunition=rows;ammunition[3].section=ammo;
        std::vector<uint8_t> encoded_ammo;
        check(encode_snapshot_ids(ammunition,encoded_ammo) &&
            decode_snapshot_ids(encoded_ammo.data(),encoded_ammo.size(),decoded) && decoded[3].section==ammo,
            "real ammo section rejected");
        SnapshotBindings load;check(load.begin({123,1,1},decoded) && load.observe(43,42,ammo,55),"ammo binding failed");
    }
    for (const char* invalid : {"ammo/escape","ammo\\escape","ammo;command","ammo bad","ammo\nline"}) {
        auto rejected=rows;rejected[3].section=invalid;check(!validate_snapshot_ids(rejected),"unsafe section accepted");
    }
    puts("PASS real dotted ammo sections while separators and controls remain rejected");

    for(std::size_t n=0;n<bytes.size();++n) {
        decoded=rows;
        check(!decode_snapshot_ids(bytes.data(),n,decoded) && decoded.size()==rows.size() && decoded[2].life==104,"truncation changed identity table");
    }
    auto bad=bytes;bad.push_back(0);check(!decode_snapshot_ids(bad.data(),bad.size(),decoded),"table trailing bytes");
    bad=bytes;bad[3]='1';check(!decode_snapshot_ids(bad.data(),bad.size(),decoded),"old identity format accepted");
    bad=bytes;bad[18+rows[0].section.size()]=2;check(!decode_snapshot_ids(bad.data(),bad.size(),decoded),"invalid online flag accepted");
    bad=bytes;bad[4]=255;bad[5]=255;bad[6]=255;bad[7]=255;
    check(!decode_snapshot_ids(bad.data(),bad.size(),decoded),"unbounded record count");
    bad=bytes;bad[18]=0;check(!decode_snapshot_ids(bad.data(),bad.size(),decoded),"NUL section accepted");
    check(!decode_snapshot_ids(nullptr,bytes.size(),decoded),"null table");
    puts("PASS malformed identity table rejected without partial publication");

    auto graph=rows;graph[3].life=104;check(!validate_snapshot_ids(graph),"duplicate host life");
    graph=rows;graph[3].local=42;check(!validate_snapshot_ids(graph),"duplicate snapshot local");
    graph=rows;graph[3].parent=123;check(!validate_snapshot_ids(graph),"missing table parent");
    graph=rows;graph[2].parent=43;check(!validate_snapshot_ids(graph),"table cycle");
    graph=rows;graph[3].parent=0;check(!validate_snapshot_ids(graph),"common child of personal actor");
    graph=rows;graph[1].parent=65535;check(!validate_snapshot_ids(graph),"personal orphan");
    puts("PASS duplicate identities, cycles and cross-domain ownership rejected");
    {
        std::vector<SnapshotID> chain;
        for (uint32_t id=0; id<65535; ++id)
            chain.push_back({uint16_t(id),uint16_t(id+1),id+1,ObjectDomain::CommonOther,"fixture",false});
        check(validate_snapshot_ids(chain),"maximum catalogue and deepest legal owner chain");
        chain.back().parent=0;
        check(!validate_snapshot_ids(chain),"maximum catalogue cycle");
        chain.pop_back();
        check(!validate_snapshot_ids(chain),"parent beyond highest allocated local id");
    }

    const Scope scope{123,1,1};SnapshotBindings bindings;
    check(bindings.begin(scope,rows) && !bindings.complete(),"bindings ready before load");
    LifeIDs local_lives(1000);
    for(const auto& row:rows) {
        uint32_t life=0;check(local_lives.add(row.local) && local_lives.lookup(row.local,life),"local life fixture");
        check(bindings.observe(row.local,row.parent,row.section.c_str(),life),"observe serialized object");
    }
    check(bindings.complete() && bindings.observed()==5,"load binding completion");
    check(bindings.common_keys()==std::vector<uint32_t>({104,107}),"common key diagnostics include private objects");
    check(bindings.online_keys()==std::vector<uint32_t>({104,107}),"online keys include personal/offline objects");
    ObjectDomain target_domain=ObjectDomain::Invalid;bool target_online=false;uint32_t target_life=0;
    check(local_lives.lookup(42,target_life) && bindings.switch_target(42,65535,target_life,target_domain,target_online) &&
        target_domain==D::CommonCreature && target_online,"switch selection lost host online state");
    check(!bindings.switch_target(42,0,target_life,target_domain,target_online),"switch accepted changed parent");
    check(!bindings.switch_target(42,65535,target_life+1,target_domain,target_online),"switch accepted reused local id");
    check(!bindings.switch_target(999,65535,target_life,target_domain,target_online),"switch accepted unsnapshotted object");
    auto lookup=[&](uint16_t id,uint32_t& life) { return local_lives.lookup(id,life); };
    uint16_t local=999;
    check(bindings.resolve(scope,104,lookup,local) && local==42,"host life did not map to local object");
    check(!bindings.resolve(scope,101,lookup,local) && !bindings.resolve(scope,103,lookup,local) && !bindings.resolve(scope,111,lookup,local),"personal/other-map object exposed as common");
    check(!bindings.resolve({124,1,1},104,lookup,local),"different scope resolved");
    puts("PASS host keys bind independently of local life numbering and filter domains");

    check(local_lives.remove(42) && local_lives.add(42),"reuse fixture");local=999;
    check(!bindings.resolve(scope,104,lookup,local) && local==999,"stale host key resolved reused local id");
    check(bindings.resolve(scope,107,lookup,local) && local==43,"unrelated binding damaged");
    bindings.clear();check(!bindings.resolve(scope,107,lookup,local),"binding survived session cleanup");
    check(bindings.begin(scope,rows) && !bindings.observe(42,65535,"another_dog",5) && !bindings.complete(),"wrong saved section accepted");
    bindings.clear();check(bindings.begin(scope,rows) && bindings.observe(0,65535,"actor",1) && !bindings.observe(0,65535,"actor",1),"duplicate observed record");
    puts("PASS local id reuse, wrong save records and cleanup cannot alias bindings");

    std::vector<uint32_t> plan;
    check(materialization_order(rows,plan) && plan==std::vector<uint32_t>({104,107}),"plan leaked actor/personal/other map or wrong order");
    std::reverse(rows.begin(),rows.end());
    check(materialization_order(rows,plan) && plan==std::vector<uint32_t>({104,107}),"plan depends on input serialization order");
    auto invalid_plan=rows;
    for(auto& row:invalid_plan) if(row.local==42) row.online=false;
    const auto unchanged=plan;
    check(!materialization_order(invalid_plan,plan) && plan==unchanged,"online child with offline parent accepted or partially published");
    for(auto& row:rows) row.online=false;
    check(materialization_order(rows,plan) && plan.empty(),"all offline plan not empty");
    puts("PASS host online plan parent-before-child, private isolation and atomic rejection");

    rows.clear();rows.push_back({30000,65535,1,D::CommonCreature,"dog",true});
    for(uint16_t id=0;id<20000;++id) rows.push_back({id,id==19999?uint16_t(30000):uint16_t(id+1),uint32_t(id)+2,D::CommonItem,"item",true});
    check(encode_snapshot_ids(rows,bytes) && decode_snapshot_ids(bytes.data(),bytes.size(),decoded) && decoded.size()==20001,"deep identity parent tree");
    puts("PASS deep identity table validation remains iterative");
    check(materialization_order(rows,plan) && plan.size()==20001 && plan.front()==1 && plan.back()==2,"deep materialization plan");
    puts("PASS deep materialization plan remains iterative");
}
