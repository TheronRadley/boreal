#ifndef BOREAL_FRAMEBUFFER_PAGING_H
#define BOREAL_FRAMEBUFFER_PAGING_H
#include <stdint.h>
/* Dedicated 68 MiB window: accommodates 64 MiB plus an unaligned first page.
   The caller owns the page-directory and 17 page tables and must serialize
   changes against interrupts and other page-table users. */
#define FRAMEBUFFER_WINDOW_BASE 0xc0000000u
#define FRAMEBUFFER_TABLE_COUNT 17u
#define FRAMEBUFFER_TABLE_ENTRIES 1024u
#define FRAMEBUFFER_WINDOW_END (FRAMEBUFFER_WINDOW_BASE + FRAMEBUFFER_TABLE_COUNT * 0x400000u)
#define FRAMEBUFFER_MAX_BYTES (64u * 1024u * 1024u)
/* Build supervisor-only, uncached page tables in an unused window. The tables
   occupy 17 contiguous, page-aligned physical frames at tables_physical. The
   physical range must be known device memory, not RAM or an identity alias.
   Directory, tables and output must not overlap. All inputs are validated
   before writing; output is unchanged on failure. */
int framebuffer_paging_build(uint32_t *directory, uint32_t *tables, uint32_t tables_physical,
                             uint32_t physical, uint32_t size, uint32_t *virtual_address);
/* Copy the immutable supervisor-only framebuffer PDEs into a new address space. */
void framebuffer_paging_share(uint32_t *destination, const uint32_t *source);
#endif
