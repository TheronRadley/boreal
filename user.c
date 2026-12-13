#include "user.h"
#include "paging.h"
#include "memory.h"
#include "timer.h"
#include "fs.h"
#include "vga.h"
#include "console.h"
#include "elf.h"

#define USER_BASE 0x80000000u
#define USER_STACK (USER_BASE + 4096u)
#define USER_LIMIT (USER_STACK + 4096u)
#define MAX_WRITE 512u
#define USER_TIMEOUT_TICKS (3u * TIMER_HZ)
extern void user_enter(uint32_t entry, uint32_t stack_top);
extern const char user_elf_example[];
#define DECL_IMAGE(name) extern const uint8_t user_##name##_start[], user_##name##_end[]
DECL_IMAGE(hello); DECL_IMAGE(fault); DECL_IMAGE(io); DECL_IMAGE(badptr);
DECL_IMAGE(segments); DECL_IMAGE(spin); DECL_IMAGE(boundary); DECL_IMAGE(wcode);
DECL_IMAGE(file);

static int running, reason;
static uint32_t deadline, exit_code, active_space;
static uint8_t hex_image[4096];

enum { EXIT_NORMAL, EXIT_FAULT, EXIT_TIMEOUT };
static int equal(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
int user_active(void) { return running; }
int user_timeout_check(void)
{
    if (running && (int32_t)(timer_ticks() - deadline) >= 0) {
        reason = EXIT_TIMEOUT;
        return 1;
    }
    return 0;
}
void user_fault(uint32_t vector, uint32_t error, uint32_t eip)
{
    reason = EXIT_FAULT;
    vga_puts("User fault "); console_hex(vector);
    vga_puts(" error "); console_hex(error);
    vga_puts(" at "); console_hex(eip); vga_putc('\n');
}
int syscall_dispatch(struct syscall_frame *frame)
{
    if (!running || (frame->cs & 3u) != 3u) { frame->eax = 0xFFFFFFFFu; return 0; }
    if (frame->eax == 0) {
        exit_code = frame->ebx; reason = EXIT_NORMAL;
        return 1;
    }
    if (frame->eax == 1) {
        uint32_t ptr = frame->ebx, len = frame->ecx;
        /* Validate every page and all bounds before dereferencing user memory.
           User mappings cannot change concurrently in this prototype. */
        if (len > MAX_WRITE || !paging_space_readable(active_space, ptr, len)) {
            frame->eax = 0xFFFFFFFFu;
            return 0;
        }
        const char *text = (const char *)ptr;
        for (uint32_t i = 0; i < len; ++i) vga_putc(text[i]);
        frame->eax = len;
        return 0;
    }
    if (frame->eax == 2) {
        frame->eax = timer_ticks();
        return 0;
    }
    if (frame->eax == 3) {
        /* Copy and validate the path before touching the filesystem. */
        char path[128];
        uint32_t ptr = frame->ebx, capacity = frame->edx;
        unsigned int i;
        if (capacity > MAX_WRITE) { frame->eax = 0xFFFFFFFFu; return 0; }
        for (i = 0; i < sizeof(path); ++i) {
            if (ptr > 0xFFFFFFFFu - i || !paging_space_readable(active_space, ptr + i, 1)) {
                frame->eax = 0xFFFFFFFFu; return 0;
            }
            path[i] = *(const char *)(ptr + i);
            if (!path[i]) break;
        }
        if (i == sizeof(path) || !paging_space_writable(active_space, frame->ecx, capacity)) {
            frame->eax = 0xFFFFFFFFu; return 0;
        }
        const char *text = fs_read(fs_resolve(path));
        if (!text) { frame->eax = 0xFFFFFFFFu; return 0; }
        uint32_t count = 0;
        while (count < capacity && text[count]) ++count;
        char *destination = (char *)frame->ecx;
        for (uint32_t j = 0; j < count; ++j) destination[j] = text[j];
        frame->eax = count;
        return 0;
    }
    frame->eax = 0xFFFFFFFFu;
    return 0;
}
struct launch_image {
    const uint8_t *code, *data;
    uint32_t code_address, code_size, data_address, data_size, entry;
    int has_data;
};
static void run_image(const struct launch_image *image)
{
    if (!image->code_size || image->code_size > 4096 || running) {
        vga_puts("Invalid user image.\n"); return;
    }
    uint32_t code = frame_alloc(), stack = frame_alloc(), data = 0, space = 0;
    if (!code || !stack) goto fail;
    if (image->has_data) { data = frame_alloc(); if (!data) goto fail; }
    space = paging_space_create();
    if (!space) goto fail;
    for (unsigned int i = 0; i < 4096; ++i) {
        ((uint8_t *)code)[i] = 0;
        ((uint8_t *)stack)[i] = 0;
        if (data) ((uint8_t *)data)[i] = 0;
    }
    for (uint32_t i = 0; i < image->code_size; ++i)
        ((uint8_t *)code)[image->code_address - USER_BASE + i] = image->code[i];
    if (data) for (uint32_t i = 0; i < image->data_size; ++i)
        ((uint8_t *)data)[image->data_address - ELF_USER_DATA + i] = image->data[i];
    if (paging_space_map_user(space, USER_BASE, code, 0) ||
        paging_space_map_user(space, USER_STACK, stack, 1) ||
        (data && paging_space_map_user(space, ELF_USER_DATA, data, 1))) goto fail;
    exit_code = 0; reason = EXIT_NORMAL;
    deadline = timer_ticks() + USER_TIMEOUT_TICKS;
    active_space = space; running = 1;
    paging_space_activate(space);
    user_enter(image->entry, USER_LIMIT);
    paging_activate_kernel();
    running = 0; active_space = 0;
    if (reason == EXIT_NORMAL) {
        vga_puts("User program exited with status "); console_u32(exit_code); vga_putc('\n');
    } else if (reason == EXIT_TIMEOUT) vga_puts("User program timed out.\n");
    else vga_puts("User program stopped after fault.\n");
    paging_space_destroy(space);
    if (data) frame_free(data);
    frame_free(stack); frame_free(code);
    return;
fail:
    if (space) paging_space_destroy(space);
    if (data) frame_free(data);
    if (stack) frame_free(stack);
    if (code) frame_free(code);
    vga_puts("Could not allocate user program memory.\n");
}
static void run_flat(const uint8_t *bytes, size_t length)
{
    struct launch_image image = {bytes, 0, USER_BASE, (uint32_t)length, 0, 0, USER_BASE, 0};
    run_image(&image);
}
void user_run_builtin(const char *name)
{
#define RUN(n) if (equal(name, #n)) { run_flat(user_##n##_start, (size_t)((uintptr_t)user_##n##_end - (uintptr_t)user_##n##_start)); return; }
    RUN(hello); RUN(fault); RUN(io); RUN(badptr); RUN(segments); RUN(spin);
    RUN(boundary); RUN(wcode); RUN(file);
#undef RUN
    vga_puts("Usage: run hello|fault|io|badptr|segments|spin|boundary|wcode|file\n");
}
static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static int decode_hex(const char *path, size_t *out_length)
{
    const char *text = fs_read(fs_resolve(path));
    if (!text) { vga_puts("Executable file not found.\n"); return -1; }
    size_t length = 0; int high = -1;
    while (*text) {
        char c = *text++;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
        int value = hex_value(c);
        if (value < 0) { vga_puts("Executable must contain hexadecimal bytes.\n"); return -1; }
        if (high < 0) high = value;
        else {
            if (length == sizeof(hex_image)) { vga_puts("Executable too large.\n"); return -1; }
            hex_image[length++] = (uint8_t)((high << 4) | value);
            high = -1;
        }
    }
    if (high >= 0 || !length) { vga_puts("Executable must contain complete hex bytes.\n"); return -1; }
    *out_length = length; return 0;
}

void user_run_hex(const char *path)
{
    size_t length;
    if (!decode_hex(path, &length)) run_flat(hex_image, length);
}
void user_run_elf(const char *path)
{
    size_t length;
    struct elf_image elf;
    if (decode_hex(path, &length)) return;
    if (elf_parse(hex_image, length, &elf)) {
        vga_puts("Unsupported or invalid ELF32 executable.\n"); return;
    }
    struct launch_image image = {
        hex_image + elf.code.offset, elf.has_data ? hex_image + elf.data.offset : 0,
        elf.code.vaddr, elf.code.file_size, elf.data.vaddr, elf.data.file_size,
        elf.entry, elf.has_data
    };
    run_image(&image);
}

void user_install_example(void)
{
    if (fs_resolve("hello.elf") >= 0) {
        vga_puts("hello.elf already exists; not overwritten.\n"); return;
    }
    if (fs_touch("hello.elf") < 0) {
        vga_puts("Cannot create hello.elf.\n"); return;
    }
    if (fs_write("hello.elf", user_elf_example) < 0) {
        fs_remove("hello.elf"); vga_puts("Cannot write hello.elf.\n"); return;
    }
    vga_puts("Created hello.elf in RAM; run it with runelf hello.elf.\n");
}
