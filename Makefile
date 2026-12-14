CROSS_CC := $(shell command -v i686-elf-gcc 2>/dev/null)
ifneq ($(CROSS_CC),)
CC := i686-elf-gcc
LD := i686-elf-ld
else
CC := gcc
LD := ld
endif
NASM := nasm
HOSTCC ?= cc
CFLAGS := -std=c99 -m32 -ffreestanding -fno-builtin -fno-stack-protector -nostdlib -fno-pie -fno-pic -fno-asynchronous-unwind-tables -fno-unwind-tables -mno-sse -mno-sse2 -mno-mmx -msoft-float -Wall -Wextra -Werror -O2
LDFLAGS := -m elf_i386 -T linker.ld -nostdlib
C_SOURCES := kernel.c string.c vga.c idt.c keyboard.c shell.c console.c timer.c memory.c fs.c log.c paging.c ata.c disk.c tss.c user.c elf.c dashboard.c browser.c editor.c edit_buffer.c
OBJECTS := boot.o irq.o userentry.o userprog.o $(C_SOURCES:.c=.o)

.PHONY: all clean iso run test
all: boreal.bin

boreal.bin: $(OBJECTS) linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJECTS)

%.o: %.c
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

userprog.o: examples/hello.elf.hex

%.o: %.asm
	$(NASM) -f elf32 $< -o $@

iso: boreal.bin grub.cfg
	mkdir -p iso/boot/grub
	cp boreal.bin iso/boot/boreal.bin
	cp grub.cfg iso/boot/grub/grub.cfg
	grub-mkrescue -o boreal.iso iso

run: iso
	qemu-system-i386 -cdrom boreal.iso

test:
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror -DBOREAL_ATA_TEST -DATA_STALLED_POLL_LIMIT=100 tests/ata_test.c ata.c -o tests/ata_test
	./tests/ata_test
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror tests/fs_test.c fs.c -o tests/fs_test
	./tests/fs_test
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror tests/fs_ops_test.c fs.c -o tests/fs_ops_test
	./tests/fs_ops_test
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror tests/browser_test.c browser.c fs.c -o tests/browser_test
	./tests/browser_test
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror tests/disk_test.c disk.c fs.c -o tests/disk_test
	./tests/disk_test
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror tests/elf_test.c elf.c -o tests/elf_test
	./tests/elf_test
	$(HOSTCC) -std=c99 -Wall -Wextra -Werror tests/edit_buffer_test.c edit_buffer.c -o tests/edit_buffer_test
	./tests/edit_buffer_test

clean:
	rm -f $(OBJECTS) $(C_SOURCES:.c=.d) boreal.bin boreal.iso tests/ata_test tests/fs_test tests/fs_ops_test tests/browser_test tests/disk_test tests/elf_test tests/edit_buffer_test
	rm -rf iso

-include $(C_SOURCES:.c=.d)
