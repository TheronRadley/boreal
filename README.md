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

**Files are stored only in RAM and are lost on reboot or power-off.** The
filesystem is deliberately bounded to 32 nodes including root, 31 characters
per name, and 1023 bytes per file. It is not backed by a disk and is not FAT,
ext, or compatible with host filesystems. Do not store important data in it.

## Architecture and limitations

- Multiboot memory-map discovery and a 4 KiB physical-frame allocator manage
  usable RAM below 128 MiB, reserving the kernel, boot data, and modules. The
  fixed 64 KiB kernel heap is separate; neither allocator is interrupt-safe.
- A 100 Hz PIT timer drives the uptime counter (which wraps after roughly
  497 days). CPU exceptions display the error code and registers; page faults
  also display CR2. A small in-memory boot log is available via `dmesg`.
- There is no paging, virtual memory, process scheduler, executable loader,
  user mode, syscall interface, access control, or memory isolation. All code
  runs in ring 0. The allocator is infrastructure, not process protection.
- There is no persistent disk driver/filesystem, installer, saved settings,
  networking, USB, sound, or graphical desktop. The shell's editor and
  filesystem are intentionally minimal. Keyboard support assumes PS/2 set 1.
- BIOS/legacy VGA and GRUB boot are targeted; UEFI boot and physical hardware
  compatibility are not established. Test in a virtual machine first.

Future work should begin with paging and a persistent block/filesystem layer,
then add isolated processes, a scheduler, syscalls, and an executable loader.
Only after those foundations are tested should networking, a desktop, broader
hardware support, and installation features be built on top.
