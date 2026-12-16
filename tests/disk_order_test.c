#include "disk.h"
#include "fs.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SECTORS 140u
#define SIZE 512u
static uint8_t image[SECTORS][SIZE], saved[SECTORS][SIZE], before_disk[SECTORS][SIZE];
static uint8_t preview[FS_SNAPSHOT_SIZE], before_ram[FS_SNAPSHOT_SIZE], after_ram[FS_SNAPSHOT_SIZE];
static unsigned int writes;
int ata_probe(void) { return 0; }
uint32_t ata_sectors(void) { return SECTORS; }
int ata_read(uint32_t lba, uint8_t *out)
{
    if (lba >= SECTORS) return -1;
    memcpy(out, image[lba], SIZE); return 0;
}
int ata_write(uint32_t lba, const uint8_t *in)
{
    if (lba >= SECTORS) return -1;
    memcpy(image[lba], in, SIZE); ++writes; return 0;
}
int ata_flush(void) { return 0; }
static void set_generation(unsigned int slot, uint32_t n)
{
    unsigned int data_count = (FS_SNAPSHOT_SIZE + SIZE - 1u) / SIZE;
    unsigned int header = 1u + slot * (1u + data_count);
    for (unsigned int i = 0; i < 4; ++i) image[header][8 + i] = (uint8_t)(n >> (8u * i));
}
static void set_pair(uint32_t a, uint32_t b)
{
    memcpy(image, saved, sizeof(image));
    set_generation(0, a); set_generation(1, b);
    memcpy(before_disk, image, sizeof(image));
}
static void ambiguous(uint32_t a, uint32_t b)
{
    struct disk_report report;
    struct disk_load_info load = {99, 99, 99};
    struct disk_comparison comparison = {99, 99, 99};
    uint32_t generation;
    set_pair(a, b);
    assert(fs_write("/note", "live") == 0 && fs_has_unsaved_changes());
    assert(fs_cd("/docs") == 0); int cwd = fs_cwd(); fs_export(before_ram);
    unsigned int written = writes;
    assert(disk_verify(&report) == DISK_AMBIGUOUS && report.newest == -1);
    assert(report.slots[0].state == DISK_SLOT_VALID && report.slots[0].generation == a);
    assert(report.slots[1].state == DISK_SLOT_VALID && report.slots[1].generation == b);
    assert(disk_compare(&comparison) == DISK_AMBIGUOUS);
    assert(comparison.slot == 99 && comparison.generation == 99 && comparison.matches == 99);
    assert(disk_save() == DISK_AMBIGUOUS);
    assert(disk_load_report(0, &load) == DISK_UNSAVED);
    assert(disk_load_report(1, &load) == DISK_AMBIGUOUS);
    assert(load.slot == 99 && load.generation == 99 && load.fallback_or_uncertain == 99);
    fs_export(after_ram);
    assert(!memcmp(before_ram, after_ram, sizeof(before_ram)) && fs_cwd() == cwd && fs_has_unsaved_changes());
    assert(writes == written && !memcmp(image, before_disk, sizeof(image)));
    /* Exact preview and recovery remain available and never write to disk. */
    assert(disk_read_snapshot(0, preview, sizeof(preview), &generation) == DISK_OK && generation == a);
    assert(disk_read_snapshot(1, preview, sizeof(preview), &generation) == DISK_OK && generation == b);
    assert(disk_load_slot(0, 0) == DISK_UNSAVED);
    assert(disk_load_slot(0, 1) == DISK_OK && !strcmp(fs_read(fs_resolve("/note")), "first"));
    assert(!fs_has_unsaved_changes());
    assert(disk_save() == DISK_AMBIGUOUS && !fs_has_unsaved_changes());
    assert(disk_load_slot(1, 0) == DISK_OK && !strcmp(fs_read(fs_resolve("/note")), "second"));
    assert(writes == written && !memcmp(image, before_disk, sizeof(image)));
}
int main(void)
{
    fs_init(); assert(fs_mkdir("/docs") > 0 && fs_touch("/note") > 0);
    assert(fs_write("/note", "first") == 0 && disk_format() == DISK_OK && disk_save() == DISK_OK);
    assert(fs_write("/note", "second") == 0 && disk_save() == DISK_OK);
    memcpy(saved, image, sizeof(image));
    ambiguous(0, 0); ambiguous(0xffffffffu, 0xffffffffu);
    ambiguous(0, 0x80000000u); ambiguous(0x80000000u, 0);
    struct disk_report report; struct disk_load_info info;
    set_pair(0xffffffffu, 0);
    assert(disk_verify(&report) == DISK_OK && report.newest == 1);
    assert(disk_load_report(0, &info) == DISK_OK && info.slot == 1 && info.generation == 0);
    set_pair(0, 0xffffffffu);
    assert(disk_verify(&report) == DISK_OK && report.newest == 0);
    assert(disk_load_report(0, &info) == DISK_OK && info.slot == 0 && info.generation == 0);
    /* Ordinary save across wrap selects the next generation correctly. */
    set_pair(0xfffffffeu, 0xffffffffu);
    assert(disk_save() == DISK_OK);
    assert(disk_verify(&report) == DISK_OK && report.newest == 0 && report.slots[0].generation == 0);
    puts("Ambiguous snapshot ordering and wraparound safety tests passed");
    return 0;
}
