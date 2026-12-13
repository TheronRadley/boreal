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
    tss_init();
    log_message("Supervisor paging and TSS initialized; page zero is unmapped.");
    timer_init();
    keyboard_init();
    log_message("IDT, PIC, PIT, and PS/2 keyboard initialized.");
    __asm__ volatile ("sti");
    shell_run();
    for (;;) __asm__ volatile ("cli; hlt");
}
