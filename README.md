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

## Build and test

On Debian/Ubuntu install `build-essential gcc-multilib nasm grub-pc-bin
grub-common xorriso mtools` (and `qemu-system-x86` for the smoke test), then:

```sh
make                 # freestanding 32-bit kernel: boreal.bin
make test            # host filesystem unit tests
make iso             # GRUB bootable boreal.iso
make run             # boot the ISO in QEMU with a display
python3 tests/qemu_smoke.py  # automated headless ISO boot and shell tests
```

The Makefile uses an `i686-elf` cross-toolchain when available, otherwise GCC
and binutils with 32-bit flags. `make test` uses a native host C compiler.

## Shell

Type `help` for the complete list. Up/Down navigate the last eight commands;
Tab completes a unique command name. Editing is currently at the end of a line.

```text
uptime                  elapsed time from the PIT
mem                     free and managed 4 KiB physical frames
selftest                basic frame and kernel heap tests
dmesg                   boot log
run hello               run a built-in ring-3 demonstration
run fault               demonstrate a contained user page fault
mkdir notes             create a directory
cd notes                change directory
pwd                     print current directory
write hello Hello world  create or replace a text file
cat hello               read it
edit hello              replace it with multiple lines
ls                       list the current directory
rm hello                 remove a file or empty directory
```

In `edit`, enter replacement lines and finish with a line containing just `.`;
use `/cancel` on its own line to discard the replacement. `touch` creates an
empty file. Paths may be relative or absolute and support `.` and `..`.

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

The experimental `int 0x80` ABI offers only `eax=0` (exit, status in `ebx`)
and `eax=1` (write up to 512 bytes from user-readable `ebx`, length in `ecx`;
returns the count in `eax`, or `0xffffffff` for invalid arguments). Unknown
calls return `0xffffffff`. The shell waits for the single foreground program;
there are no other processes, file syscalls, or background execution. Programs
that fault or exceed the watchdog return to the shell. This is a prototype,
not a hardened security boundary; use only trusted code in a disposable VM.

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
disk status             # inspect disk availability; never writes
disk format erase       # DESTRUCTIVE: initialize the dedicated virtual disk
mkdir notes
write notes/hello hello
disk save               # explicitly save the entire RAM filesystem
```

After a restart the filesystem begins empty; run `disk load` to replace the RAM
filesystem with the last valid saved snapshot. Unsaved changes are lost on
reboot and are overwritten by `disk load`. Unformatted disks are never written
by `disk save`. The disk format has two checksummed snapshot slots so an
interrupted save can leave the previous valid snapshot available. This is an
experimental best-effort recovery mechanism, not a guarantee against power
loss or faulty storage. Back up anything important outside Boreal.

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
  A single foreground user program can run in ring 3 with user-accessible code
  and stack pages, a TSS kernel interrupt stack, and two `int 0x80` calls.
  These mappings are removed on exit; there is no per-process page directory,
  multitasking, full executable format, or users/permissions. Non-PAE x86 has
  no NX protection here, and the system is not a hardened security boundary.
- The disk driver supports only a legacy IDE primary master with 512-byte
  sectors; persistence is explicit snapshot save/load, not automatic. There
  is no installer, saved system settings, networking, USB, sound, or graphical
  desktop. The shell's editor and
  filesystem are intentionally minimal. Keyboard support assumes PS/2 set 1.
- BIOS/legacy VGA and GRUB boot are targeted; UEFI boot and physical hardware
  compatibility are not established. Test in a virtual machine first.

Future work should strengthen the block/filesystem layer and add separate
address spaces, preemptive scheduling, richer syscalls, and an ELF loader.
Only after those foundations are tested should networking, a desktop, broader
hardware support, and installation features be built on top.
