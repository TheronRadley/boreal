#include "../browser.h"
#include "../editor.h"
#include "../fs.h"
#include "../keyboard.h"
#include "../vga.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char *keys;
static unsigned int key_index, captures, restores, hide_calls, show_calls, edit_calls;
static int edit_cancel;
static char last_path[FS_PATH_MAX];

char keyboard_getchar(void)
{
    char c = keys[key_index++];
    assert(c); /* Every scripted interaction must terminate with Escape. */
    return c;
}
void vga_draw_cell(unsigned int x, unsigned int y, char c, uint8_t fg, uint8_t bg)
{ (void)x; (void)y; (void)c; (void)fg; (void)bg; }
void vga_capture(struct vga_snapshot *s) { (void)s; ++captures; }
void vga_restore(const struct vga_snapshot *s) { (void)s; ++restores; }
void vga_cursor_visible(int visible) { if (visible) ++show_calls; else ++hide_calls; }
void editor_run(const char *path)
{
    ++edit_calls;
    assert(strlen(path) < sizeof(last_path)); strcpy(last_path, path);
    if (!edit_cancel) {
        assert(fs_touch(path) > 0);
        assert(fs_write(path, "edited") == 0);
    }
    vga_cursor_visible(1); /* Real editor restores the visible shell cursor. */
}
static void run(const char *script)
{
    keys = script; key_index = 0;
    browser_run();
    assert(keys[key_index] == 0);
}
int main(void)
{
    fs_init();
    assert(fs_mkdir("/vault") > 0);
    assert(fs_touch("/vault/note") > 0);
    assert(fs_write("/vault/note", "original") == 0);
    int cwd = fs_cwd();
    run("\n"             /* Open vault. */
        "e"               /* Edit its existing file. */
        "na b\n"          /* New file with a space. */
        "rrenamed\n"      /* Rename the selected new file. */
        "mfolder\n"       /* Create an empty directory. */
        "dy"              /* Delete directory. */
        "dn"              /* Cancel deletion of selected file. */
        "dy"              /* Confirm deletion. */
        "\033");
    assert(edit_calls == 2 && !strcmp(last_path, "/vault/a b"));
    assert(!strcmp(fs_read(fs_resolve("/vault/note")), "edited"));
    assert(fs_resolve("/vault/renamed") < 0 && fs_resolve("/vault/folder") < 0);
    assert(fs_cwd() == cwd && fs_has_unsaved_changes());
    assert(captures == 1 && restores == 1 && hide_calls == 3 && show_calls == 3);

    /* Cancelling a new editor does not create anything; invalid or existing
       names, nonempty deletion, and rename collisions leave RAM unchanged. */
    edit_cancel = 1;
    assert(fs_touch("/vault/existing") > 0);
    fs_mark_saved();
    run("\n" "nghost\n" "nnote\n" "rexisting\n" "\b" "dy" "\033");
    assert(!strcmp(last_path, "/vault/ghost") && fs_resolve("/vault/ghost") < 0);
    assert(!fs_has_unsaved_changes() && fs_resolve("/vault/note") >= 0);
    assert(fs_resolve("/vault") >= 0 && fs_cwd() == cwd);

    /* A full filesystem cannot create another node via the browser. */
    fs_init(); char name[16];
    for (int i = 0; i < FS_MAX_NODES - 1; ++i) {
        snprintf(name, sizeof(name), "/f%02d", i); assert(fs_touch(name) > 0);
    }
    fs_mark_saved();
    run("moverflow\n\033");
    assert(fs_resolve("/overflow") < 0 && !fs_has_unsaved_changes());
    /* Clipboard copies files between directories without overwriting. */
    fs_init();
    assert(fs_mkdir("/a") > 0 && fs_mkdir("/b") > 0);
    assert(fs_touch("/a/doc") > 0 && fs_write("/a/doc", "source") == 0);
    assert(fs_touch("/b/doc") > 0 && fs_write("/b/doc", "protected") == 0);
    assert(fs_mkdir("/a/sub") > 0);
    fs_mark_saved();
    run("\n" "c" "\b" "\201" "\n" "p" "\033");
    assert(!fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/b/doc")), "protected"));
    assert(fs_remove("/b/doc") == 0);
    fs_mark_saved();
    run("\n" "c" "\b" "\201" "\n" "pp" "\033");
    assert(fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/a/doc")), "source"));
    assert(!strcmp(fs_read(fs_resolve("/b/doc")), "source"));
    /* Move the subdirectory; cutting is non-destructive until pasting. */
    run("\n" "\201" "x" "\b" "\201" "\n" "p" "\033");
    assert(fs_resolve("/a/sub") < 0 && fs_is_dir(fs_resolve("/b/sub")));
    /* Editing invalidates a pending clipboard entry, even if edit is cancelled. */
    edit_cancel = 1;
    assert(fs_remove("/b/doc") == 0);
    fs_mark_saved();
    run("\n" "c" "e" "\b" "\201" "\n" "p" "\033");
    assert(fs_resolve("/b/doc") < 0 && !fs_has_unsaved_changes());
    /* A directory cannot be copied or moved into its own subtree. */
    fs_init(); assert(fs_mkdir("/tree") > 0 && fs_mkdir("/tree/child") > 0);
    fs_mark_saved();
    run("c" "x" "\n" "\n" "p" "\033");
    assert(fs_is_dir(fs_resolve("/tree/child")) && !fs_has_unsaved_changes());
    /* A full filesystem does not create a partial copy. */
    fs_init(); assert(fs_mkdir("/dest") > 0);
    for (int i = 0; i < FS_MAX_NODES - 2; ++i) {
        snprintf(name, sizeof(name), "/f%02d", i); assert(fs_touch(name) > 0);
    }
    fs_mark_saved();
    run("\201" "c" "\200" "\n" "p" "\033");
    assert(fs_resolve("/dest/f00") < 0 && !fs_has_unsaved_changes());
    puts("VGA file manager interaction tests passed");
}
