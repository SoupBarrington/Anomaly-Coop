#pragma once
#include "coop_snapshot_bundle.h"
namespace coop_world_wire
{
// Sequential transfer: the existing three Pair files followed by CSB2 (index3).
// Any rejection is terminal for this receiver until its owner clears it.
struct BundleReceiver
{
    SnapshotBundleManifest manifest;
    std::vector<byte> baseline;
    bool begun=false,complete=false,failed=false;
    void clear() { *this=BundleReceiver{}; }
    bool reject() { failed=true;return false; }
    bool begin(const coop_world::Scope& scope,const byte* data,size_t size,Pair& pair)
    {
        if (failed || begun) return reject();
        SnapshotBundleManifest parsed;
        if (!scope.valid() || !parsed.decode(data,size) || !(parsed.checkpoint().scope==scope) ||
            !parsed.begin_files(pair)) return reject();
        manifest=parsed;begun=true;return true;
    }
    bool append(const byte* data,size_t size,Pair& pair)
    {
        if (failed || !begun || complete || !data || size<=5 || size>chunk_size+5) return reject();
        if (pair.index<file_count) return pair.append(data,size) || reject();
        if (data[0]!=file_count || read32(data+1)!=baseline.size() ||
            baseline.size()>manifest.baseline_size() || size-5>manifest.baseline_size()-baseline.size()) return reject();
        baseline.insert(baseline.end(),data+5,data+size);return true;
    }
    bool finish(size_t size,Pair& pair)
    {
        if (failed || !begun || complete || baseline.size()!=manifest.baseline_size() ||
            !pair.finish(size) || !manifest.matches(manifest.checkpoint(),pair,baseline)) return reject();
        complete=true;return true;
    }
};
}
