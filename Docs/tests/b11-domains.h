#include "coop_world_domains.h"
static void test_domains()
{
    using K=ObjectKind;using L=ObjectLocation;using D=ObjectDomain;
    std::vector<DomainNode> nodes{
        {55,65535,K::Actor,L::CurrentMap},{2,55,K::Item,L::OtherMap},
        {3,2,K::Item,L::Invalid},{0,65535,K::Item,L::CurrentMap},
        {4,65535,K::Creature,L::CurrentMap},{5,4,K::Item,L::OtherMap},
        {6,65535,K::Other,L::CurrentMap},{7,65535,K::Creature,L::OtherMap},
        {8,7,K::Item,L::CurrentMap}
    };
    std::map<uint16_t,D> result;
    check(classify_domains(nodes,result),"domain fixture");
    check(result.at(55)==D::Actor && result.at(2)==D::Personal && result.at(3)==D::Personal,"personal ancestry");
    check(result.at(0)==D::CommonItem && result.at(4)==D::CommonCreature && result.at(5)==D::CommonItem,"common type/id zero");
    check(result.at(6)==D::CommonOther && result.at(7)==D::OtherMap && result.at(8)==D::OtherMap,"root map ownership");
    std::reverse(nodes.begin(),nodes.end());std::map<uint16_t,D> reordered;
    check(classify_domains(nodes,reordered) && reordered==result,"input order changed domains");
    puts("PASS actor identity, nested personal items and inherited map domains");

    nodes={{1,2,K::Item,L::CurrentMap},{2,1,K::Item,L::CurrentMap},{3,1,K::Item,L::CurrentMap},
        {4,99,K::Item,L::CurrentMap},{5,4,K::Item,L::CurrentMap},
        {6,65535,K::Item,L::Invalid},{7,65535,K::Invalid,L::CurrentMap},
        {8,6,K::Actor,L::CurrentMap},{9,8,K::Item,L::CurrentMap}};
    check(classify_domains(nodes,result),"invalid domains scan");
    for(const auto& pair:result) check(pair.second==D::Invalid,"broken ownership escaped quarantine");
    puts("PASS cycles, missing parents and invalid actor roots quarantined");

    auto before=result;nodes.push_back(nodes[0]);
    check(!classify_domains(nodes,result) && result==before,"duplicate id changed output");
    nodes={{65535,65535,K::Item,L::CurrentMap}};
    check(!classify_domains(nodes,result) && result==before,"sentinel changed output");
    nodes.clear();check(classify_domains(nodes,result) && result.empty(),"empty view");
    puts("PASS malformed view rejection preserves previous classification");

    nodes.push_back({30000,65535,K::Actor,L::CurrentMap});
    for(uint16_t id=0;id<20000;++id)
        nodes.push_back({id,id==19999?uint16_t(30000):uint16_t(id+1),K::Item,L::Invalid});
    check(classify_domains(nodes,result) && result.size()==20001,"deep ownership view");
    for(uint16_t id=0;id<20000;++id) check(result.at(id)==D::Personal,"deep ancestry lost owner");
    puts("PASS 20000-deep ownership classification without recursion");
}
