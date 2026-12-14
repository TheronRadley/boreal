#include "../fs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int listed;
static void entry(const char *name, int dir)
{
    if (!strcmp(name, "notes") && dir) ++listed;
}
int main(void)
{
    fs_init();
    assert(fs_resolve("/") == 0 && !fs_has_unsaved_changes());
    assert(fs_mkdir("/notes") > 0 && fs_has_unsaved_changes());
    fs_mark_saved();
    assert(fs_mkdir("/notes") < 0 && !fs_has_unsaved_changes());
    assert(fs_touch("/notes/a") > 0 && fs_has_unsaved_changes());
    fs_mark_saved();
    assert(fs_touch("/notes/a") > 0 && !fs_has_unsaved_changes());
    assert(fs_write("/notes/a", "") == 0 && !fs_has_unsaved_changes());
    assert(fs_write("/notes/a", "hello") == 0 && fs_has_unsaved_changes());
    fs_mark_saved();
    assert(fs_write("/notes/a", "hello") == 0 && !fs_has_unsaved_changes());
    assert(fs_remove("/notes") < 0 && !fs_has_unsaved_changes());
    assert(fs_mkdir("/notes") < 0);
    assert(!strcmp(fs_read(fs_resolve("/notes/a")), "hello"));
    assert(fs_resolve("/notes/a/") < 0);
    assert(fs_resolve("/notes/a/..") < 0);
    assert(fs_cd("/notes") == 0);
    assert(fs_resolve("../notes/./a") >= 0);
    assert(fs_mkdir("../notes/sub") > 0);
    assert(fs_touch("sub/../b") > 0);
    assert(fs_remove(".") < 0);
    assert(fs_remove("/") < 0);
    assert(fs_remove("../notes") < 0);
    assert(fs_cd("/") == 0);
    int notes = fs_resolve("/notes"), a = fs_resolve("/notes/a");
    assert(fs_child_at(0, 0) == notes && fs_child_at(0, 1) == -1);
    assert(fs_child_at(notes, 0) == a);
    assert(fs_child_at(notes, 1) == fs_resolve("/notes/sub"));
    assert(fs_child_at(notes, 2) == fs_resolve("/notes/b"));
    assert(fs_child_at(notes, 3) == -1);
    assert(fs_child_at(-1, 0) == -1 && fs_child_at(a, 0) == -1);
    assert(fs_child_at(0, (unsigned int)-1) == -1);
    fs_list(0, entry); assert(listed == 1);
    assert(fs_remove("/notes/a") == 0);
    assert(fs_child_at(notes, 0) == fs_resolve("/notes/sub"));
    assert(fs_remove("/notes/b") == 0);
    assert(fs_remove("/notes/sub") == 0);
    assert(fs_remove("/notes") == 0);
    assert(fs_resolve("/notes") < 0);
    assert(fs_mkdir("12345678901234567890123456789012") < 0);
    assert(fs_touch("1234567890123456789012345678901") > 0);
    char large[FS_FILE_MAX + 2]; memset(large, 'x', sizeof(large)); large[sizeof(large)-1] = 0;
    assert(fs_write("1234567890123456789012345678901", large) < 0);
    large[FS_FILE_MAX] = 0;
    assert(fs_write("1234567890123456789012345678901", large) == 0);
    puts("filesystem tests passed");
}
