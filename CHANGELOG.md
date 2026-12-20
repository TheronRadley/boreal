# Changelog

Notable changes will be recorded here as versions are released. Version tags
use the form `vMAJOR.MINOR.PATCH`.

## Unreleased

- Verify format signature and snapshot-header writes with readback, retaining
  the uncertain-write guard on failure; expand storage fault-injection tests.

- Add a supervisor-only early framebuffer paging window shared with user
  address spaces, including host tests and a separate QEMU mapping test.
  Graphical boot is not yet enabled.

- Add Multiboot framebuffer validation and an opt-in framebuffer-backed VGA
  console, tested in host memory; graphical boot is not yet enabled.

- Add the supplied boot artwork and a host-tested framebuffer splash rasterizer;
  graphical boot integration is not yet available and text boot is unchanged.

- Guard against in-session save retries after uncertain writes; add explicit
  snapshot review and risk acknowledgement in the shell and VGA manager.

- Refuse automatic snapshot selection or saves when generation order is ambiguous.

- Report the actual snapshot loaded and warn when fallback makes newest uncertain;
  revalidate the chosen generation and payload before replacing RAM.

- Add a read-only, path-by-path snapshot change overview in the storage browser.

- Publish tested ISOs as CI artifacts and, for version tags, GitHub Releases
  instead of committing generated ISOs to source branches.
- Add Apache 2.0 licensing, contributor guidance, and host sanitizer coverage.
