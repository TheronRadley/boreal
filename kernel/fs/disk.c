#include "disk.h"
#include "ata.h"
#include "fs.h"
#include <stdint.h>
#include <stddef.h>

#define SECTOR_SIZE 512u
#define DATA_SECTORS ((FS_SNAPSHOT_SIZE + SECTOR_SIZE - 1u) / SECTOR_SIZE)
#define SLOT_SECTORS (1u + DATA_SECTORS)
#define SLOT_START(i) (1u + (i) * SLOT_SECTORS)
#define REQUIRED_SECTORS (1u + 2u * SLOT_SECTORS)
static const uint8_t disk_magic[8] = {'B','O','R','E','A','L','D','1'};
static const uint8_t slot_magic[8] = {'B','O','R','S','N','A','P','1'};
static uint8_t sector[SECTOR_SIZE];
static uint8_t readback[SECTOR_SIZE];
static uint8_t snapshot[DATA_SECTORS * SECTOR_SIZE];
/* Volatile guard: a reboot, reset or power loss clears it. */
static int write_uncertain;
int disk_write_uncertain(void) { return write_uncertain; }

static void zero(uint8_t *p, size_t n) { while (n--) *p++ = 0; }
static int match(const uint8_t *a, const uint8_t *b, size_t n)
{
    while (n--) if (*a++ != *b++) return 0;
    return 1;
}
static void put32(uint8_t *p, uint32_t value)
{
    for (unsigned int i = 0; i < 4; ++i) p[i] = (uint8_t)(value >> (8u * i));
}
static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint32_t checksum(const uint8_t *data, size_t len)
{
    uint32_t hash = 2166136261u;
    while (len--) { hash ^= *data++; hash *= 16777619u; }
    return hash;
}
static enum disk_result probe(void)
{
    if (ata_probe() || ata_sectors() < REQUIRED_SECTORS) return DISK_NO_DEVICE;
    return DISK_OK;
}
static enum disk_result signature(void)
{
    if (ata_read(0, sector)) return DISK_IO_ERROR;
    return match(sector, disk_magic, sizeof(disk_magic)) && get32(sector + 8) == 1
        ? DISK_OK : DISK_UNFORMATTED;
}
enum disk_result disk_status(void)
{
    enum disk_result result = probe();
    return result == DISK_OK ? signature() : result;
}

enum disk_result disk_format(void)
{
    enum disk_result result = probe();
    if (result != DISK_OK) return result;
    /* Even a failed format can destroy the previous snapshot. */
    fs_mark_unsaved();
    write_uncertain = 1;
    /* Invalidate the disk signature first, then both snapshots. The new
       signature is published last, after all preceding writes are flushed. */
    zero(sector, sizeof(sector));
    if (ata_write(0, sector) || ata_flush() || ata_read(0, readback) ||
        !match(sector, readback, SECTOR_SIZE)) return DISK_IO_ERROR;
    if (ata_write(SLOT_START(0), sector) || ata_write(SLOT_START(1), sector) || ata_flush())
        return DISK_IO_ERROR;
    /* Do not publish a new signature if either old slot header survived. */
    for (unsigned int i = 0; i < 2; ++i)
        if (ata_read(SLOT_START(i), readback) || !match(sector, readback, SECTOR_SIZE))
            return DISK_IO_ERROR;
    for (unsigned int i = 0; i < sizeof(disk_magic); ++i) sector[i] = disk_magic[i];
    put32(sector + 8, 1);
    if (ata_write(0, sector) || ata_flush() || ata_read(0, readback) ||
        !match(sector, readback, SECTOR_SIZE)) return DISK_IO_ERROR;
    /* Recheck both invalidations after publishing, before clearing the guard. */
    zero(sector, sizeof(sector));
    for (unsigned int i = 0; i < 2; ++i)
        if (ata_read(SLOT_START(i), readback) || !match(sector, readback, SECTOR_SIZE))
            return DISK_IO_ERROR;
    /* Formatting is explicitly destructive; a verified format starts a new
       disk history. Readback does not prove persistence across power loss. */
    write_uncertain = 0;
    return DISK_OK;
}

/* -1 = I/O error, 0 = invalid/incomplete slot, 1 = validated snapshot. */
static int read_slot(unsigned int slot, uint32_t *generation)
{
    if (ata_read(SLOT_START(slot), sector)) return -1;
    if (!match(sector, slot_magic, sizeof(slot_magic)) || get32(sector + 12) != FS_SNAPSHOT_SIZE) return 0;
    uint32_t seq = get32(sector + 8), expected = get32(sector + 16);
    for (uint32_t i = 0; i < DATA_SECTORS; ++i)
        if (ata_read(SLOT_START(slot) + 1u + i, snapshot + i * SECTOR_SIZE)) return -1;
    if (checksum(snapshot, FS_SNAPSHOT_SIZE) != expected || !fs_snapshot_valid(snapshot)) return 0;
    *generation = seq;
    return 1;
}
/* Wrap-aware serial arithmetic assumes the actual age gap is below 2^31.
   Equal or exactly half-range generations have no unambiguous ordering. */
static int newest_of_two(uint32_t a, uint32_t b)
{
    uint32_t distance = b - a;
    if (distance == 0 || distance == 0x80000000u) return -1;
    return distance < 0x80000000u ? 1 : 0;
}

enum disk_result disk_verify(struct disk_report *report)
{
    if (!report) return DISK_IO_ERROR;
    report->newest = -1;
    for (unsigned int i = 0; i < 2; ++i) {
        report->slots[i].state = DISK_SLOT_UNKNOWN;
        report->slots[i].generation = 0;
    }
    enum disk_result result = disk_status();
    if (result != DISK_OK) return result;
    int error = 0;
    for (unsigned int i = 0; i < 2; ++i) {
        uint32_t generation = 0;
        int valid = read_slot(i, &generation);
        if (valid < 0) { report->slots[i].state = DISK_SLOT_IO_ERROR; error = 1; }
        else if (valid == 0) report->slots[i].state = DISK_SLOT_INVALID;
        else { report->slots[i].state = DISK_SLOT_VALID; report->slots[i].generation = generation; }
    }
    if (error) return DISK_IO_ERROR;
    int a = report->slots[0].state == DISK_SLOT_VALID;
    int b = report->slots[1].state == DISK_SLOT_VALID;
    report->newest = a && b ? newest_of_two(report->slots[0].generation, report->slots[1].generation)
                            : (a ? 0 : (b ? 1 : -1));
    return a && b && report->newest < 0 ? DISK_AMBIGUOUS : DISK_OK;
}

enum disk_result disk_acknowledge_write(void)
{
    if (!write_uncertain) return DISK_OK;
    struct disk_report report;
    enum disk_result result = disk_verify(&report);
    if (result != DISK_OK) return result;
    write_uncertain = 0;
    return DISK_OK;
}

enum disk_result disk_compare(struct disk_comparison *comparison)
{
    if (!comparison) return DISK_IO_ERROR;
    struct disk_report report;
    enum disk_result result = disk_verify(&report);
    if (result != DISK_OK) return result;
    if (report.newest < 0) return DISK_NO_SNAPSHOT;
    unsigned int slot = (unsigned int)report.newest;
    uint32_t generation;
    if (read_slot(slot, &generation) != 1 || generation != report.slots[slot].generation)
        return DISK_IO_ERROR;
    comparison->slot = slot;
    comparison->generation = generation;
    comparison->matches = fs_snapshot_matches(snapshot);
    return DISK_OK;
}

enum disk_result disk_read_snapshot(unsigned int slot, uint8_t *out, size_t capacity, uint32_t *generation)
{
    if (slot > 1) return DISK_NO_SNAPSHOT;
    if (!out || capacity < FS_SNAPSHOT_SIZE || !generation) return DISK_IO_ERROR;
    enum disk_result result = disk_status();
    if (result != DISK_OK) return result;
    uint32_t sequence;
    int valid = read_slot(slot, &sequence);
    if (valid < 0) return DISK_IO_ERROR;
    if (!valid) return DISK_NO_SNAPSHOT;
    for (size_t i = 0; i < FS_SNAPSHOT_SIZE; ++i) out[i] = snapshot[i];
    *generation = sequence;
    return DISK_OK;
}

enum disk_result disk_save(void)
{
    if (write_uncertain) return DISK_WRITE_UNCERTAIN;
    enum disk_result result = disk_status();
    if (result != DISK_OK) return result;
    uint32_t a = 0, b = 0;
    int va = read_slot(0, &a), vb = read_slot(1, &b);
    if (va < 0 || vb < 0) return DISK_IO_ERROR;
    int active = va && vb ? newest_of_two(a, b) : (va ? 0 : (vb ? 1 : -1));
    if (va && vb && active < 0) return DISK_AMBIGUOUS;
    unsigned int target = active == 0 ? 1u : 0u;
    uint32_t generation = active < 0 ? 1u : (active ? b : a) + 1u;
    /* Export before touching disk, and never overwrite the only validated slot.
       A failed attempt may have altered the disk even if RAM was previously
       clean; keep it marked unsaved until all verification succeeds. */
    zero(snapshot, sizeof(snapshot));
    fs_export(snapshot);
    if (!fs_snapshot_valid(snapshot)) { fs_mark_unsaved(); return DISK_IO_ERROR; }
    uint32_t expected = checksum(snapshot, FS_SNAPSHOT_SIZE);
    fs_mark_unsaved();
    write_uncertain = 1;

    /* Confirm invalidation before replacing any payload sector. */
    zero(sector, sizeof(sector));
    if (ata_write(SLOT_START(target), sector) || ata_flush() ||
        ata_read(SLOT_START(target), readback) || !match(sector, readback, SECTOR_SIZE))
        return DISK_IO_ERROR;
    for (uint32_t i = 0; i < DATA_SECTORS; ++i)
        if (ata_write(SLOT_START(target) + 1u + i, snapshot + i * SECTOR_SIZE)) return DISK_IO_ERROR;
    if (ata_flush()) return DISK_IO_ERROR;
    /* Byte-compare the flushed payload before making its header valid. */
    for (uint32_t i = 0; i < DATA_SECTORS; ++i) {
        if (ata_read(SLOT_START(target) + 1u + i, readback) ||
            !match(readback, snapshot + i * SECTOR_SIZE, SECTOR_SIZE)) return DISK_IO_ERROR;
    }
    zero(sector, sizeof(sector));
    for (unsigned int i = 0; i < sizeof(slot_magic); ++i) sector[i] = slot_magic[i];
    put32(sector + 8, generation); put32(sector + 12, FS_SNAPSHOT_SIZE);
    put32(sector + 16, expected);
    if (ata_write(SLOT_START(target), sector) || ata_flush() ||
        ata_read(SLOT_START(target), readback) || !match(sector, readback, SECTOR_SIZE))
        return DISK_IO_ERROR;
    /* Verify the published header and payload through the normal load path.
       A failure here may still leave a valid newer snapshot on disk. */
    uint32_t actual_generation = 0;
    if (read_slot(target, &actual_generation) != 1 || actual_generation != generation ||
        checksum(snapshot, FS_SNAPSHOT_SIZE) != expected) return DISK_IO_ERROR;
    fs_mark_saved();
    write_uncertain = 0;
    return DISK_OK;
}

enum disk_result disk_load_report(int discard_changes, struct disk_load_info *info)
{
    if (!info) return DISK_IO_ERROR;
    if (!discard_changes && fs_has_unsaved_changes()) return DISK_UNSAVED;
    enum disk_result result = disk_status();
    if (result != DISK_OK) return result;
    uint32_t generation[2] = {0, 0}, digest[2] = {0, 0};
    int valid[2];
    for (unsigned int slot = 0; slot < 2; ++slot) {
        valid[slot] = read_slot(slot, &generation[slot]);
        if (valid[slot] == 1) digest[slot] = checksum(snapshot, FS_SNAPSHOT_SIZE);
    }
    int both = valid[0] == 1 && valid[1] == 1;
    int preferred = both ? newest_of_two(generation[0], generation[1]) :
                    (valid[0] == 1 ? 0 : (valid[1] == 1 ? 1 : -1));
    if (both && preferred < 0) return DISK_AMBIGUOUS;
    if (preferred < 0) return valid[0] < 0 || valid[1] < 0 ? DISK_IO_ERROR : DISK_NO_SNAPSHOT;
    /* Revalidate the candidate before import. Never silently load a different
       generation or payload than the one used for the selection. The checksum
       is an integrity check, not protection against adversarial collisions. */
    for (unsigned int attempt = 0; attempt < 2; ++attempt) {
        unsigned int slot = (unsigned int)(preferred ^ (int)attempt);
        if (valid[slot] != 1) continue;
        uint32_t actual;
        if (read_slot(slot, &actual) != 1 || actual != generation[slot] ||
            checksum(snapshot, FS_SNAPSHOT_SIZE) != digest[slot]) continue;
        if (fs_import(snapshot) < 0) continue;
        fs_mark_saved();
        info->slot = slot;
        info->generation = actual;
        info->fallback_or_uncertain = attempt != 0 || valid[0] < 0 || valid[1] < 0;
        return DISK_OK;
    }
    return DISK_IO_ERROR;
}

enum disk_result disk_load(int discard_changes)
{
    struct disk_load_info info;
    return disk_load_report(discard_changes, &info);
}

/* Explicit recovery is read-only on disk and never falls back to another slot.
   Validate the entire payload before replacing the live RAM filesystem. */
enum disk_result disk_load_slot(unsigned int slot, int discard_changes)
{
    if (slot > 1) return DISK_NO_SNAPSHOT;
    if (!discard_changes && fs_has_unsaved_changes()) return DISK_UNSAVED;
    enum disk_result result = disk_status();
    if (result != DISK_OK) return result;
    uint32_t generation;
    int valid = read_slot(slot, &generation);
    if (valid < 0) return DISK_IO_ERROR;
    if (!valid) return DISK_NO_SNAPSHOT;
    if (fs_import(snapshot) < 0) return DISK_IO_ERROR;
    fs_mark_saved();
    return DISK_OK;
}
