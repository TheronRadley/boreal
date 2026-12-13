BITS 32
section .text
extern irq_dispatch
extern exception_dispatch

; Save the interrupted context and align the stack for C, regardless of the
; stack alignment at the point where the interrupt occurred.
%macro CALL_C 2
    pusha
    cld
    mov ebx, esp
    and esp, 0xfffffff0
    sub esp, 12
%if %2 = 1
    push ebx                  ; exception frame
%else
    push dword [ebx + 32]    ; IRQ number
%endif
    call %1
    mov esp, ebx
    popa
%endmacro

%macro IRQ 1
global irq%1
irq%1:
    push dword %1
    CALL_C irq_dispatch, 0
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
    CALL_C exception_dispatch, 1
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
    CALL_C exception_dispatch, 1
    add esp, 8
    iretd

section .note.GNU-stack noalloc noexec nowrite progbits
