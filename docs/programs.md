# Experimental user programs


`run hello` enters a tiny built-in program in x86 ring 3 and returns to the
shell. `run badptr`, `run boundary`, `run segments`, `run fault`, `run wcode`,
`run io`, and `run spin` demonstrate syscall validation, exception handling,
segment handling, write protection, privileged-instruction trapping, and the
approximately three-second watchdog. The fault and timeout examples are
expected to stop with a diagnostic, not crash the kernel.

`runhex <file>` loads a text file containing hexadecimal x86 machine-code
bytes as a flat user image. For example:

```text
write demo 31c031dbcd80
runhex demo
```

That image executes `xor eax,eax; xor ebx,ebx; int 0x80` and exits with status
zero. The file can contain whitespace between hex digits. This is **not ELF**:
the image loads at `0x80000000`, occupies at most one 4 KiB read-only code
page, starts at its first byte, and has one writable stack page at
`0x80001000` (initial ESP `0x80002000`). General registers start at zero.
The current filesystem's text-size limit constrains practical program size.

A limited static ELF32 loader is also available:

```text
example
runelf hello.elf
```

`example` creates a hex-encoded ELF sample in the current RAM directory and
never overwrites an existing `hello.elf`. `runelf <file>` decodes a text file
of hexadecimal bytes, validates its ELF headers, and runs it. It supports only
little-endian i386 ET_EXEC files with one read/execute PT_LOAD contained in
the code page and an optional read/write PT_LOAD contained in the data page at
`0x80002000`. The entry point must lie in file-backed code. Data beyond the
file size up to the segment memory size is zero-filled. Dynamic linking,
interpreters, TLS, relocations, extra load segments, and executable stacks are
not supported. Common system ELF binaries will not work.

The experimental `int 0x80` ABI uses these calls:

- `eax=0`: exit with status in `ebx`.
- `eax=1`: write up to 512 bytes from user-readable `ebx`, length in `ecx`.
- `eax=2`: return the current PIT tick counter.
- `eax=3`: read the beginning of a RAM filesystem text file. `ebx` points to a
  null-terminated path of at most 127 bytes, `ecx` to a writable user buffer,
  and `edx` is its capacity (at most 512). Returns the bytes copied; it does
  not append a null terminator or maintain a file offset.

Write and file-read return a byte count, or `0xffffffff` on invalid arguments;
unknown calls also return `0xffffffff`. File reads use the shell's current
working directory, have no permissions, and can access any existing RAM file.
`parallel <first> <second>` runs two built-in programs, two supported
hex-encoded ELF files, or one of each. For example, after `example`, try:

```text
parallel spin hello.elf
```

A PIT-driven round-robin scheduler switches between the two user tasks every
five timer ticks. Each task gets its own page directory and approximately three
seconds of user-mode CPU ticks before the watchdog stops it. If one task exits
or faults, the other continues. The shell waits until both finish; there are no
background jobs or process-management commands. x87/FPU and SIMD are disabled
because their state is not yet saved across task switches. This is a prototype,
**not a hardened security boundary**; use only trusted code in a disposable VM.
