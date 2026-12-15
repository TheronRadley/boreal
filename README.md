# Boreal

Boreal is an experimental 32-bit x86 hobby kernel. It boots with GRUB
(Multiboot 1), uses VGA text mode, and has an interrupt-driven PS/2 shell.
It is not a secure or general-purpose operating system.

## Trying it on Windows

The GitHub Actions **Build Boreal ISO** workflow uploads a `boreal-iso`
artifact on each push. Download it from the workflow run, unzip it, and attach
`boreal.iso` as an optical disk in VirtualBox. Select an Other (32-bit) guest,
leave EFI disabled, and boot from the optical drive. You do not need WSL to run
an ISO built by GitHub. Artifacts may expire according to repository settings.

## Project layout

```text
boreal.iso             Latest successfully built bootable image (project root)
boot/                  GRUB configuration and kernel linker script
include/               Freestanding kernel headers
kernel/arch/x86/       x86 boot, interrupts, paging, timer and task setup
kernel/core/           Kernel entry and shared low-level code
kernel/drivers/        IDE, keyboard and VGA drivers
kernel/fs/             RAM filesystem and disk snapshots
kernel/mm/             Physical memory management
kernel/program/        User programs and ELF support
kernel/ui/             VGA dashboard, shell, browser and editor
examples/              Example user programs
tests/                 Host unit tests and QEMU smoke tests
tools/                 Development helpers
build/                 Generated objects and ISO staging (not tracked)
.github/workflows/     Automated build, testing and ISO publishing
```

## Build and test

On Debian/Ubuntu install `build-essential gcc-multilib nasm grub-pc-bin
grub-common xorriso mtools` (and `qemu-system-x86` for the smoke test), then:

```sh
make                 # build or update the root boreal.iso
make iso             # same, rebuild only when its inputs change
make watch-iso       # keep rebuilding after source edits; Ctrl-C stops watching
make test            # native host unit tests
make run             # rebuild if necessary, then boot in QEMU
python3 tests/qemu_smoke.py         # headless boot without a disk
python3 tests/qemu_smoke.py --disk  # also exercise a disposable virtual disk
make clean           # remove intermediates, keep boreal.iso
make distclean       # also remove boreal.iso
```

The Makefile uses an `i686-elf` cross-toolchain when available, otherwise GCC
and binutils with 32-bit flags. `make test` uses a native host C compiler. Local
automatic rebuilding happens only while `make watch-iso` is running; otherwise
run `make` after editing. A failed build leaves the previous ISO in place, so
it may be stale until a successful rebuild.

On each branch push, GitHub Actions builds and tests the current source, uploads
an ISO artifact, and commits the resulting root `boreal.iso` back to the same
branch. This requires Actions to have **contents write** permission and the
branch to allow the bot to push. If the branch advances during a build, that
run skips publishing instead of overwriting newer work; the later push triggers
its own build. Pull the bot's ISO commit before pushing further changes. A
failed build or blocked bot push means the checked-in ISO can be older than the
source; consult the workflow run before using it. Windows users can still use
the downloadable Actions artifact without WSL.

## Shell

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
and files, Backspace to go to a parent, and Escape to return. To compare a
saved file with RAM, select it and press **C**. The read-only comparison uses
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
modified. Latest loading can fall back to another valid slot after a read error. Save and load require Y/N confirmation; Escape
cancels a confirmation or exits the manager. Loading is refused while RAM has
unsaved changes. Save first, or return to the shell for the explicit
`disk load ... discard` commands if you intentionally want to lose changes.
A save may replace the older snapshot, and a load replaces all RAM files. The
manager never formats a disk; it only targets the existing primary IDE master and is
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

### Experimental user programs

`run hello` enters a tiny built-in program in x86 ring 3 and returns to the
shell. `run badptr`, `run boundary`, `run segments`, `run fault`, `run wcode`,
`run io`, and `run spin` demonstrate syscall validation, exception handling,
segment handling, write protection, privileged-instruction trapping, and the
approximately three-second watchdog. The fault and timeout examples are
expected to stop with a diagnostic, not crash the kernel.

`runhex <file>` loads a text file containing hexadecimal x86 machine-code
bytes as a flat user image. For example:

```text
write demo 31c031dbcd80
runhex demo
```

That image executes `xor eax,eax; xor ebx,ebx; int 0x80` and exits with status
zero. The file can contain whitespace between hex digits. This is **not ELF**:
the image loads at `0x80000000`, occupies at most one 4 KiB read-only code
page, starts at its first byte, and has one writable stack page at
`0x80001000` (initial ESP `0x80002000`). General registers start at zero.
The current filesystem's text-size limit constrains practical program size.

A limited static ELF32 loader is also available:

```text
example
runelf hello.elf
```

`example` creates a hex-encoded ELF sample in the current RAM directory and
never overwrites an existing `hello.elf`. `runelf <file>` decodes a text file
of hexadecimal bytes, validates its ELF headers, and runs it. It supports only
little-endian i386 ET_EXEC files with one read/execute PT_LOAD contained in
the code page and an optional read/write PT_LOAD contained in the data page at
`0x80002000`. The entry point must lie in file-backed code. Data beyond the
file size up to the segment memory size is zero-filled. Dynamic linking,
interpreters, TLS, relocations, extra load segments, and executable stacks are
not supported. Common system ELF binaries will not work.

The experimental `int 0x80` ABI uses these calls:

- `eax=0`: exit with status in `ebx`.
- `eax=1`: write up to 512 bytes from user-readable `ebx`, length in `ecx`.
- `eax=2`: return the current PIT tick counter.
- `eax=3`: read the beginning of a RAM filesystem text file. `ebx` points to a
  null-terminated path of at most 127 bytes, `ecx` to a writable user buffer,
  and `edx` is its capacity (at most 512). Returns the bytes copied; it does
  not append a null terminator or maintain a file offset.

Write and file-read return a byte count, or `0xffffffff` on invalid arguments;
unknown calls also return `0xffffffff`. File reads use the shell's current
working directory, have no permissions, and can access any existing RAM file.
`parallel <first> <second>` runs two built-in programs, two supported
hex-encoded ELF files, or one of each. For example, after `example`, try:

```text
parallel spin hello.elf
```

A PIT-driven round-robin scheduler switches between the two user tasks every
five timer ticks. Each task gets its own page directory and approximately three
seconds of user-mode CPU ticks before the watchdog stops it. If one task exits
or faults, the other continues. The shell waits until both finish; there are no
background jobs or process-management commands. x87/FPU and SIMD are disabled
because their state is not yet saved across task switches. This is a prototype,
**not a hardened security boundary**; use only trusted code in a disposable VM.

### Saving files to a virtual disk

Files live in RAM by default. To keep them, attach a **new, empty, dedicated
virtual disk** as the **primary master** on a legacy IDE controller. The CD/ISO
must use another IDE position. AHCI, SATA, NVMe, USB disks, and real hardware
are not supported. A 16 MiB virtual disk is sufficient; Boreal currently uses
only the first 137 sectors. In VirtualBox, add an IDE controller in the VM's
Storage settings, attach the new virtual disk at IDE primary master, and place
the ISO at IDE secondary master. Leave EFI disabled.

**Never attach a host physical disk or any disk containing data you need.**
`disk format erase` overwrites sector 0 and snapshot headers on the primary
IDE master, destroying its partition/boot metadata and Boreal snapshots.
There is no undo and no protection from choosing the wrong disk.

```text
disk status             # inspect disk and RAM change status; never writes
disk verify             # read-only validation of both snapshot slots
disk compare            # compare RAM files with newest valid snapshot
disk load 0             # explicitly load valid slot 0 into RAM
disk format erase       # DESTRUCTIVE: initialize the dedicated virtual disk
mkdir notes
write notes/hello hello
disk save               # explicitly save the entire RAM filesystem
```

After a restart the filesystem begins empty; run `disk load` to replace the RAM
filesystem with the last valid saved snapshot. Boreal tracks RAM filesystem
changes and refuses `disk load` when they are unsaved. Use `disk save` first,
or explicitly run `disk load discard` to replace and lose those changes.
`disk status` and the dashboard show the change flag. The flag is conservative:
undoing a change does not clear it, and formatting marks RAM unsaved even if
formatting fails. It clears only after a successful save or load (and starts
clear at boot). A clear flag does **not** prove a disk backup exists, especially
just after boot. `reboot` and `halt` also refuse while RAM changes are unsaved;
use `disk save` first or explicitly run `reboot discard` / `halt discard` to
lose them. A VM reset, power loss, or host shutdown bypasses these protections.
Unformatted disks are never written by `disk save`.

The disk format has two checksummed snapshot slots so an interrupted save can
leave the previous valid snapshot available. On save, Boreal reads back the
invalidated slot header, byte-checks the flushed payload before committing it,
and validates the published snapshot again before clearing the unsaved flag.
A failed verification reports an I/O error and leaves RAM marked unsaved; the
disk may still contain a valid new snapshot if the failure occurred after the
commit. Read-back depends on the device reporting data and flushes honestly and
does not guarantee survival of power loss or hardware failure. `disk verify` reads and validates
both slots without loading, changing RAM files, or writing to disk. It reports
valid generations, invalid or empty slots, and read errors; if a slot cannot be
read, the newest slot cannot be determined. This check is not a backup and does
not repair data or guarantee future disk reliability. `disk compare` validates
both slots, then compares the newest valid snapshot's directory tree, names and
file contents with RAM. It does not write, load, or change the RAM change flag;
node allocation order and the current directory do not affect the comparison.
The command fails if either slot cannot be read, if there is no valid snapshot,
or if the selected snapshot becomes invalid or its generation changes during the check. A match is not a backup
or a guarantee of future reliability. The dashboard also provides this read-only
action. To recover a specific version, inspect `disk verify` and run `disk load 0` or `disk load 1`; these
validate that exact slot and never fall back to the other one. If RAM has
unsaved changes, save first or explicitly use `disk load 0 discard` (or
`disk load 1 discard`). Loading never writes to disk. After loading an older
slot, a normal `disk load` or restart followed by `disk load` still selects
the newest valid slot; explicitly `disk save` the recovered contents if you
want them to become the newest snapshot. Only two slots are retained and later
saves overwrite the older slot. Snapshot recovery is
experimental and best-effort, not a guarantee against power loss or faulty
storage. Back up anything important outside Boreal.

The IDE driver polls with a five-second PIT-based timeout per operation, plus
a finite fallback if timer interrupts stop. When an ATA polling failure is
available, disk errors show the operation, timeout or status failure, and the
last status byte to aid diagnosis. A timeout does not prove which layer failed,
and these checks do not make experimental persistence reliable.

`fsinfo` and the dashboard's RAM node count report in-memory usage, not free
space on the virtual disk. The file manager shows each selected file's length.

The filesystem is bounded to 32 nodes including root, 31 characters per name,
and 1023 bytes per file. Its on-disk format is Boreal-specific, not FAT or ext,
and is not directly readable by Windows.

## Architecture and limitations

- Multiboot memory-map discovery and a 4 KiB physical-frame allocator manage
  usable RAM below 128 MiB, reserving the kernel, boot data, and modules. The
  fixed 64 KiB kernel heap is separate; neither allocator is interrupt-safe.
- A 100 Hz PIT timer drives the uptime counter (which wraps after roughly
  497 days). CPU exceptions display the error code and registers; page faults
  also display CR2. A small in-memory boot log is available via `dmesg`.
- Paging identity maps the first 128 MiB as supervisor-only (except page zero).
  Up to two foreground user tasks run in ring 3 with separate page directories,
  user code/stack pages, a shared TSS kernel interrupt stack, and a small
  `int 0x80` ABI. A timer-driven scheduler switches their register contexts
  and address spaces; it does not preempt kernel code or support background
  jobs. There are no users/permissions, the ELF loader handles only a small
  subset, and x87/SIMD are disabled. Non-PAE x86 has no NX protection here;
  this is not a hardened security boundary.
- The disk driver supports only a legacy IDE primary master with 512-byte
  sectors; persistence is explicit snapshot save/load, not automatic. There
  is no installer, saved system settings, networking, USB, sound, or graphical
  desktop. The shell's editor and
  filesystem are intentionally minimal. Keyboard support assumes PS/2 set 1.
- BIOS/legacy VGA and GRUB boot are targeted; UEFI boot and physical hardware
  compatibility are not established. Test in a virtual machine first.

Future work should strengthen the block/filesystem layer and extend scheduling,
syscalls, ELF support, and application/process management.
Only after those foundations are tested should networking, a desktop, broader
hardware support, and installation features be built on top.
