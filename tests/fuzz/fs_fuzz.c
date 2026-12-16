#include "fs.h"
#include <assert.h>
#include <stddef.h>
#include <stdint.h>

/* Start from a valid filesystem and apply input as (offset, value) mutations.
   This exercises valid trees as well as malformed snapshot records. */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static uint8_t snapshot[FS_SNAPSHOT_SIZE], exported[FS_SNAPSHOT_SIZE];
    fs_init();
    assert(fs_mkdir("/docs") > 0 && fs_touch("/docs/note") > 0);
    assert(fs_write("/docs/note", "seed") == 0);
    fs_export(snapshot);
    for (size_t i = 0; i + 2 < size; i += 3) {
        size_t pos = ((size_t)data[i] | ((size_t)data[i + 1] << 8)) % FS_SNAPSHOT_SIZE;
        snapshot[pos] = data[i + 2];
    }
    if (fs_snapshot_valid(snapshot)) {
        struct fs_diff diff;
        assert(fs_snapshot_diff(snapshot, &diff) == 0);
        assert((diff.count == 0) == fs_snapshot_matches(snapshot));
        assert(fs_import(snapshot) == 0);
        fs_export(exported);
        assert(fs_snapshot_valid(exported));
    }
    return 0;
}
