#include "coop_world_journal.h"
#include <cstdio>
#include <cstdlib>
using namespace coop_world;
static unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
static const Scope scope{1, 2, 3}, other{1, 2, 4};
static const std::vector<uint8_t> data{1, 2};
static void add(Journal& j) { CHECK(j.append(scope, JournalKind::State, 42, 0, data) == JournalResult::Ok); }
static uint64_t pin(Journal& j)
{
    uint64_t token = 0, base = 0;
    CHECK(j.pin(scope, token, base) == JournalResult::Ok);
    CHECK(token != 0 && base == j.sequence());
    return token;
}
int main()
{
    Journal j;
    CHECK(!j.begin({})); CHECK(j.begin(scope)); CHECK(!j.begin(other));
    auto a = pin(j);
    CHECK(j.append(other, JournalKind::State, 42, 0, data) == JournalResult::WrongScope);
    CHECK(j.append(scope, JournalKind::State, 0, 0, data) == JournalResult::Invalid);
    CHECK(j.append(scope, JournalKind::Parent, 42, 42, data) == JournalResult::Invalid);
    CHECK(j.append(scope, static_cast<JournalKind>(99), 42, 0, data) == JournalResult::Invalid);
    CHECK(j.append(scope, JournalKind::Destroy, 42, 10, data) == JournalResult::Invalid);
    CHECK(j.sequence() == 0);
    add(j); add(j);
    JournalRecord out;
    CHECK(j.read(scope, a, 1, out) == JournalResult::Ok);
    CHECK(out.sequence == 1 && out.life == 42 && out.payload == data);
    out.payload[0] = 99;
    CHECK(j.read(scope, a, 1, out) == JournalResult::Ok && out.payload == data);
    CHECK(j.read(other, a, 1, out) == JournalResult::WrongScope);
    CHECK(j.read(scope, a, 0, out) == JournalResult::Invalid);
    CHECK(j.read(scope, a, 3, out) == JournalResult::Invalid);
    CHECK(j.acknowledge(scope, a, 1) == JournalResult::Invalid);
    CHECK(j.sent(scope, a, 2) == JournalResult::Gap);
    CHECK(j.sent(scope, a, 1) == JournalResult::Ok);
    CHECK(j.sent(scope, a, 1) == JournalResult::Duplicate);
    CHECK(j.acknowledge(scope, a, 2) == JournalResult::Invalid);
    CHECK(j.sent(scope, a, 2) == JournalResult::Ok);
    CHECK(j.acknowledge(scope, a, 2) == JournalResult::Ok);
    CHECK(j.acknowledge(scope, a, 1) == JournalResult::Duplicate);
    JournalCursor state;
    CHECK(j.cursor(scope, a, state) == JournalResult::Ok && state.applied == 2 && state.sent == 2);
    CHECK(j.cancel(other, a) == JournalResult::WrongScope);
    CHECK(j.cancel(scope, a) == JournalResult::Ok);
    CHECK(j.sequence() == 2);
    CHECK(j.cancel(scope, a) == JournalResult::Unknown);
    auto b = pin(j); CHECK(b != a);
    CHECK(j.sent(scope, a, 1) == JournalResult::Unknown);
    CHECK(j.read(scope, b, 2, out) == JournalResult::Invalid);
    CHECK(j.acknowledge(scope, b, 1) == JournalResult::Invalid);
    j.end(); CHECK(j.size() == 0 && j.sequence() == 0 && j.payload_bytes() == 0);
    CHECK(j.begin(scope)); auto c = pin(j); CHECK(c != b);
    CHECK(j.cancel(scope, b) == JournalResult::Unknown);
    CHECK(j.cursor(scope, c, state) == JournalResult::Ok);

    // Bounded rolling history: only the lagging peer loses its snapshot.
    Journal small({2, 4, 2, 2}); CHECK(small.begin(scope));
    auto slow = pin(small), fast = pin(small);
    uint64_t rejected = 999, base = 999;
    CHECK(small.pin(scope, rejected, base) == JournalResult::Full && rejected == 999 && base == 999);
    add(small); add(small);
    CHECK(small.sent(scope, fast, 1) == JournalResult::Ok);
    CHECK(small.sent(scope, fast, 2) == JournalResult::Ok);
    CHECK(small.acknowledge(scope, fast, 2) == JournalResult::Ok);
    add(small);
    CHECK(small.size() == 2 && small.payload_bytes() == 4 && small.sequence() == 3);
    CHECK(small.cursor(scope, slow, state) == JournalResult::Resnapshot && state.resnapshot);
    CHECK(small.acknowledge(scope, slow, 2) == JournalResult::Resnapshot);
    CHECK(small.sent(scope, slow, 3) == JournalResult::Resnapshot);
    CHECK(small.read(scope, slow, 3, out) == JournalResult::Resnapshot);
    CHECK(small.cursor(scope, fast, state) == JournalResult::Ok);
    CHECK(small.read(scope, fast, 3, out) == JournalResult::Ok);
    CHECK(small.cancel(scope, slow) == JournalResult::Ok);
    auto fresh = pin(small);
    CHECK(small.append(scope, JournalKind::State, 42, 0, {1, 2, 3}) == JournalResult::Resnapshot);
    CHECK(small.sequence() == 4 && small.size() == 0 && small.payload_bytes() == 0);
    CHECK(small.cursor(scope, fast, state) == JournalResult::Resnapshot);
    CHECK(small.cursor(scope, fresh, state) == JournalResult::Resnapshot);
    CHECK(small.cancel(scope, fresh) == JournalResult::Ok);
    fresh = pin(small); add(small);
    CHECK(small.read(scope, fresh, 5, out) == JournalResult::Ok && out.sequence == 5);

    // Byte limit alone and zero-payload count limit; no implicit unbounded tombstones.
    Journal bytes({10, 3, 3, 2}); CHECK(bytes.begin(scope)); auto p = pin(bytes);
    add(bytes); add(bytes);
    CHECK(bytes.size() == 1 && bytes.payload_bytes() == 2);
    CHECK(bytes.cursor(scope, p, state) == JournalResult::Resnapshot);
    Journal empty({2, 1, 1, 1}); CHECK(empty.begin(scope)); p = pin(empty);
    for (unsigned i = 0; i != 100; ++i)
        CHECK(empty.append(scope, JournalKind::Destroy, 42, 0, {}) == JournalResult::Ok);
    CHECK(empty.size() == 2 && empty.payload_bytes() == 0 && empty.sequence() == 100);
    CHECK(empty.cursor(scope, p, state) == JournalResult::Resnapshot);
    Journal invalid({0, 1, 1, 1}); CHECK(!invalid.begin(scope));
    // Lifecycle records retain authoritative parent life, without allocating ids.
    CHECK(j.append(scope, JournalKind::Spawn, 90, 42, data) == JournalResult::Ok);
    CHECK(j.append(scope, JournalKind::Parent, 90, 0, {}) == JournalResult::Ok);
    CHECK(j.read(scope, c, 1, out) == JournalResult::Ok && out.parent_life == 42);
    CHECK(j.read(scope, c, 2, out) == JournalResult::Ok && out.parent_life == 0);
    std::printf("PASS B1.2 journal: %u checks\n", checks);
}
