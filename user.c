#include "user.h"
#include "paging.h"
#include "memory.h"
#include "timer.h"
#include "fs.h"
#include "vga.h"
#include "console.h"

#define USER_BASE 0x80000000u
#define USER_STACK (USER_BASE + 4096u)
#define USER_LIMIT (USER_STACK + 4096u)
#define MAX_WRITE 512u
#define USER_TIMEOUT_TICKS (3u * TIMER_HZ)
extern void user_enter(uint32_t entry, uint32_t stack_top);
#define DECL_IMAGE(name) extern const uint8_t user_##name##_start[], user_##name##_end[]
DECL_IMAGE(hello); DECL_IMAGE(fault); DECL_IMAGE(io); DECL_IMAGE(badptr);
DECL_IMAGE(segments); DECL_IMAGE(spin); DECL_IMAGE(boundary); DECL_IMAGE(wcode);

static int running, reason;
static uint32_t deadline, exit_code;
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
        /* Both code and stack pages are user-readable. Avoid overflow before
           dereferencing; no concurrent unmap is possible in this prototype. */
        if (len > MAX_WRITE || ptr < USER_BASE || ptr > USER_LIMIT || len > USER_LIMIT - ptr) {
            frame->eax = 0xFFFFFFFFu;
            return 0;
        }
        const char *text = (const char *)ptr;
        for (uint32_t i = 0; i < len; ++i) vga_putc(text[i]);
        frame->eax = len;
        return 0;
    }
    frame->eax = 0xFFFFFFFFu;
    return 0;
}
static void run_image(const uint8_t *image, size_t length)
{
    if (!length || length > 4096 || running) { vga_puts("Invalid user image.\n"); return; }
    uint32_t code = frame_alloc(), stack = frame_alloc();
    int code_mapped = 0, stack_mapped = 0;
    if (!code || !stack) goto fail;
    for (unsigned int i = 0; i < 4096; ++i) {
        ((uint8_t *)code)[i] = 0;
        ((uint8_t *)stack)[i] = 0;
    }
    for (size_t i = 0; i < length; ++i) ((uint8_t *)code)[i] = image[i];
    if (paging_map_user(USER_BASE, code, 0)) goto fail;
    code_mapped = 1;
    if (paging_map_user(USER_STACK, stack, 1)) goto fail;
    stack_mapped = 1;
    exit_code = 0; reason = EXIT_NORMAL;
    deadline = timer_ticks() + USER_TIMEOUT_TICKS;
    running = 1;
    user_enter(USER_BASE, USER_LIMIT);
    running = 0;
    if (reason == EXIT_NORMAL) {
        vga_puts("User program exited with status "); console_u32(exit_code); vga_putc('\n');
    } else if (reason == EXIT_TIMEOUT) vga_puts("User program timed out.\n");
    else vga_puts("User program stopped after fault.\n");
    paging_unmap(USER_STACK); paging_unmap(USER_BASE);
    frame_free(stack); frame_free(code);
    return;
fail:
    if (stack_mapped) paging_unmap(USER_STACK);
    if (code_mapped) paging_unmap(USER_BASE);
    if (stack) frame_free(stack);
    if (code) frame_free(code);
    vga_puts("Could not allocate user program memory.\n");
}
void user_run_builtin(const char *name)
{
#define RUN(n) if (equal(name, #n)) { run_image(user_##n##_start, (size_t)((uintptr_t)user_##n##_end - (uintptr_t)user_##n##_start)); return; }
    RUN(hello); RUN(fault); RUN(io); RUN(badptr); RUN(segments); RUN(spin);
    RUN(boundary); RUN(wcode);
#undef RUN
    vga_puts("Usage: run hello|fault|io|badptr|segments|spin|boundary|wcode\n");
}
static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
void user_run_hex(const char *path)
{
    const char *text = fs_read(fs_resolve(path));
    if (!text) { vga_puts("Executable file not found.\n"); return; }
    size_t length = 0; int high = -1;
    while (*text) {
        char c = *text++;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
        int value = hex_value(c);
        if (value < 0) { vga_puts("Executable must contain hexadecimal bytes.\n"); return; }
        if (high < 0) high = value;
        else {
            if (length == sizeof(hex_image)) { vga_puts("Executable too large.\n"); return; }
            hex_image[length++] = (uint8_t)((high << 4) | value);
            high = -1;
        }
    }
    if (high >= 0 || !length) { vga_puts("Executable must contain complete hex bytes.\n"); return; }
    run_image(hex_image, length);
}
