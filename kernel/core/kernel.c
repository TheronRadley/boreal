#include "idt.h"
#include "keyboard.h"
#include "shell.h"
#include "vga.h"
#include "memory.h"
#include "timer.h"
#include "fs.h"
#include "log.h"
#include "paging.h"
#include "tss.h"
#include <stdint.h>

#ifdef BOREAL_FB_MAPPING_BOOT_TEST
/* Only in the disposable QEMU test ISO: 320 MiB guest RAM makes this physical
   page available outside Boreal's managed/identity-mapped 128 MiB. */
static void framebuffer_mapping_boot_test(void)
{
    uint32_t mapped = 0, before = memory_free_frames();
    int ok = paging_map_framebuffer(0x10000000u, 4096, &mapped) == 0;
    if (ok) {
        volatile uint32_t *pixel = (volatile uint32_t *)mapped;
        *pixel = 0x12b0ea1u;
        uint32_t space = paging_space_create();
        if (!space || paging_space_readable(space, mapped, 4) || paging_space_writable(space, mapped, 4)) ok = 0;
        if (space) {
            paging_space_activate(space);
            if (*pixel != 0x12b0ea1u) ok = 0;
            *pixel = 0x34b0ea2u;
            paging_activate_kernel();
            paging_space_destroy(space);
        }
        if (*pixel != 0x34b0ea2u || memory_free_frames() != before) ok = 0;
    }
    vga_puts(ok ? "Framebuffer mapping self-test passed.\n" : "Framebuffer mapping self-test FAILED.\n");
}
#endif

void kernel_main(uint32_t magic, uint32_t multiboot_info)
{
    vga_clear();
    if (magic != 0x2BADB002) {
        vga_puts("Error: kernel must be started by a Multiboot loader.\n");
        for (;;) __asm__ volatile ("cli; hlt");
    }
    log_message("Boreal kernel started via Multiboot.");
    memory_init(multiboot_info);
    log_message("Physical memory map initialized (up to 128 MiB).");
    fs_init();
    log_message("RAM filesystem initialized; disk save/load is manual.");
    idt_init();
    paging_init();
#ifdef BOREAL_FB_MAPPING_BOOT_TEST
    framebuffer_mapping_boot_test();
#endif
    tss_init();
    log_message("Supervisor paging and TSS initialized; page zero is unmapped.");
    timer_init();
    keyboard_init();
    log_message("IDT, PIC, PIT, and PS/2 keyboard initialized.");
    __asm__ volatile ("sti");
    shell_run();
    for (;;) __asm__ volatile ("cli; hlt");
}
