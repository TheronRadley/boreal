#include "../fs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t before[FS_SNAPSHOT_SIZE], after[FS_SNAPSHOT_SIZE];
static void unchanged(void)
{
    fs_export(after);
    assert(!memcmp(before, after, sizeof(before)));
    assert(!fs_has_unsaved_changes());
}
int main(void)
{
    fs_init();
    assert(fs_mkdir("/alpha") > 0);
    assert(fs_mkdir("/alpha/sub") > 0);
    assert(fs_mkdir("/dest") > 0);
    assert(fs_touch("/alpha/sub/file") > 0);
    assert(fs_write("/alpha/sub/file", "original\ntext") == 0);
    assert(fs_touch("/dest/existing") > 0);
    assert(fs_write("/dest/existing", "protected") == 0);
    assert(fs_cd("/alpha/sub") == 0);
    int original_cwd = fs_cwd();
    fs_mark_saved(); fs_export(before);
    assert(fs_copy(NULL, "/x") < 0);
    assert(fs_copy("file", NULL) < 0);
    assert(fs_copy("/missing", "/x") < 0);
    assert(fs_copy("/alpha", "/copy") < 0);
    assert(fs_copy("file", "/dest/existing") < 0);
    assert(fs_copy("file", "file") < 0);
    assert(fs_copy("file", "/missing/new") < 0);
    assert(fs_copy("file", "/alpha/sub/file/new") < 0);
    assert(fs_copy("file", "/dest/") < 0);
    assert(fs_copy("file", "/dest/12345678901234567890123456789012") < 0);
    assert(fs_move("/", "/newroot") < 0);
    assert(fs_move("/missing", "/new") < 0);
    assert(fs_move("file", "/dest/existing") < 0);
    assert(fs_move("/alpha", "/alpha/sub/cycle") < 0);
    assert(fs_move("/alpha/sub", "/alpha/sub/cycle") < 0);
    assert(fs_move("file", "/dest/") < 0);
    assert(fs_move("file", "/alpha/sub/file/new") < 0);
    assert(fs_move("file", "/alpha/sub/./file") == 0); /* Same node: no-op. */
    assert(fs_cwd() == original_cwd); unchanged();
    assert(fs_copy("file", "/dest/duplicate") == 0 && fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/dest/duplicate")), "original\ntext"));
    assert(fs_write("/dest/duplicate", "changed") == 0);
    assert(!strcmp(fs_read(fs_resolve("file")), "original\ntext"));
    assert(!strcmp(fs_read(fs_resolve("/dest/existing")), "protected"));
    assert(fs_move("/alpha", "/dest/moved") == 0);
    assert(fs_cwd() == original_cwd && fs_resolve("/alpha") < 0);
    assert(fs_resolve("/dest/moved/sub") == original_cwd);
    assert(!strcmp(fs_read(fs_resolve("file")), "original\ntext"));
    assert(fs_move("file", "renamed") == 0);
    assert(fs_resolve("file") < 0);
    assert(!strcmp(fs_read(fs_resolve("/dest/moved/sub/renamed")), "original\ntext"));
    fs_export(before); assert(fs_snapshot_valid(before));
    fs_init(); assert(fs_import(before) == 0);
    assert(!strcmp(fs_read(fs_resolve("/dest/moved/sub/renamed")), "original\ntext"));
    assert(!strcmp(fs_read(fs_resolve("/dest/duplicate")), "changed"));

    /* Moving needs no new node; copying must fail atomically at capacity. */
    fs_init();
    char name[16];
    for (int i = 0; i < FS_MAX_NODES - 1; ++i) {
        snprintf(name, sizeof(name), "/f%02d", i);
        assert(fs_touch(name) > 0);
    }
    assert(fs_write("/f00", "full") == 0);
    fs_mark_saved(); fs_export(before);
    assert(fs_copy("/f00", "/extra") < 0); unchanged();
    assert(fs_move("/f00", "/renamed") == 0);
    assert(fs_has_unsaved_changes() && fs_resolve("/f00") < 0);
    assert(!strcmp(fs_read(fs_resolve("/renamed")), "full"));
    fs_export(after); assert(fs_snapshot_valid(after));
    puts("filesystem copy and move tests passed");
}
