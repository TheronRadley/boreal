# Boreal

[![CI](https://github.com/TheronRadley/boreal/actions/workflows/ci.yml/badge.svg)](https://github.com/TheronRadley/boreal/actions/workflows/ci.yml)
[![License: Apache 2.0](https://img.shields.io/badge/License-Apache%202.0-blue.svg)](LICENSE)
[![GitHub release](https://img.shields.io/github/v/release/TheronRadley/boreal)](https://github.com/TheronRadley/boreal/releases)

Boreal is an experimental 32-bit x86 hobby kernel. It boots with GRUB
(Multiboot 1), uses a colorful keyboard-driven VGA text interface, and has an
interrupt-driven PS/2 shell. It is not a secure or general-purpose OS.

## Contents

- [Try on Windows](#try-on-windows)
- [Quickstart](#quickstart)
- [Project layout](#project-layout)
- [Build, test, and debug](#build-test-and-debug)
- [Shell and VGA interface](docs/shell.md)
- [Boot graphics groundwork and limitations](docs/boot-graphics.md)
- [Storage and persistence](docs/storage.md)
- [Experimental user programs](docs/programs.md)
- [Architecture and limitations](#architecture-and-limitations)
- [Development phases and status](docs/roadmap.md)
- [Contributing](CONTRIBUTING.md) · [Security](SECURITY.md) · [License](LICENSE)

## Try on Windows

Download `boreal.iso` from [GitHub Releases](https://github.com/TheronRadley/boreal/releases)
when a version has been published, or download the `boreal-iso` artifact from
a successful [CI run](https://github.com/TheronRadley/boreal/actions/workflows/ci.yml)
(artifacts can expire). Attach it as an optical disk in VirtualBox, choose an
Other (32-bit) guest, disable EFI, and boot. No WSL is needed to run an ISO
built by GitHub. For persistence, read the [disk safety guide](docs/storage.md)
before attaching a **dedicated, disposable virtual disk**.

## Quickstart

On Debian/Ubuntu, first install `build-essential gcc-multilib nasm grub-pc-bin
grub-common xorriso mtools qemu-system-x86 python3`. Then:

```sh
make -j"$(nproc)" iso
make test
make run
```

The [devcontainer](.devcontainer/) supplies these tools without WSL-specific
requirements (running containers still requires a compatible container runtime).
The VM uses keyboard input; type `dashboard`, `files`, `storage`, or `help`.

## Project layout

```text
boot/                  GRUB configuration and kernel linker script
include/               Freestanding kernel headers
kernel/                Architecture, drivers, filesystem, programs, VGA UI
examples/              Example user programs
tests/                 Host unit tests and QEMU smoke tests
docs/                  Shell, storage and user-program guides
notes/                 Editable BIOS-style TUI notes
tools/                 Development helpers
.github/workflows/     CI and tagged-release workflows
build/                 Local intermediate files (not tracked)
boreal.iso             Locally built ISO (ignored, not tracked)
```

## Build, test, and debug

The Makefile uses `i686-elf-gcc` and `i686-elf-ld` if available; otherwise it
uses GCC/binutils with 32-bit freestanding flags. No libc is linked into the
kernel. The local ISO is generated, ignored by Git, and never pushed by CI.

```sh
make iso                  # build the local boreal.iso
make watch-iso            # rebuild after source edits until Ctrl-C
make test                 # native host unit tests
make test-sanitize        # host tests with ASan and UBSan
make test-coverage        # host report at build/coverage/index.html (gcovr)
make fuzz-smoke           # bounded libFuzzer checks (clang, compiler-rt)
make lint                 # format and static checks for tests/fuzz (see guide)
python3 tests/qemu_smoke.py
python3 tests/qemu_smoke.py --disk  # disposable QEMU virtual disk
python3 tests/qemu_ambiguous.py    # synthetic ambiguous snapshots
make splash-preview       # host-only PPM mockup; not the OS boot screen
make run                  # boot in QEMU
make debug                # separate -g -O0 build; QEMU waits for GDB
make clean                # remove build/, keep boreal.iso
make distclean            # also remove boreal.iso
```

For debugging, run `make debug`, then in another terminal run
`gdb build/debug/boreal.bin` and enter `target remote localhost:1234` followed
by `continue`. This GDB stub is for trusted local development only; do not
expose port 1234 to an untrusted network. Debug output is separate from the
normal build. A failed ISO build leaves the previous local ISO in place, so it
may be stale until the next successful build.

Pushes and pull requests run read-only CI and upload transient ISO and coverage
artifacts. A stable semantic version tag such as `v1.2.3` runs the same build
and tests before publishing the tested ISO to a GitHub Release. Creating or
moving version tags is a maintainer action; a failed test does not publish.
Releases are not yet guaranteed until a tag has successfully run that workflow.
See [CONTRIBUTING.md](CONTRIBUTING.md) for contributor expectations.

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
- Boot remains VGA text mode; a splash rasterizer, framebuffer console and
  early mapping facility exist, but graphics mode and boot integration are not
  yet implemented.
- BIOS/legacy VGA and GRUB boot are targeted; UEFI boot and physical hardware
  compatibility are not established. Test in a virtual machine first.

Future work should strengthen the block/filesystem layer and extend scheduling,
syscalls, ELF support, and application/process management.
Only after those foundations are tested should networking, a desktop, broader
hardware support, and installation features be built on top.

## License

Boreal is available under the [Apache License 2.0](LICENSE).
