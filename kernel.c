#include "idt.h"
#include "keyboard.h"
#include "shell.h"
#include "vga.h"
#include <stdint.h>

void kernel_main(uint32_t magic, uint32_t multiboot_info)
{
    (void)multiboot_info;
    vga_clear();
    if (magic != 0x2BADB002) {
        vga_puts("Error: kernel must be started by a Multiboot loader.\n");
        for (;;) __asm__ volatile ("cli; hlt");
    }
    idt_init();
    keyboard_init();
    __asm__ volatile ("sti");
    shell_run();
    for (;;) __asm__ volatile ("cli; hlt");
}
