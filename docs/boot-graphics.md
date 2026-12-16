# Boot graphics groundwork (not enabled at boot)

**Boreal does not yet display a graphical boot splash.** Its existing BIOS/GRUB
text boot and diagnostics remain unchanged. `make splash-preview` renders a
host-side mockup to `build/splash-preview.ppm`; it is not a VM screenshot or
proof of a working graphics mode. The file `assets/branding/boreal-boot.png` is
the supplied artwork, not a generated replacement.

## Existing boot path

GRUB loads a Multiboot 1, 32-bit x86 kernel in legacy BIOS mode (`boot/grub.cfg`
and `kernel/arch/x86/boot.asm`); UEFI is not implemented. No framebuffer or
VBE mode is requested. `kernel_main` clears the existing 80x25 VGA text screen,
initializes physical memory and the RAM filesystem, installs the IDT and PIC,
enables supervisor paging and the TSS, then initializes the PIT and keyboard.
Interrupts are enabled immediately before entering the shell. Exception reports
write directly to the same VGA text console. Paging identity maps only the first
128 MiB, except page zero; a typical VESA linear framebuffer can lie outside
that range. The shell, dashboards, and QEMU smoke tests depend on VGA text
memory at `0xb8000` and the legacy text-mode font and hardware cursor.

## What is implemented

The kernel can now validate Multiboot 1 framebuffer metadata for a bounded,
32-bit-addressable XRGB8888 surface. Its physical-memory initializer reserves a
bounded bootloader-reported framebuffer range even when the format is unsupported.
This parser does not select a graphics mode, validate the platform's memory map,
or map video memory into the kernel's page tables.

The VGA API also has a framebuffer-backed console path: when explicitly attached
to an already mapped, supported surface, it uses a RAM copy of the VGA cells and renders
80x25 VGA-style characters, colors, cursor, scrolling and snapshots. It avoids
VGA port I/O after attachment; the RAM copy is maintained from the first clear,
so switching modes need not read the legacy text aperture. The normal boot path **does not attach it**.
This is a step toward displaying the existing interface without relying on a
BIOS mode switch. It is tested on in-memory surfaces, not on a VM graphics
framebuffer. The 8x8 bitmap font is adapted from the public-domain `font8x8`
project by Daniel Hepper and contributors, commit
`8e279d2d864e79128e96188a6b9526cfa3fbfef9`:
https://github.com/dhepper/font8x8. Twelve CP437 symbols without source glyphs
currently render as `?`; the ASCII and box-drawing characters used by Boreal's
VGA dashboards are included. Glyphs and colors are an approximation, not a
promise of pixel-identical VGA output.

The freestanding `splash_raster` module renders an RGB888 image into a supplied,
validated XRGB8888 memory surface, scaling proportionally and centering it on
black. It renders an indeterminate, caller-driven indicator without waiting or
redrawing the full screen. The caller owns the surface, mapping, and timing;
the rasterizer does not program hardware, allocate memory, or access a boot
framebuffer. Surfaces and source images must not overlap. It accepts dimensions
from 64 to 4096 for the surface and up to 4096 for either image dimension;
unsupported formats are not treated as XRGB8888. Callers must only pass a
writable mapping covering the declared buffer length.

`tools/prepare_boot_logo.py` converts the supplied 1536x1024 RGBA PNG, using
Python's standard library only, to a 384x256 RGB888 asset in `build/`. It
composites alpha over black and downsamples without stretching; no kernel PNG
library is required. The normal ISO build does not consume the logo yet, and a
missing logo therefore does not prevent the existing text-mode boot. Host tests
exercise the real artwork, centering, pixel channels, animation, bounds, and
rejection of malformed surfaces. The preview requires a PPM image viewer.

## Prerequisites for real boot integration

1. Negotiate a suitable Multiboot framebuffer and map it correctly across
   paging and all user address spaces, including physical addresses above
   128 MiB. Validate that the address range is safe for the platform; reject
   unsupported formats and arrange a fallback before changing the display.
2. Integrate and test the framebuffer-backed console on actual virtual-device
   modes, including exception diagnostics, cursor and full dashboard behavior.
   A bootloader-set VESA mode does not automatically return to VGA text mode,
   and BIOS mode-setting cannot simply be invoked from protected mode.
3. Deliver an early, nonblocking timer/animation lifecycle, with synchronization
   against rendering and shutdown, and a fault path that displays diagnostics
   even while a splash is active. Preserve an explicitly selectable verbose
   text boot. Do not invent progress or extend boot just to show an animation.
4. Integrate the prepared artwork into the boot image with a missing-asset and
   unsupported-mode fallback, then verify actual pixels, animation, diagnostic
   visibility, text fallback and the shell transition in QEMU and on each
   supported virtual device. Host preview/tests alone do not establish this.

Changing GRUB to graphics now would leave the kernel's text writes and exception
reports invisible on many configurations, so no such mode request is made. The
existing `make debug` continues to use the current text-mode boot and GDB stub.
