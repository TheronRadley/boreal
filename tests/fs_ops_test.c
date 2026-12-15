#include "fs.h"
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
    struct fs_usage usage;
    fs_get_usage(&usage);
    assert(usage.nodes == 1 && usage.directories == 1 && usage.files == 0 && usage.text_bytes == 0);
    fs_get_usage(NULL);
    assert(fs_mkdir("/alpha") > 0);
    assert(fs_mkdir("/alpha/sub") > 0);
    assert(fs_mkdir("/dest") > 0);
    assert(fs_touch("/alpha/sub/file") > 0);
    assert(fs_write("/alpha/sub/file", "original\ntext") == 0);
    assert(fs_touch("/dest/existing") > 0);
    assert(fs_write("/dest/existing", "protected") == 0);
    fs_get_usage(&usage);
    assert(usage.nodes == 6 && usage.directories == 4 && usage.files == 2);
    assert(usage.text_bytes == strlen("original\ntext") + strlen("protected"));
    assert(fs_cd("/alpha/sub") == 0);
    int original_cwd = fs_cwd();
    char path[FS_PATH_MAX];
    assert(fs_get_path(0, path, sizeof(path)) == 0 && !strcmp(path, "/"));
    assert(fs_get_path(original_cwd, path, sizeof(path)) == 0 && !strcmp(path, "/alpha/sub"));
    assert(fs_get_path(fs_resolve("file"), path, sizeof(path)) == 0 && !strcmp(path, "/alpha/sub/file"));
    strcpy(path, "unchanged");
    assert(fs_get_path(original_cwd, path, 10) < 0 && !strcmp(path, "unchanged"));
    assert(fs_get_path(-1, path, sizeof(path)) < 0 && !strcmp(path, "unchanged"));
    assert(fs_get_path(FS_MAX_NODES, path, sizeof(path)) < 0);
    assert(fs_get_path(0, NULL, 2) < 0 && fs_get_path(0, path, 1) < 0);
    assert(fs_get_path(0, path, 2) == 0 && !strcmp(path, "/"));
    fs_mark_saved(); fs_export(before);
    assert(fs_snapshot_valid(before));
    int alpha = fs_snapshot_child_at(before, 0, 0);
    int sub = fs_snapshot_child_at(before, alpha, 0);
    int saved_file = fs_snapshot_child_at(before, sub, 0);
    assert(fs_snapshot_is_dir(before, alpha) && fs_snapshot_is_dir(before, sub));
    assert(!fs_snapshot_is_dir(before, saved_file));
    assert(!strcmp(fs_snapshot_name(before, alpha), "alpha"));
    assert(!strcmp(fs_snapshot_read(before, saved_file), "original\ntext"));
    assert(fs_snapshot_parent_node(before, saved_file) == sub);
    assert(fs_snapshot_child_at(before, saved_file, 0) < 0);
    assert(fs_snapshot_child_at(before, sub, 1) < 0);
    assert(fs_snapshot_read(before, sub) == NULL && fs_snapshot_parent_node(before, -1) == -1);
    assert(fs_snapshot_get_path(before, saved_file, path, sizeof(path)) == 0);
    assert(!strcmp(path, "/alpha/sub/file"));
    strcpy(path, "unchanged");
    assert(fs_snapshot_get_path(before, saved_file, path, 5) < 0 && !strcmp(path, "unchanged"));
    assert(fs_snapshot_get_path(before, 0, path, 2) == 0 && !strcmp(path, "/"));
    assert(fs_cwd() == original_cwd); unchanged();
    /* Individual recovery is atomic, never overwrites, and preserves cwd. */
    assert(fs_restore_snapshot_file(NULL, saved_file, "/dest/backup") < 0); unchanged();
    assert(fs_restore_snapshot_file(before, -1, "/dest/backup") < 0); unchanged();
    assert(fs_restore_snapshot_file(before, sub, "/dest/backup") < 0); unchanged();
    assert(fs_restore_snapshot_file(before, saved_file, NULL) < 0); unchanged();
    assert(fs_restore_snapshot_file(before, saved_file, "/dest/existing") < 0); unchanged();
    assert(fs_restore_snapshot_file(before, saved_file, "/alpha") < 0); unchanged();
    assert(fs_restore_snapshot_file(before, saved_file, "/missing/file") < 0); unchanged();
    memcpy(after, before, sizeof(after)); after[0] = 0;
    assert(fs_restore_snapshot_file(after, saved_file, "/dest/backup") < 0); unchanged();
    assert(fs_restore_snapshot_file(before, saved_file, "/dest/backup note") == 0);
    assert(fs_cwd() == original_cwd && fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/dest/backup note")), "original\ntext"));
    assert(!strcmp(fs_read(fs_resolve("/dest/existing")), "protected"));
    assert(fs_remove("/dest/backup note") == 0); fs_mark_saved(); unchanged();
    char maximum[FS_FILE_MAX + 1]; memset(maximum, 'q', FS_FILE_MAX); maximum[FS_FILE_MAX] = 0;
    assert(fs_touch("/dest/maximum") > 0 && fs_write("/dest/maximum", maximum) == 0);
    int max_node = fs_resolve("/dest/maximum"); fs_export(after);
    assert(fs_restore_snapshot_file(after, max_node, "/dest/maximum-copy") == 0);
    assert(!strcmp(fs_read(fs_resolve("/dest/maximum-copy")), maximum));
    assert(fs_remove("/dest/maximum") == 0 && fs_remove("/dest/maximum-copy") == 0);
    fs_mark_saved(); unchanged();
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
    fs_get_usage(&usage);
    assert(usage.nodes == 7 && usage.files == 3 && usage.directories == 4);
    assert(usage.text_bytes == 2 * strlen("original\ntext") + strlen("protected"));
    assert(!strcmp(fs_read(fs_resolve("/dest/duplicate")), "original\ntext"));
    assert(fs_write("/dest/duplicate", "changed") == 0);
    assert(!strcmp(fs_read(fs_resolve("file")), "original\ntext"));
    assert(!strcmp(fs_read(fs_resolve("/dest/existing")), "protected"));
    assert(fs_move("/alpha", "/dest/moved") == 0);
    assert(fs_cwd() == original_cwd && fs_resolve("/alpha") < 0);
    assert(fs_resolve("/dest/moved/sub") == original_cwd);
    assert(fs_get_path(original_cwd, path, sizeof(path)) == 0 && !strcmp(path, "/dest/moved/sub"));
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
    fs_get_usage(&usage);
    assert(usage.nodes == FS_MAX_NODES && usage.files == FS_MAX_NODES - 1 && usage.directories == 1);
    assert(usage.text_bytes == 4 && !fs_has_unsaved_changes());
    assert(fs_copy("/f00", "/extra") < 0); unchanged();
    assert(fs_restore_snapshot_file(before, fs_snapshot_child_at(before, 0, 0), "/extra") < 0); unchanged();
    assert(fs_move("/f00", "/renamed") == 0);
    assert(fs_has_unsaved_changes() && fs_resolve("/f00") < 0);
    assert(!strcmp(fs_read(fs_resolve("/renamed")), "full"));
    fs_export(after); assert(fs_snapshot_valid(after));
    /* Deepest permitted path is built without truncation or buffer writes on failure. */
    fs_init();
    char component[FS_NAME_MAX + 1];
    memset(component, 'x', FS_NAME_MAX); component[FS_NAME_MAX] = 0;
    for (int i = 0; i < FS_MAX_NODES - 1; ++i) {
        assert(fs_mkdir(component) > 0);
        assert(fs_cd(component) == 0);
    }
    assert(fs_get_path(fs_cwd(), path, sizeof(path)) == 0);
    size_t full_length = strlen(path);
    assert(full_length == (FS_MAX_NODES - 1) * (FS_NAME_MAX + 1));
    char exact[FS_PATH_MAX]; memset(exact, 'z', sizeof(exact));
    assert(fs_get_path(fs_cwd(), exact, full_length) < 0 && exact[0] == 'z');
    assert(fs_get_path(fs_cwd(), exact, full_length + 1) == 0 && !strcmp(path, exact));
    puts("filesystem copy and move tests passed");
}
