#include "../disk.h"
#include "../ata.h"
#include "../fs.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SECTORS 300u
static uint8_t image[SECTORS][512], baseline[SECTORS][512];
static int present = 1, writes, fail_after = -1;
int ata_probe(void) { return present ? 0 : -1; }
uint32_t ata_sectors(void) { return SECTORS; }
int ata_read(uint32_t lba, uint8_t *buf)
{
    if (lba >= SECTORS) return -1;
    memcpy(buf, image[lba], 512); return 0;
}
int ata_write(uint32_t lba, const uint8_t *buf)
{
    if (lba >= SECTORS || (fail_after >= 0 && writes++ >= fail_after)) return -1;
    memcpy(image[lba], buf, 512); return 0;
}
int ata_flush(void) { return 0; }

int main(void)
{
    fs_init();
    present = 0; assert(disk_status() == DISK_NO_DEVICE); present = 1;
    memcpy(image[0], "foreign data", 13);
    assert(disk_status() == DISK_UNFORMATTED);
    assert(disk_save() == DISK_UNFORMATTED);
    assert(!memcmp(image[0], "foreign data", 13));
    assert(disk_format() == DISK_OK);
    assert(disk_load() == DISK_NO_SNAPSHOT);
    assert(fs_mkdir("/docs") > 0);
    assert(fs_touch("/docs/note") > 0);
    assert(fs_write("/docs/note", "original") == 0);
    assert(disk_save() == DISK_OK);
    assert(fs_write("/docs/note", "new version") == 0);
    memcpy(baseline, image, sizeof(image));
    /* Every possible interrupted sector write must leave the first save valid. */
    unsigned int data_count = (FS_SNAPSHOT_SIZE + 511u) / 512u;
    for (unsigned int failure = 0; failure < data_count + 2; ++failure) {
        memcpy(image, baseline, sizeof(image));
        writes = 0; fail_after = (int)failure;
        assert(disk_save() == DISK_IO_ERROR);
        fail_after = -1;
        assert(disk_load() == DISK_OK);
        assert(!strcmp(fs_read(fs_resolve("/docs/note")), "original"));
        assert(fs_write("/docs/note", "new version") == 0);
    }
    memcpy(image, baseline, sizeof(image));
    assert(disk_save() == DISK_OK);
    assert(fs_write("/docs/note", "unsaved") == 0);
    assert(disk_load() == DISK_OK);
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "new version"));
    /* Corrupt the newest slot's payload; the previous generation survives. */
    unsigned int data_sectors = (FS_SNAPSHOT_SIZE + 511u) / 512u;
    unsigned int second_slot_data = 1u + (1u + data_sectors) + 1u;
    image[second_slot_data][0] ^= 1;
    assert(disk_load() == DISK_OK);
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "original"));
    static uint8_t snapshot[FS_SNAPSHOT_SIZE];
    fs_export(snapshot);
    assert(fs_snapshot_valid(snapshot));
    /* An orphaned/cyclic directory is rejected without changing live RAM. */
    snapshot[FS_SNAPSHOT_RECORD + 2] = 1;
    snapshot[FS_SNAPSHOT_RECORD + 3] = 0;
    assert(!fs_snapshot_valid(snapshot));
    assert(fs_import(snapshot) < 0);
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "original"));
    puts("disk snapshot, recovery, and validation tests passed");
}
