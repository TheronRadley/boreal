# Development phases and status

This is a working plan based on the current code, not a claim that Boreal is
production-ready. The repository previously had no written phase acceptance
criteria; these milestones make progress and remaining work visible and can be
refined as the project develops. A completed prototype milestone does not mean
all future features or hardware support in that area are complete.

## Phase 1 — boot and interactive kernel prototype

**Status: baseline milestone complete.** GRUB/Multiboot boot, interrupts,
paging, physical memory management, a PS/2 shell and keyboard-driven VGA
interface are implemented. The CI boot smoke test exercises the real QEMU boot
and interaction path. This does not establish compatibility with real hardware,
UEFI, or a hardened security boundary.

## Phase 2 — files and storage foundations

**Status: in progress.** The following bounded prototype milestones are done:

- [x] RAM files and directories, file manager and text editor.
- [x] Explicit two-slot snapshot save/load on a dedicated legacy IDE virtual
  disk, with validation and unsaved-RAM safeguards.
- [x] Read-only snapshot verification, browsing, path and file comparisons,
  and confirmed single-file recovery.
- [x] Host, fault-injection, sanitizer, fuzz-smoke and QEMU coverage for the
  implemented flows, including reported fallback on latest-snapshot load.
- [x] Refuse automatic operations when valid snapshot generations are equal
  or exactly half the sequence range apart; allow explicit slot recovery.
- [x] Block in-session save retries after uncertain writes; provide explicit
  review and acknowledgement, with fault tests and documented reboot limits.
- [x] Read back format invalidations and the final signature, with host fault
  injection for lost/corrupt writes and failed verification reads.

Remaining before considering this phase complete:

- [ ] Review generation-age assumptions and recovery across restart or device
  changes; the current uncertain-write guard is session-only.
- [ ] Broaden fault-injection and interrupted-write coverage and investigate
  the previously intermittent QEMU IDE format I/O error (cause not established).
- [ ] Validate the documented virtual-device contract across supported setups
  and review the storage workflow without claiming power-loss guarantees.

Until then, persistence remains experimental and is **not a backup**. Use
only a dedicated disposable virtual disk; see [storage](storage.md).

## Phase 3 — applications and process foundations

**Status: started, not complete.** Ring-3 programs, a limited ELF32 loader,
a small syscall ABI and two foreground preempted tasks are prototypes. Extend
and test process lifecycle, address spaces, executable loading and application
interfaces before claiming general process or application support. Background
jobs and a hardened security boundary are not implemented.

## Later phases

Graphical boot splash support is not yet integrated: a host-tested rasterizer
and supplied artwork are available, along with tested framebuffer metadata and
an optional VGA-style framebuffer console and a tested early page-mapping
facility. Real framebuffer negotiation, boot integration, fault handling and
animation are still needed. See
[boot graphics groundwork](boot-graphics.md).

Networking, a graphical desktop, installation and broader hardware support are
future work, not completed features. They should build on tested storage and
application foundations rather than bypassing their known limitations.
