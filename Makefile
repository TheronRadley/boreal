.DEFAULT_GOAL := all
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
PYTHON ?= python3
CPPFLAGS := -Iinclude
CFLAGS := -std=c99 -m32 -ffreestanding -fno-builtin -fno-stack-protector -nostdlib -fno-pie -fno-pic -fno-asynchronous-unwind-tables -fno-unwind-tables -mno-sse -mno-sse2 -mno-mmx -msoft-float -Wall -Wextra -Werror -O2
LDFLAGS := -m elf_i386 -T boot/linker.ld -nostdlib
C_SOURCES := $(sort $(wildcard kernel/*/*.c kernel/*/*/*.c))
ASM_SOURCES := $(sort $(wildcard kernel/*/*.asm kernel/*/*/*.asm))
OBJECTS := $(patsubst %.c,build/%.o,$(C_SOURCES)) $(patsubst %.asm,build/%.o,$(ASM_SOURCES))

.PHONY: all iso run test watch-iso clean distclean FORCE
all: boreal.iso
iso: boreal.iso

# Detect added/removed sources as well as modifications to existing files.
build/source-list: FORCE
	@mkdir -p build
	@printf '%s\n' $(C_SOURCES) $(ASM_SOURCES) > $@.tmp
	@if test -f $@ && cmp -s $@.tmp $@; then rm -f $@.tmp; else mv $@.tmp $@; fi

build/boreal.bin: $(OBJECTS) boot/linker.ld build/source-list Makefile
	@mkdir -p $(@D)
	$(LD) $(LDFLAGS) -o $@ $(OBJECTS)

build/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

build/%.o: %.asm Makefile
	@mkdir -p $(@D)
	$(NASM) -f elf32 $< -o $@

build/kernel/arch/x86/userprog.o: examples/hello.elf.hex

# Never replace the previous ISO unless GRUB produced a complete new image.
boreal.iso: build/boreal.bin boot/grub.cfg Makefile
	mkdir -p build/iso/boot/grub
	cp build/boreal.bin build/iso/boot/boreal.bin
	cp boot/grub.cfg build/iso/boot/grub/grub.cfg
	grub-mkrescue -o build/boreal.iso.tmp build/iso
	mv build/boreal.iso.tmp $@

run: boreal.iso
	qemu-system-i386 -cdrom boreal.iso

watch-iso:
	$(PYTHON) tools/watch_iso.py

test:
	@mkdir -p build/tests
	$(PYTHON) tests/help_catalog_test.py
	$(HOSTCC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror tests/snapshot_browser_test.c kernel/ui/snapshot_browser.c kernel/fs/fs.c -o build/tests/snapshot_browser_test
	./build/tests/snapshot_browser_test
	$(HOSTCC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror tests/snapshot_compare_test.c kernel/ui/snapshot_browser.c kernel/fs/fs.c -o build/tests/snapshot_compare_test
	./build/tests/snapshot_compare_test
	$(HOSTCC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror tests/log_test.c kernel/core/log.c -o build/tests/log_test
	./build/tests/log_test
	$(HOSTCC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror tests/sysmon_test.c kernel/ui/sysmon.c kernel/core/log.c -o build/tests/sysmon_test
	./build/tests/sysmon_test
	$(HOSTCC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror tests/storage_test.c kernel/ui/storage.c -o build/tests/storage_test
	./build/tests/storage_test
	$(HOSTCC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror tests/ui_test.c kernel/ui/help.c kernel/ui/dashboard.c -o build/tests/ui_test
	./build/tests/ui_test
	$(HOSTCC) $(CPPFLAGS) -Itests -std=c99 -Wall -Wextra -Werror -DBOREAL_ATA_TEST -DATA_STALLED_POLL_LIMIT=100 tests/ata_test.c kernel/drivers/ata.c -o build/tests/ata_test
	./build/tests/ata_test
	$(HOSTCC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror tests/fs_test.c kernel/fs/fs.c -o build/tests/fs_test
	./build/tests/fs_test
	$(HOSTCC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror tests/fs_ops_test.c kernel/fs/fs.c -o build/tests/fs_ops_test
	./build/tests/fs_ops_test
	$(HOSTCC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror tests/browser_test.c kernel/ui/browser.c kernel/fs/fs.c -o build/tests/browser_test
	./build/tests/browser_test
	$(HOSTCC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror tests/disk_test.c kernel/fs/disk.c kernel/fs/fs.c -o build/tests/disk_test
	./build/tests/disk_test
	$(HOSTCC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror tests/elf_test.c kernel/program/elf.c -o build/tests/elf_test
	./build/tests/elf_test
	$(HOSTCC) $(CPPFLAGS) -std=c99 -Wall -Wextra -Werror tests/edit_buffer_test.c kernel/ui/edit_buffer.c -o build/tests/edit_buffer_test
	./build/tests/edit_buffer_test

# clean leaves the root ISO available for use; distclean also removes it.
clean:
	rm -rf build

distclean: clean
	rm -f boreal.iso

-include $(OBJECTS:.o=.d)
