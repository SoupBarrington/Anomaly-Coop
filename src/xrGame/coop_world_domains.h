#pragma once
#include <cstdint>
#include <map>
#include <vector>

namespace coop_world
{
enum class ObjectKind { Actor, Creature, Item, Other, Invalid };
enum class ObjectLocation { CurrentMap, OtherMap, Invalid };
enum class ObjectDomain { Actor, Personal, CommonCreature, CommonItem, CommonOther, OtherMap, Invalid };
struct DomainNode
{
    uint16_t id, parent;
    ObjectKind kind;
    ObjectLocation location;
};

// Classify a complete A-Life view, including offline objects. No engine mutation.
// Children inherit the root owner's map, not their potentially stale graph vertex.
inline bool classify_domains(const std::vector<DomainNode>& nodes, std::map<uint16_t,ObjectDomain>& result)
{
    if (nodes.size() > 65535) return false;
    enum class Root { World, Personal, OtherMap, Invalid };
    struct Entry { DomainNode node; unsigned color = 0; Root root = Root::Invalid; };
    std::map<uint16_t,Entry> entries;
    for (const auto& node : nodes)
        if (node.id == 65535 || !entries.emplace(node.id,Entry{node}).second) return false;
    std::vector<uint16_t> path;
    for (auto& pair : entries) {
        if (pair.second.color == 2) continue;
        path.clear(); uint16_t current = pair.first; Root root = Root::Invalid;
        for (;;) {
            auto it = entries.find(current);
            if (it == entries.end()) break; // missing parent
            auto& entry = it->second;
            if (entry.color == 2) { root = entry.root; break; }
            if (entry.color == 1) break; // cycle and all dependents are invalid
            entry.color = 1; path.push_back(current);
            if (entry.node.kind == ObjectKind::Invalid ||
                (entry.node.kind == ObjectKind::Actor && entry.node.parent != 65535)) break;
            if (entry.node.parent != 65535) { current = entry.node.parent; continue; }
            if (entry.node.location == ObjectLocation::Invalid) break;
            if (entry.node.kind == ObjectKind::Actor) root = Root::Personal;
            else root = entry.node.location == ObjectLocation::CurrentMap ? Root::World : Root::OtherMap;
            break;
        }
        for (auto id : path) { auto& entry = entries.at(id); entry.root = root; entry.color = 2; }
    }
    std::map<uint16_t,ObjectDomain> classified;
    for (const auto& pair : entries) {
        const auto& e = pair.second; auto domain = ObjectDomain::Invalid;
        if (e.root == Root::Personal) domain = e.node.kind == ObjectKind::Actor ? ObjectDomain::Actor : ObjectDomain::Personal;
        else if (e.root == Root::OtherMap) domain = ObjectDomain::OtherMap;
        else if (e.root == Root::World) {
            domain = e.node.kind == ObjectKind::Creature ? ObjectDomain::CommonCreature :
                e.node.kind == ObjectKind::Item ? ObjectDomain::CommonItem : ObjectDomain::CommonOther;
        }
        classified.emplace(pair.first,domain);
    }
    result.swap(classified); return true;
}
// Resolve a fresh ancestry chain; never reuse a snapshot's classification after
// callbacks may have changed ownership. Lookup must validate current identity.
template<class Lookup>
bool classify_current_domain(uint16_t id,Lookup lookup,ObjectDomain& out)
{
    if(id==65535)return false;
    std::map<uint16_t,bool> seen;std::vector<DomainNode> nodes;uint16_t current=id;
    while(current!=65535) {
        if(nodes.size()>=65535 || !seen.emplace(current,true).second)return false;
        DomainNode node{};
        if(!lookup(current,node) || node.id!=current)return false;
        nodes.push_back(node);current=node.parent;
    }
    std::map<uint16_t,ObjectDomain> domains;
    if(!classify_domains(nodes,domains) || domains.at(id)==ObjectDomain::Invalid)return false;
    out=domains.at(id);return true;
}
}
