#include "ata.h"
#include "disk.h"
#include "fs.h"
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define SECTORS 140u
#define SECTOR_SIZE 512u
static uint8_t image[SECTORS * SECTOR_SIZE], output[FS_SNAPSHOT_SIZE];
static unsigned int writes;
int ata_probe(void) { return 0; }
uint32_t ata_sectors(void) { return SECTORS; }
int ata_read(uint32_t lba, uint8_t *buf)
{
    if (lba >= SECTORS)
        return -1;
    memcpy(buf, image + lba * SECTOR_SIZE, SECTOR_SIZE);
    return 0;
}
int ata_write(uint32_t lba, const uint8_t *buf)
{
    if (lba >= SECTORS)
        return -1;
    memcpy(image + lba * SECTOR_SIZE, buf, SECTOR_SIZE);
    ++writes;
    return 0;
}
int ata_flush(void) { return 0; }

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    memset(image, 0, sizeof(image));
    writes = 0;
    fs_init();
    assert(fs_touch("/note") > 0 && fs_write("/note", "seed") == 0);
    assert(disk_format() == DISK_OK && disk_save() == DISK_OK);
    assert(fs_write("/note", "second") == 0 && disk_save() == DISK_OK);
    for (size_t i = 0; i + 2 < size; i += 3) {
        size_t pos = ((size_t)data[i] | ((size_t)data[i + 1] << 8)) % sizeof(image);
        image[pos] = data[i + 2];
    }
    unsigned int before = writes;
    struct disk_report report;
    struct disk_comparison comparison;
    uint32_t generation;
    enum disk_result status = disk_verify(&report);
    if (status == DISK_AMBIGUOUS) {
        assert(report.newest == -1);
        assert(report.slots[0].state == DISK_SLOT_VALID &&
               report.slots[1].state == DISK_SLOT_VALID);
        assert(disk_save() == DISK_AMBIGUOUS);
        struct disk_load_info info;
        assert(disk_load_report(1, &info) == DISK_AMBIGUOUS);
    }
    (void)disk_compare(&comparison);
    (void)disk_read_snapshot(0, output, sizeof(output), &generation);
    (void)disk_read_snapshot(1, output, sizeof(output), &generation);
    assert(writes == before);
    return 0;
}
