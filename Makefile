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
FUZZCC ?= clang
CLANG_FORMAT ?= clang-format
CPPCHECK ?= cppcheck
HOST_CFLAGS ?= -std=c99 -Wall -Wextra -Werror
TEST_DIR ?= build/tests/normal
BUILD_DIR ?= build
ISO ?= boreal.iso
PYTHON ?= python3
CPPFLAGS := -Iinclude
CFLAGS := -std=c99 -m32 -ffreestanding -fno-builtin -fno-stack-protector -nostdlib -fno-pie -fno-pic -fno-asynchronous-unwind-tables -fno-unwind-tables -mno-sse -mno-sse2 -mno-mmx -msoft-float -Wall -Wextra -Werror -O2
LDFLAGS := -m elf_i386 -T boot/linker.ld -nostdlib
C_SOURCES := $(sort $(wildcard kernel/*/*.c kernel/*/*/*.c))
ASM_SOURCES := $(sort $(wildcard kernel/*/*.asm kernel/*/*/*.asm))
OBJECTS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(C_SOURCES)) $(patsubst %.asm,$(BUILD_DIR)/%.o,$(ASM_SOURCES))

.PHONY: all iso run debug test test-sanitize test-coverage fuzz-smoke format lint watch-iso splash-preview clean distclean FORCE
all: $(ISO)
iso: $(ISO)

# Detect added/removed sources as well as modifications to existing files.
$(BUILD_DIR)/source-list: FORCE
	@mkdir -p $(BUILD_DIR)
	@printf '%s\n' $(C_SOURCES) $(ASM_SOURCES) > $@.tmp
	@if test -f $@ && cmp -s $@.tmp $@; then rm -f $@.tmp; else mv $@.tmp $@; fi

$(BUILD_DIR)/boreal.bin: $(OBJECTS) boot/linker.ld $(BUILD_DIR)/source-list Makefile
	@mkdir -p $(@D)
	$(LD) $(LDFLAGS) -o $@ $(OBJECTS)

$(BUILD_DIR)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/%.o: %.asm Makefile
	@mkdir -p $(@D)
	$(NASM) -f elf32 $< -o $@

$(BUILD_DIR)/kernel/arch/x86/userprog.o: examples/hello.elf.hex

# Never replace the previous ISO unless GRUB produced a complete new image.
$(ISO): $(BUILD_DIR)/boreal.bin boot/grub.cfg Makefile
	mkdir -p $(BUILD_DIR)/iso/boot/grub $(@D)
	cp $(BUILD_DIR)/boreal.bin $(BUILD_DIR)/iso/boot/boreal.bin
	cp boot/grub.cfg $(BUILD_DIR)/iso/boot/grub/grub.cfg
	grub-mkrescue -o $(BUILD_DIR)/boreal.iso.tmp $(BUILD_DIR)/iso
	mv $(BUILD_DIR)/boreal.iso.tmp $@

run: $(ISO)
	qemu-system-i386 -cdrom $(ISO)

# Debug uses separate outputs and starts QEMU's GDB stub.
# The guest is paused until a debugger attaches to port 1234.
debug:
	$(MAKE) BUILD_DIR=build/debug ISO=build/debug/boreal.iso CFLAGS="$(filter-out -O2,$(CFLAGS)) -O0 -g" iso
	qemu-system-i386 -cdrom build/debug/boreal.iso -s -S

watch-iso:
	$(PYTHON) tools/watch_iso.py

build/boreal-boot.rgb: assets/branding/boreal-boot.png tools/prepare_boot_logo.py
	$(PYTHON) tools/prepare_boot_logo.py $< $@

# Host-only preview: does not change the OS boot path.
splash-preview: build/boreal-boot.rgb
	@mkdir -p build
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tools/splash_preview.c kernel/graphics/splash_raster.c -o build/splash-preview
	./build/splash-preview

test: build/boreal-boot.rgb
	@mkdir -p $(TEST_DIR)
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) -fno-pie -no-pie -DBOREAL_PAGING_TEST tests/paging_framebuffer_integration_test.c kernel/arch/x86/paging.c kernel/arch/x86/framebuffer_paging.c -o $(TEST_DIR)/paging_framebuffer_integration_test
	./$(TEST_DIR)/paging_framebuffer_integration_test
	./$(TEST_DIR)/paging_framebuffer_integration_test late
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/framebuffer_paging_test.c kernel/arch/x86/framebuffer_paging.c -o $(TEST_DIR)/framebuffer_paging_test
	./$(TEST_DIR)/framebuffer_paging_test
	$(HOSTCC) $(CPPFLAGS) -Itests $(HOST_CFLAGS) -DBOREAL_VGA_TEST tests/vga_framebuffer_test.c kernel/drivers/vga.c kernel/graphics/framebuffer_console.c -o $(TEST_DIR)/vga_framebuffer_test
	./$(TEST_DIR)/vga_framebuffer_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/framebuffer_console_test.c kernel/graphics/framebuffer_console.c -o $(TEST_DIR)/framebuffer_console_test
	./$(TEST_DIR)/framebuffer_console_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/boot_framebuffer_test.c kernel/graphics/boot_framebuffer.c -o $(TEST_DIR)/boot_framebuffer_test
	./$(TEST_DIR)/boot_framebuffer_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/splash_raster_test.c kernel/graphics/splash_raster.c -o $(TEST_DIR)/splash_raster_test
	./$(TEST_DIR)/splash_raster_test
	$(PYTHON) tests/help_catalog_test.py
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/snapshot_browser_test.c kernel/ui/snapshot_browser.c kernel/fs/fs.c -o $(TEST_DIR)/snapshot_browser_test
	./$(TEST_DIR)/snapshot_browser_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/snapshot_compare_test.c kernel/ui/snapshot_browser.c kernel/fs/fs.c -o $(TEST_DIR)/snapshot_compare_test
	./$(TEST_DIR)/snapshot_compare_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/fs_diff_test.c kernel/fs/fs.c -o $(TEST_DIR)/fs_diff_test
	./$(TEST_DIR)/fs_diff_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/snapshot_diff_ui_test.c kernel/ui/snapshot_browser.c kernel/fs/fs.c -o $(TEST_DIR)/snapshot_diff_ui_test
	./$(TEST_DIR)/snapshot_diff_ui_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/log_test.c kernel/core/log.c -o $(TEST_DIR)/log_test
	./$(TEST_DIR)/log_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/sysmon_test.c kernel/ui/sysmon.c kernel/core/log.c -o $(TEST_DIR)/sysmon_test
	./$(TEST_DIR)/sysmon_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/storage_test.c kernel/ui/storage.c -o $(TEST_DIR)/storage_test
	./$(TEST_DIR)/storage_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/ui_test.c kernel/ui/help.c kernel/ui/dashboard.c -o $(TEST_DIR)/ui_test
	./$(TEST_DIR)/ui_test
	$(HOSTCC) $(CPPFLAGS) -Itests $(HOST_CFLAGS) -DBOREAL_ATA_TEST -DATA_STALLED_POLL_LIMIT=100 tests/ata_test.c kernel/drivers/ata.c -o $(TEST_DIR)/ata_test
	./$(TEST_DIR)/ata_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/fs_test.c kernel/fs/fs.c -o $(TEST_DIR)/fs_test
	./$(TEST_DIR)/fs_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/fs_ops_test.c kernel/fs/fs.c -o $(TEST_DIR)/fs_ops_test
	./$(TEST_DIR)/fs_ops_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/browser_test.c kernel/ui/browser.c kernel/fs/fs.c -o $(TEST_DIR)/browser_test
	./$(TEST_DIR)/browser_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/disk_test.c kernel/fs/disk.c kernel/fs/fs.c -o $(TEST_DIR)/disk_test
	./$(TEST_DIR)/disk_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/disk_order_test.c kernel/fs/disk.c kernel/fs/fs.c -o $(TEST_DIR)/disk_order_test
	./$(TEST_DIR)/disk_order_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/elf_test.c kernel/program/elf.c -o $(TEST_DIR)/elf_test
	./$(TEST_DIR)/elf_test
	$(HOSTCC) $(CPPFLAGS) $(HOST_CFLAGS) tests/edit_buffer_test.c kernel/ui/edit_buffer.c -o $(TEST_DIR)/edit_buffer_test
	./$(TEST_DIR)/edit_buffer_test

# Keep instrumented binaries and coverage data separate from normal tests.
test-sanitize:
	$(MAKE) TEST_DIR=build/tests/sanitize HOST_CFLAGS="$(HOST_CFLAGS) -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-pie -no-pie" test

test-coverage:
	rm -rf build/tests/coverage build/coverage
	$(MAKE) TEST_DIR=build/tests/coverage HOST_CFLAGS="$(HOST_CFLAGS) -O0 -g --coverage" test
	@mkdir -p build/coverage
	gcovr --root . --filter 'kernel/' --html-details build/coverage/index.html build/tests/coverage

# The formatting baseline currently covers the new fuzz harnesses only;
# extend it as legacy files are migrated without a whole-tree reformat.
FORMAT_SOURCES := $(sort $(wildcard tests/fuzz/*.c))
format:
	$(CLANG_FORMAT) -i $(FORMAT_SOURCES)

lint:
	$(CLANG_FORMAT) --dry-run --Werror $(FORMAT_SOURCES)
	$(CPPCHECK) --std=c99 --enable=warning,performance,portability --error-exitcode=1 -Iinclude $(FORMAT_SOURCES)

# Bounded libFuzzer smoke tests. Corpus and crash artifacts remain local.
fuzz-smoke:
	@mkdir -p build/fuzz/elf-corpus build/fuzz/fs-corpus build/fuzz/disk-corpus
	$(FUZZCC) $(CPPFLAGS) -g -O1 -fsanitize=fuzzer,address,undefined tests/fuzz/elf_fuzz.c kernel/program/elf.c -o build/fuzz/elf_fuzz
	$(FUZZCC) $(CPPFLAGS) -g -O1 -fsanitize=fuzzer,address,undefined tests/fuzz/fs_fuzz.c kernel/fs/fs.c -o build/fuzz/fs_fuzz
	$(FUZZCC) $(CPPFLAGS) -g -O1 -fsanitize=fuzzer,address,undefined tests/fuzz/disk_fuzz.c kernel/fs/disk.c kernel/fs/fs.c -o build/fuzz/disk_fuzz
	$(PYTHON) -c "from pathlib import Path; Path('build/fuzz/elf-corpus/hello').write_bytes(bytes.fromhex(Path('examples/hello.elf.hex').read_text()))"
	./build/fuzz/elf_fuzz -runs=1000 -max_len=4096 -artifact_prefix=build/fuzz/ build/fuzz/elf-corpus
	./build/fuzz/fs_fuzz -runs=1000 -max_len=4096 -artifact_prefix=build/fuzz/ build/fuzz/fs-corpus
	./build/fuzz/disk_fuzz -runs=1000 -max_len=4096 -artifact_prefix=build/fuzz/ build/fuzz/disk-corpus

# clean leaves the root ISO available for use; distclean also removes it.
clean:
	rm -rf build

distclean: clean
	rm -f boreal.iso

-include $(OBJECTS:.o=.d)
