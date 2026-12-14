#include "../disk.h"
#include "../ata.h"
#include "../fs.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SECTORS 300u
static uint8_t image[SECTORS][512], baseline[SECTORS][512];
static int present = 1, writes, fail_after = -1, reads, fail_reads;
static int flushes, fail_flush_after = -1, fail_lba = -1, write_operations;
int ata_probe(void) { return present ? 0 : -1; }
uint32_t ata_sectors(void) { return SECTORS; }
int ata_read(uint32_t lba, uint8_t *buf)
{
    ++reads;
    if (lba >= SECTORS || fail_reads || (int)lba == fail_lba) return -1;
    memcpy(buf, image[lba], 512); return 0;
}
int ata_write(uint32_t lba, const uint8_t *buf)
{
    ++write_operations;
    if (lba >= SECTORS || (fail_after >= 0 && writes++ >= fail_after)) return -1;
    memcpy(image[lba], buf, 512); return 0;
}
int ata_flush(void) { return fail_flush_after >= 0 && flushes++ >= fail_flush_after ? -1 : 0; }

int main(void)
{
    fs_init();
    struct disk_report report;
    assert(disk_verify(NULL) == DISK_IO_ERROR);
    assert(!fs_has_unsaved_changes());
    present = 0; assert(disk_status() == DISK_NO_DEVICE);
    assert(disk_verify(&report) == DISK_NO_DEVICE);
    assert(report.newest == -1 && report.slots[0].state == DISK_SLOT_UNKNOWN);
    assert(disk_format() == DISK_NO_DEVICE && !fs_has_unsaved_changes());
    assert(fs_touch("/temp") > 0 && fs_has_unsaved_changes());
    assert(disk_save() == DISK_NO_DEVICE && fs_has_unsaved_changes());
    assert(disk_load(0) == DISK_UNSAVED && fs_resolve("/temp") > 0);
    fs_init(); assert(!fs_has_unsaved_changes() && fs_resolve("/temp") < 0);
    present = 1;
    memcpy(image[0], "foreign data", 13);
    assert(disk_status() == DISK_UNFORMATTED);
    assert(disk_verify(&report) == DISK_UNFORMATTED);
    assert(report.slots[0].state == DISK_SLOT_UNKNOWN && report.slots[1].state == DISK_SLOT_UNKNOWN);
    assert(disk_save() == DISK_UNFORMATTED);
    assert(!memcmp(image[0], "foreign data", 13));
    assert(disk_format() == DISK_OK && fs_has_unsaved_changes());
    int writes_before = write_operations;
    assert(disk_verify(&report) == DISK_OK && report.newest == -1);
    assert(report.slots[0].state == DISK_SLOT_INVALID && report.slots[1].state == DISK_SLOT_INVALID);
    assert(write_operations == writes_before && fs_has_unsaved_changes());
    assert(disk_load(0) == DISK_UNSAVED);
    assert(disk_load(1) == DISK_NO_SNAPSHOT && fs_has_unsaved_changes());
    assert(fs_mkdir("/docs") > 0);
    assert(fs_touch("/docs/note") > 0);
    assert(fs_write("/docs/note", "original") == 0);
    assert(disk_save() == DISK_OK && !fs_has_unsaved_changes());
    assert(disk_verify(&report) == DISK_OK && report.newest == 0);
    assert(report.slots[0].state == DISK_SLOT_VALID && report.slots[0].generation == 1);
    assert(report.slots[1].state == DISK_SLOT_INVALID && !fs_has_unsaved_changes());
    assert(fs_touch("/docs/note") > 0 && !fs_has_unsaved_changes());
    assert(fs_write("/docs/note", "original") == 0 && !fs_has_unsaved_changes());
    assert(fs_cd("/docs") == 0 && !fs_has_unsaved_changes());
    assert(fs_write("/docs/note", "new version") == 0 && fs_has_unsaved_changes());
    int before_reads = reads;
    assert(disk_load(0) == DISK_UNSAVED && reads == before_reads);
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "new version"));
    memcpy(baseline, image, sizeof(image));
    /* Every possible interrupted sector write must leave the first save valid. */
    unsigned int data_count = (FS_SNAPSHOT_SIZE + 511u) / 512u;
    for (unsigned int failure = 0; failure < data_count + 2; ++failure) {
        memcpy(image, baseline, sizeof(image));
        writes = 0; fail_after = (int)failure;
        assert(disk_save() == DISK_IO_ERROR && fs_has_unsaved_changes());
        fail_after = -1;
        assert(disk_load(0) == DISK_UNSAVED);
        assert(disk_load(1) == DISK_OK && !fs_has_unsaved_changes());
        assert(!strcmp(fs_read(fs_resolve("/docs/note")), "original"));
        assert(fs_write("/docs/note", "new version") == 0);
    }
    /* Any failed flush leaves the dirty state set, including commit flush. */
    for (int failure = 0; failure < 3; ++failure) {
        memcpy(image, baseline, sizeof(image));
        flushes = 0; fail_flush_after = failure;
        assert(disk_save() == DISK_IO_ERROR && fs_has_unsaved_changes());
        fail_flush_after = -1;
    }
    memcpy(image, baseline, sizeof(image));
    assert(disk_save() == DISK_OK && !fs_has_unsaved_changes());
    assert(fs_write("/docs/note", "unsaved") == 0);
    memcpy(baseline, image, sizeof(image));
    writes_before = write_operations;
    assert(disk_verify(&report) == DISK_OK && report.newest == 1);
    assert(report.slots[0].state == DISK_SLOT_VALID && report.slots[0].generation == 1);
    assert(report.slots[1].state == DISK_SLOT_VALID && report.slots[1].generation == 2);
    assert(!memcmp(image, baseline, sizeof(image)) && writes_before == write_operations);
    assert(fs_has_unsaved_changes() && !strcmp(fs_read(fs_resolve("/docs/note")), "unsaved"));
    fail_lba = 1;
    assert(disk_verify(&report) == DISK_IO_ERROR && report.newest == -1);
    assert(report.slots[0].state == DISK_SLOT_IO_ERROR && report.slots[1].state == DISK_SLOT_VALID);
    assert(write_operations == writes_before && fs_has_unsaved_changes());
    unsigned int second_header = 1u + (1u + data_count);
    fail_lba = (int)(second_header + 1u); /* Failure within a valid payload. */
    assert(disk_verify(&report) == DISK_IO_ERROR && report.newest == -1);
    assert(report.slots[0].state == DISK_SLOT_VALID && report.slots[1].state == DISK_SLOT_IO_ERROR);
    fail_lba = -1;
    /* Generation comparison also handles the 32-bit wraparound boundary. */
    image[second_header][8] = 0xFE; image[second_header][9] = 0xFF;
    image[second_header][10] = 0xFF; image[second_header][11] = 0xFF;
    assert(disk_verify(&report) == DISK_OK && report.newest == 0);
    memcpy(image, baseline, sizeof(image));
    fail_reads = 1;
    assert(disk_verify(&report) == DISK_IO_ERROR && report.slots[0].state == DISK_SLOT_UNKNOWN);
    fail_reads = 0;
    assert(disk_load(0) == DISK_UNSAVED);
    fail_reads = 1;
    assert(disk_load(1) == DISK_IO_ERROR && fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "unsaved"));
    fail_reads = 0;
    assert(disk_load(1) == DISK_OK && !fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "new version"));
    /* Corrupt the newest slot's payload; the previous generation survives. */
    unsigned int data_sectors = (FS_SNAPSHOT_SIZE + 511u) / 512u;
    unsigned int second_slot_data = 1u + (1u + data_sectors) + 1u;
    image[second_slot_data][0] ^= 1;
    assert(disk_verify(&report) == DISK_OK && report.newest == 0);
    assert(report.slots[0].state == DISK_SLOT_VALID && report.slots[1].state == DISK_SLOT_INVALID);
    assert(disk_load(0) == DISK_OK && !fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "original"));
    static uint8_t snapshot[FS_SNAPSHOT_SIZE];
    fs_export(snapshot);
    assert(fs_snapshot_valid(snapshot));
    /* An orphaned/cyclic directory is rejected without changing live RAM. */
    snapshot[FS_SNAPSHOT_RECORD + 2] = 1;
    snapshot[FS_SNAPSHOT_RECORD + 3] = 0;
    assert(!fs_snapshot_valid(snapshot));
    assert(fs_import(snapshot) < 0 && !fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "original"));
    writes = 0; fail_after = 0;
    assert(disk_format() == DISK_IO_ERROR && fs_has_unsaved_changes());
    fail_after = -1;
    puts("disk snapshot, recovery, and validation tests passed");
}
