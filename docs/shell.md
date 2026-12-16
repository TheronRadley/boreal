# Shell and VGA interface


The shell has a colored `boreal@tty1:/path$` prompt and an 80x25 VGA text
interface. Up/Down navigate the last eight commands; Tab completes a unique
command name. Editing is currently at the end of a line.

Type `help`, or choose **Command reference** in the dashboard, to open the
three-column command reference. Left/Right switches categories and Up/Down
selects a command. The details panel shows its purpose, syntax, an example and
relevant safety notes. The reference is read-only: Escape returns to the shell,
where you can type the command yourself. `disk format erase`, for example, is
never executed from the reference.

Type `dashboard` for a full-screen, keyboard-driven system panel. Actions are
arranged in two columns; the selected action's description and exact command
appear beneath them, alongside a system overview. Use Up/Down to select an
action, Enter to run it, Tab or Left/Right to switch panes, and Escape to
return to the terminal. In the settings pane, Enter or Up/Down cycles
terminal color themes; the selected theme applies when you return. The prior
terminal screen and cursor position are restored. Themes last for the current
session only. This panel is a command launcher and system overview, **not a
package manager**.

Use `sysmon`, or select **System monitor** in the dashboard, to view a
read-only panel with physical memory, uptime, RAM filesystem usage, and the
kernel log. Up/Down scrolls the log; **R** refreshes its snapshot and returns to
the beginning; Escape returns to the terminal. The values refresh on input,
not continuously. Memory values describe managed physical frames, not disk
space or the separate kernel heap. The in-memory log is lost on restart.

Use `storage`, or select **Storage manager** in the dashboard, for a boxed
snapshot panel. It shows the primary IDE disk, the two verified slots and the
RAM change flag. Press **R** to refresh, **C** to compare RAM with the newest
snapshot, **P** then **0** or **1** to preview a saved slot, **S** to save,
**L** to load the latest available snapshot, or **0** / **1** to load an exact
slot. Previewing validates the selected slot without changing RAM files,
the unsaved flag, or the disk. Use Up/Down and Enter to browse saved folders
and files, Backspace to go to a parent, and Escape to return. Press **D** in
any snapshot directory to see a read-only overview of changes across the whole
saved filesystem and RAM. It lists saved-only entries, RAM-only entries, edited
files, and file/directory type conflicts by absolute path. Descendants are
listed separately; renames appear as a saved-only and a RAM-only path. Use
Up/Down to select, **C** to compare a selected saved file, and Escape or
Backspace to return. Long paths show their tail with an ellipsis. The overview
never changes RAM, the unsaved flag, or disk; it is not a backup.

To compare a saved file with RAM, select it and press **C**. The read-only comparison uses
the same absolute path in RAM (not the shell's current directory), shows a
missing path or directory, and displays saved and RAM bytes side by side.
Red marks differing byte positions; Up/Down scrolls 32 bytes and Escape or
Backspace returns. The first difference and window offsets start at zero.
Dots represent non-printable bytes, including newlines. This is an aligned
byte view, not a line diff: an insertion shifts later byte comparisons. It
does not change RAM, the unsaved flag, or disk, and a match is not a backup.
To recover one saved file, select it and press **R**. Choose a filename (the saved name is
prefilled), review the source and the destination—the shell's current RAM
directory—and confirm with **Y**. An existing name is never overwritten;
directories cannot be restored this way. Recovery creates a RAM file and marks
the filesystem unsaved. It does not write to disk; use **S** in the storage
manager or `disk save` separately to persist it. The snapshot itself is never
modified. Latest loading can fall back to another validated slot after a read
error or failed revalidation; the manager reports the slot and generation
loaded and warns when the newest could not be confirmed. Save and load require
Y/N confirmation; Escape
cancels a confirmation or exits the manager. If both saved generations are
ambiguous, save and automatic load are refused; preview or explicitly load a
slot instead. See the [storage guide](storage.md) for limitations and recovery. Loading is refused while RAM has
unsaved changes. Save first, or return to the shell for the explicit
`disk load ... discard` commands if you intentionally want to lose changes.
A save may replace the older snapshot, and a load replaces all RAM files. A
failed write blocks future saves for this session; the manager shows the warning.
Use **R** and **P** to inspect slots, then **A** and **Y** only if accepting the
risk that a later save replaces a snapshot. Verification or loading alone does
not clear the warning. The shell equivalent is `disk acknowledge risk`; see
[failed-write recovery](storage.md#after-a-failed-write) and its restart limits.
The manager never formats a disk; it only targets the existing primary IDE master and is
not a backup. Refresh to see changes made outside the manager.

Use `files`, or select **Browse files** in the dashboard, to open the boxed
VGA RAM file manager in the shell's current directory. Up/Down selects an item;
Enter opens a directory or a scrollable read-only viewer. Backspace or Left
goes to the parent directory, and Escape returns to the shell. In the viewer,
Up/Down scrolls and Escape or Backspace returns to the browser. File contents
are displayed as text; non-printable bytes are shown as dots.

The browser can also manage RAM files using these keys:

- **E** edits the selected file in the full-screen editor.
- **N** names a new file and opens the editor. No file is created until Ctrl-S.
- **M** creates a directory; **R** renames the selected entry.
- **D** asks for confirmation before deleting a file or empty directory.
- **C** selects a file for copying; **X** selects a file or directory to move.
  Navigate into the destination directory and press **P** to paste there.

Enter accepts a name and Escape cancels the name prompt. New names can contain
spaces, but not slashes or leading/trailing spaces; they are limited to 31
characters. Existing names are never overwritten by creation or rename. These
actions modify **RAM only** and do not change the shell's working directory.
The clipboard is single-use: copying or moving does not overwrite an existing
name, and moving a directory into itself or a descendant is refused. Selecting
X does not remove anything until a successful paste. The clipboard clears after
a successful paste, after other file changes or opening the editor, and when
you leave the browser. Use `disk save` separately to persist changes on a
dedicated formatted disk.

```text
dashboard               open the text-mode system panel
files                   browse and manage RAM files in VGA text mode
storage                 open the keyboard-driven snapshot manager
sysmon                  inspect system information and the kernel log
uptime                  elapsed time from the PIT
mem                     free and managed 4 KiB physical frames
fsinfo                  RAM node counts and total text bytes
selftest                basic frame and kernel heap tests
dmesg                   boot log
run hello               run a built-in ring-3 demonstration
run fault               demonstrate a contained user page fault
example                 create a sample ELF executable in RAM
runelf hello.elf        run the sample after using example
parallel spin hello     run two programs with timer preemption
mkdir notes             create a directory
cd notes                change directory
pwd                     print current directory
write hello Hello world  create or replace a text file
cat hello               read it
cp hello hello-copy      copy a text file without overwriting
mv hello-copy backup    rename or move a file or directory
edit hello              replace it with multiple lines (line editor)
vedit hello             open a file in the full-screen VGA editor
ls                       list the current directory
rm hello                 remove a file or empty directory
```

`vedit <file>` opens an existing text file or starts a new one in a boxed VGA
editor. Arrow keys move the cursor; typing and Enter insert text, and Backspace
or Delete removes text. The view scrolls vertically and horizontally. Ctrl-S
saves to the RAM filesystem; Ctrl-Q quits, asking before discarding unsaved
changes. A new file is not created until it is saved. Files remain limited to
1023 bytes, and saving in the editor does **not** save to disk: run `disk save`
separately when using a dedicated formatted virtual disk. Non-printable bytes
are shown as dots and preserved unless edited. The older `edit` command remains
available for line-by-line replacement.

In `edit`, enter replacement lines and finish with a line containing just `.`;
use `/cancel` on its own line to discard the replacement. `touch` creates an
empty file. Paths may be relative or absolute and support `.` and `..`.
`cp <source> <destination>` copies files only; `mv <source> <destination>`
renames or moves a file or an entire directory tree. The destination is the
full new path, must not already exist, and must not end in a slash. Neither
command overwrites another node; `mv` refuses moves into a directory's own
subtree. These two commands currently accept paths without spaces only.


See [storage and persistence](storage.md) and [user programs](programs.md).
