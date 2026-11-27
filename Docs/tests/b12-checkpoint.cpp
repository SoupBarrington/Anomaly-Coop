#include "coop_world_checkpoint.h"
#include <cstdio>
#include <cstdlib>
using namespace coop_world_wire;
static unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::printf("FAIL line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
int main()
{
    Pair source;
    std::memcpy(source.basename, "coop_boot_0123456789abcdef0123456789abcdef", 43);
    source.files[0].resize(13, 1); source.files[1] = {2,3}; source.files[2] = {4,5,6};
    SnapshotCheckpoint stamp{{17, 3, 1}, 8, 19};
    CheckpointManifest manifest;
    CHECK(manifest.capture(stamp, source));
    CHECK(!manifest.capture(stamp, source));
    CHECK(manifest.matches(stamp, source));
    auto changed = stamp; ++changed.snapshot_id; CHECK(!manifest.matches(changed, source));
    changed = stamp; ++changed.base_sequence; CHECK(!manifest.matches(changed, source));
    changed = stamp; ++changed.scope.authority_epoch; CHECK(!manifest.matches(changed, source));
    for (unsigned i = 0; i != file_count; ++i) {
        auto bad = source; bad.files[i][0] ^= 1; CHECK(!manifest.matches(stamp, bad));
        bad = source; bad.files[i].push_back(1); CHECK(!manifest.matches(stamp, bad));
    }
    auto badname = source; badname.basename[10] = 'f'; CHECK(!manifest.matches(stamp, badname));
    badname.basename[42] = 'f'; CheckpointManifest invalid_name;
    CHECK(!invalid_name.capture(stamp, badname));
    std::array<byte, CheckpointManifest::wire_bytes> wire{};
    CHECK(manifest.encode(wire));
    CheckpointManifest parsed;
    CHECK(parsed.decode(wire.data(), wire.size())); CHECK(parsed.checkpoint() == stamp);
    CHECK(!parsed.decode(wire.data(), wire.size())); CHECK(parsed.matches(stamp, source));
    Pair received; CHECK(parsed.begin_files(received)); CHECK(!parsed.begin_files(received));
    for (unsigned i = 0; i != file_count; ++i) {
        std::vector<byte> chunk(5 + source.files[i].size()); chunk[0] = static_cast<byte>(i);
        write32(chunk.data() + 1, 0);
        std::memcpy(chunk.data() + 5, source.files[i].data(), source.files[i].size());
        CHECK(received.append(chunk.data(), chunk.size()));
    }
    CHECK(received.finish(0)); CHECK(parsed.matches(stamp, received));
    for (size_t n = 0; n < wire.size(); ++n) {
        CheckpointManifest short_packet;
        CHECK(!short_packet.decode(wire.data(), n) && !short_packet.valid());
    }
    CheckpointManifest invalid;
    CHECK(!invalid.decode(nullptr, wire.size())); CHECK(!invalid.decode(wire.data(), wire.size()+1));
    CHECK(!invalid.encode(wire));
    CHECK(!invalid.capture({}, source)); CHECK(!invalid.valid());
    for (size_t offset : {size_t(0), size_t(4), size_t(12), size_t(16), size_t(20), size_t(36)}) {
        auto broken = wire;
        // Bad magic, zero session/map/epoch/id, or zero first-file size.
        const size_t count = offset == 4 || offset == 20 ? 8 : 4;
        std::memset(broken.data() + offset, 0, count);
        CheckpointManifest reject; CHECK(!reject.decode(broken.data(), broken.size())); CHECK(!reject.valid());
    }
    Pair dirty; dirty.files[1] = {1}; CHECK(!parsed.begin_files(dirty) && dirty.files[1].size() == 1);
    // Zero sequence is a valid initial boundary, zero snapshot id is not.
    stamp.base_sequence = 0; CheckpointManifest zero; CHECK(zero.capture(stamp, source));
    std::printf("PASS B1.2 checkpoint: %u checks\n", checks);
}
