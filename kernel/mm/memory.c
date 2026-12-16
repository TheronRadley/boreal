#include "memory.h"
#include "boot_framebuffer.h"

#define PAGE_SIZE 4096u
#define FRAME_COUNT (128u * 1024u * 1024u / PAGE_SIZE)
#define BITMAP_SIZE (FRAME_COUNT / 8u)
#define HEAP_SIZE (64u * 1024u)

struct mb_info {
    uint32_t flags, mem_lower, mem_upper, boot_device, cmdline;
    uint32_t mods_count, mods_addr;
    uint32_t syms[4];
    uint32_t mmap_length, mmap_addr;
} __attribute__((packed));
struct mb_mmap {
    uint32_t size;
    uint64_t base, length;
    uint32_t type;
} __attribute__((packed));
struct mb_module { uint32_t start, end, string, reserved; } __attribute__((packed));
extern char __kernel_end;
static uint8_t usable[BITMAP_SIZE], used[BITMAP_SIZE];
static uint32_t total_frames, free_frames;

static int bit(const uint8_t *map, uint32_t i) { return (map[i / 8] >> (i % 8)) & 1; }
static void set(uint8_t *map, uint32_t i) { map[i / 8] |= (uint8_t)(1u << (i % 8)); }
static void clear(uint8_t *map, uint32_t i) { map[i / 8] &= (uint8_t)~(1u << (i % 8)); }

/* Add or reserve frames, rounding inward for usable regions and outward for
   reservations. 64-bit arithmetic safely handles regions above 4 GiB. */
static void region(uint64_t start, uint64_t length, int available)
{
    if (!length) return;
    const uint64_t limit = (uint64_t)FRAME_COUNT * PAGE_SIZE;
    uint64_t end = start + length;
    if (end < start) end = ~(uint64_t)0;
    if (start >= limit) return;
    if (end > limit) end = limit;
    uint32_t first = (uint32_t)(available ? (start + PAGE_SIZE - 1) / PAGE_SIZE : start / PAGE_SIZE);
    uint32_t last = (uint32_t)(available ? end / PAGE_SIZE : (end + PAGE_SIZE - 1) / PAGE_SIZE);
    for (uint32_t i = first; i < last; ++i) {
        if (available) set(usable, i); else clear(usable, i);
    }
}

static void mmap_pass(const struct mb_info *mb, int available)
{
    uint32_t offset = 0;
    while (offset <= mb->mmap_length && mb->mmap_length - offset >= 4) {
        const struct mb_mmap *entry = (const struct mb_mmap *)(mb->mmap_addr + offset);
        if (entry->size < 20 || entry->size > mb->mmap_length - offset - 4) break;
        if ((entry->type == 1) == available) region(entry->base, entry->length, available);
        offset += entry->size + 4;
    }
}

void memory_init(uint32_t info_address)
{
    const struct mb_info *mb = (const struct mb_info *)info_address;
    if (mb->flags & (1u << 6)) {
        mmap_pass(mb, 1);
        mmap_pass(mb, 0); /* reserved entries win, even if maps overlap */
    } else if (mb->flags & 1u) {
        region(0x100000, (uint64_t)mb->mem_upper * 1024u, 1);
    }
    /* If a loader supplies a bounded framebuffer in RAM, never allocate its
       backing pages even if an overly broad memory map marks them usable. */
    uint32_t fb_address, fb_size;
    if (boot_framebuffer_region((const uint8_t *)info_address, 116, &fb_address, &fb_size) == 0)
        region(fb_address, fb_size, 0);
    /* Keep low memory, the entire kernel (including stack/heap), and modules. */
    region(0, (uint32_t)&__kernel_end, 0);
    /* Framebuffer metadata extends beyond the original memory-map prefix. */
    region(info_address, (mb->flags & (1u << 12)) ? 116u : sizeof(*mb), 0);
    if (mb->flags & (1u << 6)) region(mb->mmap_addr, mb->mmap_length, 0);
    if (mb->flags & (1u << 3)) {
        const struct mb_module *modules = (const struct mb_module *)mb->mods_addr;
        region(mb->mods_addr, (uint64_t)mb->mods_count * sizeof(*modules), 0);
        for (uint32_t i = 0; i < mb->mods_count; ++i)
            if (modules[i].end > modules[i].start)
                region(modules[i].start, modules[i].end - modules[i].start, 0);
    }
    for (uint32_t i = 0; i < FRAME_COUNT; ++i)
        if (bit(usable, i)) ++total_frames;
    free_frames = total_frames;
}

uint32_t frame_alloc(void)
{
    for (uint32_t i = 0; i < FRAME_COUNT; ++i) {
        if (bit(usable, i) && !bit(used, i)) {
            set(used, i); --free_frames; return i * PAGE_SIZE;
        }
    }
    return 0;
}

void frame_free(uint32_t address)
{
    uint32_t i = address / PAGE_SIZE;
    if ((address % PAGE_SIZE) || i >= FRAME_COUNT || !bit(usable, i) || !bit(used, i)) return;
    clear(used, i); ++free_frames;
}
uint32_t memory_free_frames(void) { return free_frames; }
uint32_t memory_total_frames(void) { return total_frames; }

/* Small fixed kernel heap, independent of the page allocator for now. */
struct block { size_t size; struct block *next; int free; } __attribute__((aligned(8)));
static union { uint64_t align; uint8_t bytes[HEAP_SIZE]; } heap;
static struct block *blocks;
void *kmalloc(size_t size)
{
    if (!size || size > HEAP_SIZE - sizeof(struct block) - 7u) return 0;
    size = (size + 7u) & ~(size_t)7u;
    if (!blocks) {
        blocks = (struct block *)heap.bytes;
        blocks->size = HEAP_SIZE - sizeof(*blocks);
        blocks->next = 0; blocks->free = 1;
    }
    for (struct block *b = blocks; b; b = b->next) {
        if (!b->free || b->size < size) continue;
        if (b->size >= size + sizeof(*b) + 8u) {
            struct block *next = (struct block *)((uint8_t *)(b + 1) + size);
            next->size = b->size - size - sizeof(*b);
            next->next = b->next; next->free = 1;
            b->next = next; b->size = size;
        }
        b->free = 0;
        return b + 1;
    }
    return 0;
}
void kfree(void *ptr)
{
    if (!ptr) return;
    /* Only accept the exact start of a live allocation. */
    for (struct block *b = blocks; b; b = b->next) {
        if (b + 1 == ptr && !b->free) { b->free = 1; break; }
    }
    for (struct block *b = blocks; b && b->next;) {
        if (b->free && b->next->free) {
            b->size += sizeof(*b) + b->next->size;
            b->next = b->next->next;
        } else b = b->next;
    }
}
