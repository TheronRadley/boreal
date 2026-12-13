#include "user.h"
#include "paging.h"
#include "memory.h"
#include "timer.h"
#include "fs.h"
#include "vga.h"
#include "console.h"
#include "elf.h"
#include "idt.h"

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
DECL_IMAGE(file); DECL_IMAGE(segmentswait); DECL_IMAGE(fpu);

#define MAX_TASKS 2u
#define QUANTUM_TICKS 5u
struct user_context {
    struct trap_registers regs;
    uint32_t eip, cs, eflags, user_esp, user_ss;
};
struct user_task {
    uint32_t code, stack, data, space, cpu_ticks;
    int alive;
    struct user_context context;
};
static struct user_task tasks[MAX_TASKS];
static unsigned int task_count, current_task, slice_ticks;
static int running;
static uint8_t hex_images[MAX_TASKS][4096];

static int equal(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
int user_active(void) { return running; }

/* All scheduler transitions occur on interrupt gates with interrupts disabled.
   The common TSS interrupt stack is safe because no kernel task is suspended on
   it: we copy the outgoing frame before iret and re-use it for the next task. */
static int select_next(void)
{
    for (unsigned int n = 1; n <= task_count; ++n) {
        unsigned int candidate = (current_task + n) % task_count;
        if (tasks[candidate].alive) {
            current_task = candidate;
            slice_ticks = 0;
            paging_space_activate(tasks[candidate].space);
            return 1;
        }
    }
    return 0;
}
static void save_irq(const struct irq_frame *frame, struct user_context *ctx)
{
    ctx->regs = frame->regs;
    ctx->eip = frame->eip; ctx->cs = frame->cs; ctx->eflags = frame->eflags;
    ctx->user_esp = frame->user_esp; ctx->user_ss = frame->user_ss;
}
static void restore_irq(struct irq_frame *frame, const struct user_context *ctx)
{
    frame->regs = ctx->regs;
    frame->eip = ctx->eip; frame->cs = ctx->cs; frame->eflags = ctx->eflags;
    frame->user_esp = ctx->user_esp; frame->user_ss = ctx->user_ss;
}
static void restore_syscall(struct syscall_frame *frame, const struct user_context *ctx)
{
    frame->regs = ctx->regs;
    frame->eip = ctx->eip; frame->cs = ctx->cs; frame->eflags = ctx->eflags;
    frame->user_esp = ctx->user_esp; frame->user_ss = ctx->user_ss;
}
static void restore_exception(struct exception_frame *frame, const struct user_context *ctx)
{
    frame->regs = ctx->regs;
    frame->eip = ctx->eip; frame->cs = ctx->cs; frame->eflags = ctx->eflags;
    frame->user_esp = ctx->user_esp; frame->user_ss = ctx->user_ss;
}
int user_timer_interrupt(struct irq_frame *frame)
{
    if (!running || !tasks[current_task].alive) return 0;
    struct user_task *task = &tasks[current_task];
    if (++task->cpu_ticks >= USER_TIMEOUT_TICKS) {
        task->alive = 0;
        vga_puts("User program timed out.\n");
        if (!select_next()) return 1;
        restore_irq(frame, &tasks[current_task].context);
    } else if (++slice_ticks >= QUANTUM_TICKS && task_count > 1) {
        save_irq(frame, &task->context);
        if (select_next()) restore_irq(frame, &tasks[current_task].context);
    }
    return 0;
}
int user_fault(struct exception_frame *frame)
{
    vga_puts("User fault "); console_hex(frame->vector);
    vga_puts(" error "); console_hex(frame->error);
    vga_puts(" at "); console_hex(frame->eip); vga_putc('\n');
    vga_puts("User program stopped after fault.\n");
    tasks[current_task].alive = 0;
    if (!select_next()) return 1;
    restore_exception(frame, &tasks[current_task].context);
    return 0;
}
int syscall_dispatch(struct syscall_frame *frame)
{
    struct trap_registers *regs = &frame->regs;
    if (!running || (frame->cs & 3u) != 3u) { regs->eax = 0xFFFFFFFFu; return 0; }
    if (regs->eax == 0) {
        vga_puts("User program exited with status "); console_u32(regs->ebx); vga_putc('\n');
        tasks[current_task].alive = 0;
        if (!select_next()) return 1;
        restore_syscall(frame, &tasks[current_task].context);
        return 0;
    }
    uint32_t space = tasks[current_task].space;
    if (regs->eax == 1) {
        uint32_t ptr = regs->ebx, len = regs->ecx;
        if (len > MAX_WRITE || !paging_space_readable(space, ptr, len)) {
            regs->eax = 0xFFFFFFFFu; return 0;
        }
        const char *text = (const char *)ptr;
        for (uint32_t i = 0; i < len; ++i) vga_putc(text[i]);
        regs->eax = len;
        return 0;
    }
    if (regs->eax == 2) { regs->eax = timer_ticks(); return 0; }
    if (regs->eax == 3) {
        char path[128];
        uint32_t ptr = regs->ebx, capacity = regs->edx;
        unsigned int i;
        if (capacity > MAX_WRITE) { regs->eax = 0xFFFFFFFFu; return 0; }
        for (i = 0; i < sizeof(path); ++i) {
            if (ptr > 0xFFFFFFFFu - i || !paging_space_readable(space, ptr + i, 1)) {
                regs->eax = 0xFFFFFFFFu; return 0;
            }
            path[i] = *(const char *)(ptr + i);
            if (!path[i]) break;
        }
        if (i == sizeof(path) || !paging_space_writable(space, regs->ecx, capacity)) {
            regs->eax = 0xFFFFFFFFu; return 0;
        }
        const char *text = fs_read(fs_resolve(path));
        if (!text) { regs->eax = 0xFFFFFFFFu; return 0; }
        uint32_t count = 0;
        while (count < capacity && text[count]) ++count;
        char *destination = (char *)regs->ecx;
        for (uint32_t j = 0; j < count; ++j) destination[j] = text[j];
        regs->eax = count;
        return 0;
    }
    regs->eax = 0xFFFFFFFFu;
    return 0;
}
struct launch_image {
    const uint8_t *code, *data;
    uint32_t code_address, code_size, data_address, data_size, entry;
    int has_data;
};
static void destroy_task(struct user_task *task)
{
    if (task->space) paging_space_destroy(task->space);
    if (task->data) frame_free(task->data);
    if (task->stack) frame_free(task->stack);
    if (task->code) frame_free(task->code);
    *task = (struct user_task){0};
}
static int create_task(struct user_task *task, const struct launch_image *image)
{
    *task = (struct user_task){0};
    if (!image->code_size || image->code_size > 4096) return -1;
    task->code = frame_alloc(); task->stack = frame_alloc();
    if (!task->code || !task->stack) goto fail;
    if (image->has_data) { task->data = frame_alloc(); if (!task->data) goto fail; }
    task->space = paging_space_create();
    if (!task->space) goto fail;
    for (unsigned int i = 0; i < 4096; ++i) {
        ((uint8_t *)task->code)[i] = 0;
        ((uint8_t *)task->stack)[i] = 0;
        if (task->data) ((uint8_t *)task->data)[i] = 0;
    }
    for (uint32_t i = 0; i < image->code_size; ++i)
        ((uint8_t *)task->code)[image->code_address - USER_BASE + i] = image->code[i];
    if (task->data) for (uint32_t i = 0; i < image->data_size; ++i)
        ((uint8_t *)task->data)[image->data_address - ELF_USER_DATA + i] = image->data[i];
    if (paging_space_map_user(task->space, USER_BASE, task->code, 0) ||
        paging_space_map_user(task->space, USER_STACK, task->stack, 1) ||
        (task->data && paging_space_map_user(task->space, ELF_USER_DATA, task->data, 1))) goto fail;
    task->context.regs.ds = task->context.regs.es = 0x23;
    task->context.regs.fs = task->context.regs.gs = 0x23;
    task->context.eip = image->entry; task->context.cs = 0x1B;
    task->context.eflags = 0x202; task->context.user_esp = USER_LIMIT;
    task->context.user_ss = 0x23; task->alive = 1;
    return 0;
fail:
    destroy_task(task); return -1;
}
static void run_images(const struct launch_image *images, unsigned int count)
{
    if (running || !count || count > MAX_TASKS) { vga_puts("Invalid user image.\n"); return; }
    for (unsigned int i = 0; i < count; ++i) {
        if (create_task(&tasks[i], &images[i])) {
            while (i) destroy_task(&tasks[--i]);
            vga_puts("Could not allocate user program memory.\n"); return;
        }
    }
    task_count = count; current_task = 0; slice_ticks = 0; running = 1;
    paging_space_activate(tasks[0].space);
    user_enter(tasks[0].context.eip, tasks[0].context.user_esp);
    paging_activate_kernel();
    running = 0;
    for (unsigned int i = 0; i < count; ++i) destroy_task(&tasks[i]);
    task_count = 0;
}
static void run_image(const struct launch_image *image) { run_images(image, 1); }
static void run_flat(const uint8_t *bytes, size_t length)
{
    struct launch_image image = {bytes, 0, USER_BASE, (uint32_t)length, 0, 0, USER_BASE, 0};
    run_image(&image);
}
static int builtin(const char *name, struct launch_image *image)
{
#define FIND(n) if (equal(name, #n)) { \
    *image = (struct launch_image){user_##n##_start, 0, USER_BASE, \
        (uint32_t)((uintptr_t)user_##n##_end - (uintptr_t)user_##n##_start), 0, 0, USER_BASE, 0}; \
    return 0; }
    FIND(hello); FIND(fault); FIND(io); FIND(badptr); FIND(segments); FIND(spin);
    FIND(boundary); FIND(wcode); FIND(file); FIND(segmentswait); FIND(fpu);
#undef FIND
    return -1;
}
void user_run_builtin(const char *name)
{
    struct launch_image image;
    if (!builtin(name, &image)) run_image(&image);
    else vga_puts("Usage: run hello|fault|io|badptr|segments|spin|boundary|wcode|file|segmentswait|fpu\n");
}
static int parallel_image(const char *name, unsigned int slot, struct launch_image *image);
void user_run_parallel(char *args)
{
    while (*args == ' ') ++args;
    char *second = args;
    while (*second && *second != ' ') ++second;
    if (!*second) { vga_puts("Usage: parallel <builtin-or-ELF> <builtin-or-ELF>\n"); return; }
    *second++ = 0;
    while (*second == ' ') ++second;
    char *end = second;
    while (*end && *end != ' ') ++end;
    while (*end == ' ') *end++ = 0;
    struct launch_image images[2];
    if (*end || !*args || !*second || parallel_image(args, 0, &images[0]) || parallel_image(second, 1, &images[1])) {
        vga_puts("Usage: parallel <builtin-or-ELF> <builtin-or-ELF>\n"); return;
    }
    run_images(images, 2);
}
static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static int decode_hex(const char *path, uint8_t *buffer, size_t *out_length)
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
            if (length == sizeof(hex_images[0])) { vga_puts("Executable too large.\n"); return -1; }
            buffer[length++] = (uint8_t)((high << 4) | value);
            high = -1;
        }
    }
    if (high >= 0 || !length) { vga_puts("Executable must contain complete hex bytes.\n"); return -1; }
    *out_length = length; return 0;
}

void user_run_hex(const char *path)
{
    size_t length;
    if (!decode_hex(path, hex_images[0], &length)) run_flat(hex_images[0], length);
}
void user_run_elf(const char *path)
{
    size_t length;
    struct elf_image elf;
    if (decode_hex(path, hex_images[0], &length)) return;
    if (elf_parse(hex_images[0], length, &elf)) {
        vga_puts("Unsupported or invalid ELF32 executable.\n"); return;
    }
    struct launch_image image = {
        hex_images[0] + elf.code.offset, elf.has_data ? hex_images[0] + elf.data.offset : 0,
        elf.code.vaddr, elf.code.file_size, elf.data.vaddr, elf.data.file_size,
        elf.entry, elf.has_data
    };
    run_image(&image);
}

static int parallel_image(const char *name, unsigned int slot, struct launch_image *image)
{
    if (!builtin(name, image)) return 0;
    size_t length;
    struct elf_image elf;
    uint8_t *buffer = hex_images[slot];
    if (decode_hex(name, buffer, &length)) return -1;
    if (elf_parse(buffer, length, &elf)) {
        vga_puts("Unsupported or invalid ELF32 executable.\n"); return -1;
    }
    *image = (struct launch_image){buffer + elf.code.offset,
        elf.has_data ? buffer + elf.data.offset : 0,
        elf.code.vaddr, elf.code.file_size, elf.data.vaddr, elf.data.file_size,
        elf.entry, elf.has_data};
    return 0;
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
