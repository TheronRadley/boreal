BITS 32

MAGIC    equ 0x1BADB002
FLAGS    equ 0x00000003
CHECKSUM equ -(MAGIC + FLAGS)

section .multiboot align=4
    dd MAGIC
    dd FLAGS
    dd CHECKSUM

section .data align=8
gdt:
    dq 0x0000000000000000
    dq 0x00CF9A000000FFFF       ; flat 32-bit code
    dq 0x00CF92000000FFFF       ; flat 32-bit kernel data
    dq 0x00CFFA000000FFFF       ; flat ring 3 code
    dq 0x00CFF2000000FFFF       ; flat ring 3 data
global gdt_tss
gdt_tss:
    dq 0                        ; populated before loading TR
gdt_end:
gdt_descriptor:
    dw gdt_end - gdt - 1
    dd gdt

section .bss align=16
stack_bottom:
    resb 16384
stack_top:

section .text
global _start
extern __bss_start
extern __bss_end
extern kernel_main
_start:
    cli
    cld
    ; Preserve Multiboot registers without relying on the uninitialized stack.
    mov esi, eax
    mov edx, ebx
    lgdt [gdt_descriptor]
    jmp 0x08:.reload_cs
.reload_cs:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    mov edi, __bss_start
    mov ecx, __bss_end
    sub ecx, edi
    xor eax, eax
    rep stosb
    mov esp, stack_top
    xor ebp, ebp
    ; Maintain the i386 ABI's 16-byte alignment immediately before call.
    sub esp, 8
    push edx                    ; Multiboot information address
    push esi                    ; Multiboot bootloader magic
    call kernel_main
.hang:
    cli
    hlt
    jmp .hang

section .note.GNU-stack noalloc noexec nowrite progbits
