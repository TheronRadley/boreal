BITS 32
section .bss align=16
kernel_resume_esp: resd 1

section .text
; void user_enter(uint32_t entry, uint32_t stack_top)
; Called only once at a time. The interrupt exit path resumes here without
; returning through the abandoned user-mode interrupt stack.
global user_enter
user_enter:
    push ebp
    push ebx
    push esi
    push edi
    pushfd
    cli
    mov [kernel_resume_esp], esp
    mov edx, [esp + 24]
    mov ecx, [esp + 28]
    mov ax, 0x23
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    push dword 0x23
    push ecx
    push dword 0x202             ; IF set, IOPL/TF/DF/NT/VM clear
    push dword 0x1B
    push edx
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    xor edx, edx
    xor esi, esi
    xor edi, edi
    xor ebp, ebp
    iretd

global user_return_from_interrupt
user_return_from_interrupt:
    cli
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov esp, [kernel_resume_esp]
    popfd
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret

section .note.GNU-stack noalloc noexec nowrite progbits
