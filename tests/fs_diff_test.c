#include "fs.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint8_t snapshot[FS_SNAPSHOT_SIZE], original[FS_SNAPSHOT_SIZE], before[FS_SNAPSHOT_SIZE], after[FS_SNAPSHOT_SIZE];
static struct fs_diff diff, sentinel;
static const struct fs_diff_entry *find(const char *path)
{
    char actual[FS_PATH_MAX];
    for (unsigned int i = 0; i < diff.count; ++i) {
        const struct fs_diff_entry *e = &diff.entries[i];
        int r = e->saved_node >= 0 ? fs_snapshot_get_path(snapshot, e->saved_node, actual, sizeof(actual)) :
                                     fs_get_path(e->live_node, actual, sizeof(actual));
        assert(r == 0);
        if (!strcmp(path, actual)) return e;
    }
    return NULL;
}
static void expect(const char *path, enum fs_diff_kind kind, int saved, int live)
{
    const struct fs_diff_entry *e = find(path);
    assert(e && e->kind == kind && (e->saved_node >= 0) == saved && (e->live_node >= 0) == live);
}
int main(void)
{
    fs_init();
    assert(fs_mkdir("/docs") > 0 && fs_touch("/docs/a") > 0 && fs_write("/docs/a", "saved") == 0);
    assert(fs_touch("/docs/deleted") > 0 && fs_mkdir("/swap") > 0 && fs_touch("/swap/child") > 0);
    assert(fs_touch("/replace") > 0 && fs_touch("/equal") > 0 && fs_write("/equal", "same") == 0);
    fs_export(snapshot); memcpy(original, snapshot, sizeof(snapshot));
    assert(fs_snapshot_diff(snapshot, &diff) == 0 && diff.count == 0);
    assert(fs_write("/docs/a", "RAM") == 0 && fs_remove("/docs/deleted") == 0);
    assert(fs_remove("/swap/child") == 0 && fs_remove("/swap") == 0 && fs_touch("/swap") > 0);
    assert(fs_remove("/replace") == 0 && fs_mkdir("/replace") > 0 && fs_touch("/replace/child") > 0);
    assert(fs_mkdir("/newdir") > 0 && fs_touch("/newdir/newfile") > 0);
    assert(fs_cd("/docs") == 0); fs_mark_saved();
    int cwd = fs_cwd(); fs_export(before);
    assert(fs_snapshot_diff(snapshot, &diff) == 0 && diff.count == 8);
    expect("/docs/a", FS_DIFF_CHANGED, 1, 1);
    expect("/docs/deleted", FS_DIFF_SAVED_ONLY, 1, 0);
    expect("/swap", FS_DIFF_TYPE, 1, 1);
    expect("/swap/child", FS_DIFF_SAVED_ONLY, 1, 0);
    expect("/replace", FS_DIFF_TYPE, 1, 1);
    expect("/replace/child", FS_DIFF_RAM_ONLY, 0, 1);
    expect("/newdir", FS_DIFF_RAM_ONLY, 0, 1);
    expect("/newdir/newfile", FS_DIFF_RAM_ONLY, 0, 1);
    assert(!find("/equal"));
    fs_export(after); assert(!memcmp(before, after, sizeof(before)) && !memcmp(snapshot, original, sizeof(snapshot)));
    assert(fs_cwd() == cwd && !fs_has_unsaved_changes());
    memset(&diff, 0xa5, sizeof(diff)); sentinel = diff;
    snapshot[0] = 0;
    assert(fs_snapshot_diff(snapshot, &diff) < 0 && !memcmp(&diff, &sentinel, sizeof(diff)));
    assert(fs_snapshot_diff(NULL, &diff) < 0 && fs_snapshot_diff(original, NULL) < 0);
    assert(!memcmp(&diff, &sentinel, sizeof(diff)) && fs_cwd() == cwd && !fs_has_unsaved_changes());
    /* Different allocation order must not be reported as a difference. */
    fs_init(); assert(fs_touch("/one") > 0 && fs_touch("/two") > 0); fs_export(snapshot);
    fs_init(); assert(fs_touch("/two") > 0 && fs_touch("/one") > 0);
    assert(fs_snapshot_diff(snapshot, &diff) == 0 && diff.count == 0);
    /* Maximum size: 31 saved-only and 31 RAM-only entries. */
    fs_init();
    for (int i = 0; i < FS_MAX_NODES - 1; ++i) {
        char name[16]; snprintf(name, sizeof(name), "/s%02d", i); assert(fs_touch(name) > 0);
    }
    fs_export(snapshot); fs_init();
    for (int i = 0; i < FS_MAX_NODES - 1; ++i) {
        char name[16]; snprintf(name, sizeof(name), "/r%02d", i); assert(fs_touch(name) > 0);
    }
    fs_export(before); assert(fs_snapshot_diff(snapshot, &diff) == 0 && diff.count == FS_DIFF_MAX);
    for (unsigned int i = 0; i < diff.count; ++i)
        assert(diff.entries[i].kind == (i < FS_MAX_NODES - 1 ? FS_DIFF_SAVED_ONLY : FS_DIFF_RAM_ONLY));
    fs_export(after); assert(!memcmp(before, after, sizeof(before)) && fs_has_unsaved_changes());
    puts("Snapshot difference classification and no-mutation tests passed");
    return 0;
}
