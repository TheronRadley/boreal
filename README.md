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
- Supervisor-only paging identity maps the first 128 MiB (except page zero);
  a kernel mapping API can map pages above 1 GiB. There are no separate address
  spaces, user mode, process scheduler, executable loader, syscall interface,
  access control, or isolation. All code still runs in ring 0.
- The disk driver supports only a legacy IDE primary master with 512-byte
  sectors; persistence is explicit snapshot save/load, not automatic. There
  is no installer, saved system settings, networking, USB, sound, or graphical
  desktop. The shell's editor and
  filesystem are intentionally minimal. Keyboard support assumes PS/2 set 1.
- BIOS/legacy VGA and GRUB boot are targeted; UEFI boot and physical hardware
  compatibility are not established. Test in a virtual machine first.

Future work should strengthen the block/filesystem layer and add separate
address spaces, isolated processes, a scheduler, syscalls, and an executable loader.
Only after those foundations are tested should networking, a desktop, broader
hardware support, and installation features be built on top.
