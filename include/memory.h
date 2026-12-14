#ifndef BOREAL_MEMORY_H
#define BOREAL_MEMORY_H
#include <stddef.h>
#include <stdint.h>

/* Early, single-CPU allocator: identity-mapped physical addresses below 128 MiB.
   Zero means allocation failed. Never call from an interrupt handler. */
void memory_init(uint32_t multiboot_info);
uint32_t frame_alloc(void);
void frame_free(uint32_t address);
uint32_t memory_free_frames(void);
uint32_t memory_total_frames(void);
void *kmalloc(size_t size);
void kfree(void *ptr);
#endif
