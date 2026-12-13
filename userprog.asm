BITS 32
section .rodata

; Each image is loaded at 0x80000000. They must not reference kernel symbols.
global user_hello_start, user_hello_end
user_hello_start:
    mov eax, 1
    mov ebx, 0x80000000 + (.msg - user_hello_start)
    mov ecx, .endmsg - .msg
    int 0x80
    xor eax, eax
    xor ebx, ebx
    int 0x80
    ud2
.msg: db 'Hello from ring 3!', 10
.endmsg:
user_hello_end:

global user_fault_start, user_fault_end
user_fault_start:
    mov eax, [0x00100000]       ; attempt to read supervisor memory
    ud2
user_fault_end:

global user_io_start, user_io_end
user_io_start:
    cli                         ; privileged instruction -> #GP
    ud2
user_io_end:

global user_badptr_start, user_badptr_end
user_badptr_start:
    mov eax, 1
    mov ebx, 0x00100000         ; invalid syscall buffer
    mov ecx, 1
    int 0x80
    cmp eax, -1
    jne .failed
    mov eax, 1
    mov ebx, 0x80000000 + (.msg - user_badptr_start)
    mov ecx, .endmsg - .msg
    int 0x80
    xor ebx, ebx
    xor eax, eax
    int 0x80
.failed:
    mov ebx, 1
    xor eax, eax
    int 0x80
    ud2
.msg: db 'Invalid pointer rejected.', 10
.endmsg:
user_badptr_end:

global user_wcode_start, user_wcode_end
user_wcode_start:
    mov byte [0x80000000], 0x90 ; code is user-readable but not writable
    ud2
user_wcode_end:

global user_boundary_start, user_boundary_end
user_boundary_start:
    mov eax, 1
    mov ebx, 0x80001FFF
    mov ecx, 2                  ; crosses end of user mapping
    int 0x80
    cmp eax, -1
    jne .failed
    mov eax, 1
    mov ebx, 0xFFFFFFF0
    mov ecx, 32                 ; wraps a 32-bit pointer
    int 0x80
    cmp eax, -1
    jne .failed
    mov eax, 1
    mov ebx, 0x80000000
    mov ecx, 513                ; exceeds maximum syscall write
    int 0x80
    cmp eax, -1
    jne .failed
    mov eax, 42                 ; unknown syscall
    int 0x80
    cmp eax, -1
    jne .failed
    mov eax, 1
    mov ebx, 0x80000000 + (.msg - user_boundary_start)
    mov ecx, .endmsg - .msg
    int 0x80
    xor ebx, ebx
    xor eax, eax
    int 0x80
.failed:
    mov ebx, 1
    xor eax, eax
    int 0x80
    ud2
.msg: db 'Boundary checks passed.', 10
.endmsg:
user_boundary_end:

global user_segments_start, user_segments_end
user_segments_start:
    xor eax, eax
    mov ds, ax                  ; null DS is legal in ring 3
    mov eax, 1
    mov ebx, 0x80000000 + (.msg - user_segments_start)
    mov ecx, .endmsg - .msg
    int 0x80                    ; kernel must reload its own segments
    mov ax, 0x23
    mov ds, ax
    xor eax, eax
    xor ebx, ebx
    int 0x80
    ud2
.msg: db 'Null segment handled.', 10
.endmsg:
user_segments_end:

global user_fpu_start, user_fpu_end
user_fpu_start:
    fninit                       ; FPU use traps until state switching exists
    ud2
user_fpu_end:

global user_segmentswait_start, user_segmentswait_end
user_segmentswait_start:
    xor eax, eax
    mov ds, ax
    mov edi, 0x12345678          ; must survive timer preemption
    mov eax, 2
    int 0x80
    mov esi, eax
.wait:
    mov eax, 2
    int 0x80
    sub eax, esi
    cmp eax, 15
    jb .wait
    cmp edi, 0x12345678
    jne .failed
    mov eax, 1
    mov ebx, 0x80000000 + (.msg - user_segmentswait_start)
    mov ecx, .endmsg - .msg
    int 0x80
    xor eax, eax
    xor ebx, ebx
    int 0x80
.failed:
    xor eax, eax
    mov ebx, 1
    int 0x80
    ud2
.msg: db 'Preempted segments and registers preserved.', 10
.endmsg:
user_segmentswait_end:

global user_file_start, user_file_end
user_file_start:
    mov eax, 3
    mov ebx, 0x80000000 + (.path - user_file_start)
    mov ecx, 0x00100000          ; kernel destination must be rejected
    mov edx, 5
    int 0x80
    cmp eax, -1
    jne .failed
    mov eax, 3
    mov ebx, 0x80000000 + (.path - user_file_start)
    mov ecx, 0x80000000          ; read-only code page must be rejected
    mov edx, 5
    int 0x80
    cmp eax, -1
    jne .failed
    mov eax, 3
    mov ebx, 0x00100000          ; invalid path pointer must be rejected
    mov ecx, 0x80001F00
    mov edx, 5
    int 0x80
    cmp eax, -1
    jne .failed
    mov eax, 3
    mov ebx, 0x80000000 + (.path - user_file_start)
    mov ecx, 0x80001FFF          ; buffer crosses into unmapped page
    mov edx, 2
    int 0x80
    cmp eax, -1
    jne .failed
    mov eax, 3
    mov ebx, 0x80000000 + (.path - user_file_start)
    mov ecx, 0x80001F00
    mov edx, 5
    int 0x80
    cmp eax, 5
    jne .failed
    mov eax, 1
    mov ebx, 0x80001F00
    mov ecx, 5
    int 0x80
    mov eax, 1
    mov ebx, 0x80000000 + (.newline - user_file_start)
    mov ecx, 1
    int 0x80
    mov eax, 2                   ; read timer ticks
    int 0x80
    cmp eax, -1
    je .failed
    xor eax, eax
    xor ebx, ebx
    int 0x80
.failed:
    xor eax, eax
    mov ebx, 1
    int 0x80
    ud2
.path: db 'note', 0
.newline: db 10
user_file_end:

global user_spin_start, user_spin_end
user_spin_start:
    jmp user_spin_start
user_spin_end:
global user_elf_example
user_elf_example:
    incbin "examples/hello.elf.hex"
    db 0
section .note.GNU-stack noalloc noexec nowrite progbits
