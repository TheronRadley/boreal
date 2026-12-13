BITS 32
section .text
extern irq_dispatch
extern exception_dispatch

extern syscall_dispatch
extern user_return_from_interrupt

; Preserve user segments too: a ring-3 program may legally load null selectors.
; Set kernel segments before C accesses any data, then restore on iret.
%macro ENTER_C 0
    pusha
    push ds
    push es
    push fs
    push gs
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    cld
    mov ebx, esp
    and esp, 0xfffffff0
    sub esp, 12
    lea eax, [ebx + 16]       ; saved pusha frame
    push eax
%endmacro
%macro LEAVE_C 0
    mov esp, ebx
    pop gs
    pop fs
    pop es
    pop ds
    popa
%endmacro

%macro IRQ 1
global irq%1
irq%1:
    push dword %1
    ENTER_C
    call irq_dispatch
    test eax, eax
    jnz user_return_from_interrupt
    LEAVE_C
    add esp, 4
    iretd
%endmacro

%assign i 0
%rep 16
    IRQ i
%assign i i+1
%endrep

; Exceptions with a CPU-pushed error code already have one stack word;
; all others get a synthetic zero so the common path has the same layout.
%macro EXCEPTION 2
global isr%1
isr%1:
%if %2 = 0
    push dword 0
%endif
    push dword %1
    ENTER_C
    call exception_dispatch
    test eax, eax
    jnz user_return_from_interrupt
    LEAVE_C
    add esp, 8
    iretd
%endmacro

%assign i 0
%rep 32
%if i = 8 || i = 10 || i = 11 || i = 12 || i = 13 || i = 14 || i = 17 || i = 21 || i = 29 || i = 30
    EXCEPTION i, 1
%else
    EXCEPTION i, 0
%endif
%assign i i+1
%endrep

global isr_default
isr_default:
    push dword 0
    push dword 255
    ENTER_C
    call exception_dispatch
    test eax, eax
    jnz user_return_from_interrupt
    LEAVE_C
    add esp, 8
    iretd


global syscall_entry
syscall_entry:
    ENTER_C
    call syscall_dispatch
    test eax, eax
    jnz user_return_from_interrupt
    LEAVE_C
    iretd

section .note.GNU-stack noalloc noexec nowrite progbits
