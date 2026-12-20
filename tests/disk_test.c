#include "disk.h"
#include "ata.h"
#include "fs.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SECTORS 300u
static uint8_t image[SECTORS][512], baseline[SECTORS][512];
static uint8_t preview[FS_SNAPSHOT_SIZE], sentinel[FS_SNAPSHOT_SIZE];
static int present = 1, writes, fail_after = -1, reads, fail_reads;
static int flushes, fail_flush_after = -1, fail_lba = -1, write_operations;
static int corrupt_on_write = -1, ignore_on_write = -1, fail_read_at_write_count = -1;
static int complete_then_fail = -1;
static int read_after_write = -1, read_after_count, fail_after_read = -1;
static int watch_lba = -1, watch_hits, mutate_on_hit, fail_on_hit, mutate_payload;
static unsigned int source_header, source_sectors;
int ata_probe(void) { return present ? 0 : -1; }
uint32_t ata_sectors(void) { return SECTORS; }
int ata_read(uint32_t lba, uint8_t *buf)
{
    ++reads;
    if (write_operations == read_after_write && ++read_after_count == fail_after_read) return -1;
    if (lba >= SECTORS || fail_reads || (int)lba == fail_lba ||
        write_operations == fail_read_at_write_count) return -1;
    if ((int)lba == watch_lba) {
        ++watch_hits;
        if (watch_hits == fail_on_hit) return -1;
        if (watch_hits == mutate_on_hit) {
            if (mutate_payload) {
                /* Substitute another valid payload, keeping the chosen generation. */
                uint8_t generation[4]; memcpy(generation, &image[lba][8], 4);
                for (unsigned int i = 0; i < source_sectors; ++i)
                    memcpy(image[lba + i], image[source_header + i], 512);
                memcpy(&image[lba][8], generation, 4);
            } else ++image[lba][8];
        }
    }
    memcpy(buf, image[lba], 512); return 0;
}
int ata_write(uint32_t lba, const uint8_t *buf)
{
    ++write_operations;
    if (lba >= SECTORS || (fail_after >= 0 && writes++ >= fail_after)) return -1;
    if (write_operations == ignore_on_write) return 0;
    memcpy(image[lba], buf, 512);
    if (write_operations == corrupt_on_write) image[lba][0] ^= 1;
    return write_operations == complete_then_fail ? -1 : 0;
}
int ata_flush(void) { return fail_flush_after >= 0 && flushes++ >= fail_flush_after ? -1 : 0; }

/* A blocked retry must not even read the device or alter disk, RAM, cwd or
   the dirty flag. This applies independently of whether a prior write landed. */
static void assert_save_blocked(void)
{
    static uint8_t disk_before[SECTORS][512], ram_before[FS_SNAPSHOT_SIZE], ram_after[FS_SNAPSHOT_SIZE];
    memcpy(disk_before, image, sizeof(image));
    fs_export(ram_before);
    int cwd = fs_cwd(), dirty = fs_has_unsaved_changes();
    int old_reads = reads, old_writes = write_operations;
    assert(disk_write_uncertain());
    assert(disk_save() == DISK_WRITE_UNCERTAIN);
    assert(disk_save() == DISK_WRITE_UNCERTAIN);
    fs_export(ram_after);
    assert(reads == old_reads && write_operations == old_writes);
    assert(!memcmp(image, disk_before, sizeof(image)) && !memcmp(ram_before, ram_after, sizeof(ram_before)));
    assert(cwd == fs_cwd() && dirty == fs_has_unsaved_changes());
}
static void acknowledge(void)
{
    int old_writes = write_operations, dirty = fs_has_unsaved_changes(), cwd = fs_cwd();
    assert_save_blocked();
    assert(disk_acknowledge_write() == DISK_OK && !disk_write_uncertain());
    assert(write_operations == old_writes && dirty == fs_has_unsaved_changes() && cwd == fs_cwd());
}

int main(void)
{
    fs_init();
    struct disk_report report;
    struct disk_comparison comparison = { 99, 99, 99 };
    uint32_t generation = 99;
    memset(preview, 0xA5, sizeof(preview)); memset(sentinel, 0xA5, sizeof(sentinel));
    int preview_reads = reads;
    assert(disk_read_snapshot(2, preview, sizeof(preview), &generation) == DISK_NO_SNAPSHOT);
    assert(disk_read_snapshot(0, NULL, sizeof(preview), &generation) == DISK_IO_ERROR);
    assert(disk_read_snapshot(0, preview, sizeof(preview) - 1, &generation) == DISK_IO_ERROR);
    assert(disk_read_snapshot(0, preview, sizeof(preview), NULL) == DISK_IO_ERROR);
    assert(generation == 99 && reads == preview_reads && !memcmp(preview, sentinel, sizeof(preview)));
    assert(disk_compare(NULL) == DISK_IO_ERROR);
    assert(disk_verify(NULL) == DISK_IO_ERROR);
    assert(!fs_has_unsaved_changes());
    present = 0; assert(disk_status() == DISK_NO_DEVICE);
    assert(disk_compare(&comparison) == DISK_NO_DEVICE && comparison.slot == 99);
    assert(disk_read_snapshot(0, preview, sizeof(preview), &generation) == DISK_NO_DEVICE);
    assert(generation == 99 && !memcmp(preview, sentinel, sizeof(preview)));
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
    assert(disk_compare(&comparison) == DISK_UNFORMATTED && comparison.slot == 99);
    assert(disk_read_snapshot(0, preview, sizeof(preview), &generation) == DISK_UNFORMATTED);
    assert(generation == 99 && !memcmp(preview, sentinel, sizeof(preview)));
    assert(disk_save() == DISK_UNFORMATTED);
    assert(!memcmp(image[0], "foreign data", 13));
    assert(disk_format() == DISK_OK && fs_has_unsaved_changes());
    int writes_before = write_operations;
    assert(disk_verify(&report) == DISK_OK && report.newest == -1);
    assert(report.slots[0].state == DISK_SLOT_INVALID && report.slots[1].state == DISK_SLOT_INVALID);
    assert(write_operations == writes_before && fs_has_unsaved_changes());
    assert(disk_load(0) == DISK_UNSAVED);
    assert(disk_compare(&comparison) == DISK_NO_SNAPSHOT && comparison.slot == 99);
    assert(disk_read_snapshot(0, preview, sizeof(preview), &generation) == DISK_NO_SNAPSHOT);
    assert(generation == 99 && !memcmp(preview, sentinel, sizeof(preview)));
    assert(disk_load(1) == DISK_NO_SNAPSHOT && fs_has_unsaved_changes());
    assert(fs_mkdir("/docs") > 0);
    assert(fs_touch("/docs/note") > 0);
    assert(fs_write("/docs/note", "original") == 0);
    assert(disk_save() == DISK_OK && !fs_has_unsaved_changes());
    assert(disk_verify(&report) == DISK_OK && report.newest == 0);
    assert(report.slots[0].state == DISK_SLOT_VALID && report.slots[0].generation == 1);
    assert(report.slots[1].state == DISK_SLOT_INVALID && !fs_has_unsaved_changes());
    int compare_writes = write_operations;
    assert(disk_compare(&comparison) == DISK_OK && comparison.matches &&
           comparison.slot == 0 && comparison.generation == 1);
    assert(write_operations == compare_writes && !fs_has_unsaved_changes());
    assert(fs_write("/docs/note", "changed") == 0);
    assert(disk_compare(&comparison) == DISK_OK && !comparison.matches);
    assert(fs_write("/docs/note", "original") == 0);
    assert(disk_compare(&comparison) == DISK_OK && comparison.matches);
    assert(fs_touch("/extra") > 0);
    assert(disk_compare(&comparison) == DISK_OK && !comparison.matches);
    assert(fs_remove("/extra") == 0);
    assert(fs_remove("/docs/note") == 0 && fs_mkdir("/docs/note") > 0);
    assert(disk_compare(&comparison) == DISK_OK && !comparison.matches);
    assert(fs_remove("/docs/note") == 0 && fs_touch("/docs/note") > 0);
    assert(fs_write("/docs/note", "original") == 0);
    assert(disk_compare(&comparison) == DISK_OK && comparison.matches);
    assert(fs_has_unsaved_changes() && write_operations == compare_writes);
    /* Equivalent trees compare equal even if node allocation order differs. */
    assert(fs_remove("/docs/note") == 0 && fs_mkdir("/spare") > 0);
    assert(fs_touch("/docs/note") > 0 && fs_write("/docs/note", "original") == 0);
    assert(fs_remove("/spare") == 0 && disk_compare(&comparison) == DISK_OK && comparison.matches);
    assert(fs_cd("/docs") == 0);
    assert(disk_compare(&comparison) == DISK_OK && comparison.matches && fs_cwd() == fs_resolve("/docs"));
    assert(disk_load(1) == DISK_OK && !fs_has_unsaved_changes());
    /* Even a previously clean filesystem becomes conservatively dirty after
       a failed save attempt that began writing to the disk. */
    writes = 0; fail_after = 0;
    assert(disk_save() == DISK_IO_ERROR && fs_has_unsaved_changes());
    fail_after = -1;
    assert(disk_load(1) == DISK_OK && !fs_has_unsaved_changes());
    assert_save_blocked(); /* Loading does not acknowledge the failure. */
    fail_reads = 1;
    assert(disk_acknowledge_write() == DISK_IO_ERROR && disk_write_uncertain());
    fail_reads = 0;
    assert(disk_verify(&report) == DISK_OK && disk_write_uncertain());
    acknowledge();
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
        acknowledge();
    }
    /* A device that silently corrupts any reported-success write is detected.
       The previous complete slot and the live RAM files remain untouched. */
    for (unsigned int failure = 0; failure < data_count + 2; ++failure) {
        memcpy(image, baseline, sizeof(image));
        corrupt_on_write = write_operations + (int)failure + 1;
        assert(disk_save() == DISK_IO_ERROR && fs_has_unsaved_changes());
        corrupt_on_write = -1;
        assert(!memcmp(image[1], baseline[1], (data_count + 1u) * 512u));
        assert(!strcmp(fs_read(fs_resolve("/docs/note")), "new version"));
        acknowledge();
    }
    /* Fail each distinct verification read stage; after commit the new slot
       may already be valid, but the previous snapshot must remain intact. */
    const unsigned int phases[] = { 1u, data_count + 1u, data_count + 2u };
    for (unsigned int i = 0; i < sizeof(phases) / sizeof(phases[0]); ++i) {
        memcpy(image, baseline, sizeof(image));
        fail_read_at_write_count = write_operations + (int)phases[i];
        assert(disk_save() == DISK_IO_ERROR && fs_has_unsaved_changes());
        fail_read_at_write_count = -1;
        assert(!memcmp(image[1], baseline[1], (data_count + 1u) * 512u));
        assert(!strcmp(fs_read(fs_resolve("/docs/note")), "new version"));
        acknowledge();
    }
    /* Any failed flush leaves the dirty state set, including commit flush. */
    for (int failure = 0; failure < 3; ++failure) {
        memcpy(image, baseline, sizeof(image));
        flushes = 0; fail_flush_after = failure;
        assert(disk_save() == DISK_IO_ERROR && fs_has_unsaved_changes());
        fail_flush_after = -1;
        acknowledge();
    }
    /* Each pre-commit payload verification read can fail independently. */
    for (unsigned int failure = 1; failure <= data_count; ++failure) {
        memcpy(image, baseline, sizeof(image));
        read_after_write = write_operations + (int)data_count + 1;
        read_after_count = 0; fail_after_read = (int)failure;
        assert(disk_save() == DISK_IO_ERROR && fs_has_unsaved_changes());
        read_after_write = -1; fail_after_read = -1;
        assert(disk_verify(&report) == DISK_OK && report.newest == 0);
        acknowledge();
    }
    /* Fail every read after publication: immediate header comparison, then
       the load-path header and each payload sector. */
    for (unsigned int failure = 1; failure <= data_count + 2; ++failure) {
        memcpy(image, baseline, sizeof(image));
        read_after_write = write_operations + (int)data_count + 2;
        read_after_count = 0; fail_after_read = (int)failure;
        assert(disk_save() == DISK_IO_ERROR && fs_has_unsaved_changes());
        read_after_write = -1; fail_after_read = -1;
        assert(disk_verify(&report) == DISK_OK && report.newest == 1);
        assert_save_blocked();
        acknowledge();
    }
    /* Every sector may reach the device even if its write reports failure,
       including the final header which makes the new snapshot valid. */
    for (unsigned int failure = 0; failure < data_count + 2; ++failure) {
        memcpy(image, baseline, sizeof(image));
        complete_then_fail = write_operations + (int)failure + 1;
        assert(disk_save() == DISK_IO_ERROR && fs_has_unsaved_changes());
        complete_then_fail = -1;
        assert(!memcmp(image[1], baseline[1], (data_count + 1u) * 512u));
        assert(disk_verify(&report) == DISK_OK && disk_write_uncertain());
        if (failure == data_count + 1) {
            assert(report.newest == 1);
            unsigned int header = 1u + 1u + data_count;
            memcpy(&image[header][8], &image[1][8], 4);
            assert(disk_acknowledge_write() == DISK_AMBIGUOUS && disk_write_uncertain());
            assert_save_blocked();
            image[header][8] = 2; image[header][9] = 0;
            image[header][10] = 0; image[header][11] = 0;
        }
        acknowledge();
    }
    memcpy(image, baseline, sizeof(image));
    assert(disk_save() == DISK_OK && !fs_has_unsaved_changes());
    assert(fs_write("/docs/note", "unsaved") == 0);
    memcpy(baseline, image, sizeof(image));
    /* Explicit recovery is read-only, does not silently bypass dirty RAM,
       and must load exactly the requested generation. */
    int recovery_writes = write_operations;
    int cwd_before_preview = fs_cwd();
    assert(disk_read_snapshot(0, preview, sizeof(preview), &generation) == DISK_OK && generation == 1);
    assert(fs_snapshot_valid(preview));
    int saved_docs = fs_snapshot_child_at(preview, 0, 0);
    int saved_note = fs_snapshot_child_at(preview, saved_docs, 0);
    assert(!strcmp(fs_snapshot_read(preview, saved_note), "original"));
    assert(disk_read_snapshot(1, preview, sizeof(preview), &generation) == DISK_OK && generation == 2);
    saved_docs = fs_snapshot_child_at(preview, 0, 0);
    saved_note = fs_snapshot_child_at(preview, saved_docs, 0);
    assert(!strcmp(fs_snapshot_read(preview, saved_note), "new version"));
    assert(fs_has_unsaved_changes() && fs_cwd() == cwd_before_preview);
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "unsaved"));
    assert(write_operations == recovery_writes && !memcmp(image, baseline, sizeof(image)));
    memset(preview, 0xA5, sizeof(preview)); generation = 99;
    fail_lba = 1;
    assert(disk_read_snapshot(0, preview, sizeof(preview), &generation) == DISK_IO_ERROR);
    assert(generation == 99 && !memcmp(preview, sentinel, sizeof(preview)));
    fail_lba = -1;
    int recovery_reads = reads;
    assert(disk_load_slot(2, 1) == DISK_NO_SNAPSHOT && reads == recovery_reads);
    assert(disk_load_slot(0, 0) == DISK_UNSAVED && reads == recovery_reads);
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "unsaved"));
    fail_lba = 1;
    assert(disk_load_slot(0, 1) == DISK_IO_ERROR && fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "unsaved"));
    fail_lba = -1;
    assert(disk_load_slot(0, 1) == DISK_OK && !fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "original"));
    assert(disk_compare(&comparison) == DISK_OK && !comparison.matches && comparison.slot == 1);
    assert(!fs_has_unsaved_changes()); /* Loading an older slot can be clean but differ. */
    assert(disk_load_slot(1, 0) == DISK_OK && !fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "new version"));
    assert(write_operations == recovery_writes && !memcmp(image, baseline, sizeof(image)));
    assert(fs_write("/docs/note", "unsaved") == 0);
    /* The next target holds an older valid snapshot. A lost invalidation must
       abort before payload writes, and a lost commit must not report success. */
    ignore_on_write = write_operations + 1;
    assert(disk_save() == DISK_IO_ERROR && fs_has_unsaved_changes());
    ignore_on_write = -1;
    assert(!memcmp(image, baseline, sizeof(image)));
    acknowledge();
    /* The note resides in node 2; dropping its changed payload sector must
       be detected before the new header is published. */
    unsigned int note_sector = (2u * FS_SNAPSHOT_RECORD + 4u + FS_NAME_MAX + 1u) / 512u;
    ignore_on_write = write_operations + 2 + (int)note_sector;
    assert(disk_save() == DISK_IO_ERROR && fs_has_unsaved_changes());
    ignore_on_write = -1;
    assert(!memcmp(image[1u + (1u + data_count)], baseline[1u + (1u + data_count)], (data_count + 1u) * 512u));
    memcpy(image, baseline, sizeof(image));
    acknowledge();
    ignore_on_write = write_operations + (int)data_count + 2;
    assert(disk_save() == DISK_IO_ERROR && fs_has_unsaved_changes());
    ignore_on_write = -1;
    assert(!memcmp(image[1u + (1u + data_count)], baseline[1u + (1u + data_count)], (data_count + 1u) * 512u));
    memcpy(image, baseline, sizeof(image));
    acknowledge();
    writes_before = write_operations;
    assert(disk_verify(&report) == DISK_OK && report.newest == 1);
    assert(report.slots[0].state == DISK_SLOT_VALID && report.slots[0].generation == 1);
    assert(report.slots[1].state == DISK_SLOT_VALID && report.slots[1].generation == 2);
    assert(!memcmp(image, baseline, sizeof(image)) && writes_before == write_operations);
    assert(fs_has_unsaved_changes() && !strcmp(fs_read(fs_resolve("/docs/note")), "unsaved"));
    fail_lba = 1;
    comparison.slot = 99;
    assert(disk_compare(&comparison) == DISK_IO_ERROR && comparison.slot == 99);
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
    /* Latest-load reporting preserves old callers but exposes fallback and
       refuses a candidate changed between the two validation passes. */
    int load_writes = write_operations;
    struct disk_load_info load_info = {99, 99, 99};
    assert(disk_load_report(0, NULL) == DISK_IO_ERROR);
    assert(disk_load_report(0, &load_info) == DISK_OK);
    assert(load_info.slot == 1 && load_info.generation == 2 && !load_info.fallback_or_uncertain);
    assert(write_operations == load_writes);
    assert(fs_write("/docs/note", "unsaved") == 0);
    load_info.slot = 99; load_info.generation = 99; load_info.fallback_or_uncertain = 99;
    assert(disk_load_report(0, &load_info) == DISK_UNSAVED);
    assert(load_info.slot == 99 && load_info.generation == 99 && load_info.fallback_or_uncertain == 99);
    /* Read error during discovery leaves newest uncertain. */
    fail_lba = (int)second_header;
    assert(disk_load_report(1, &load_info) == DISK_OK);
    assert(load_info.slot == 0 && load_info.generation == 1 && load_info.fallback_or_uncertain);
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "original"));
    fail_lba = -1;
    /* A transient failure on the chosen slot's second read triggers fallback. */
    watch_lba = (int)second_header; watch_hits = 0; fail_on_hit = 2;
    assert(disk_load_report(0, &load_info) == DISK_OK);
    assert(load_info.slot == 0 && load_info.generation == 1 && load_info.fallback_or_uncertain);
    fail_on_hit = 0;
    /* A changed generation on the chosen slot must not be imported. */
    memcpy(image, baseline, sizeof(image)); watch_hits = 0; mutate_on_hit = 2;
    assert(disk_load_report(0, &load_info) == DISK_OK);
    assert(load_info.slot == 0 && load_info.generation == 1 && load_info.fallback_or_uncertain);
    /* Also reject a different but valid payload with the same generation. */
    memcpy(image, baseline, sizeof(image)); watch_hits = 0; mutate_payload = 1;
    source_header = 1; source_sectors = data_count + 1;
    assert(disk_load_report(0, &load_info) == DISK_OK);
    assert(load_info.slot == 0 && load_info.generation == 1 && load_info.fallback_or_uncertain);
    /* With no alternative, failed revalidation must leave dirty RAM and the
       output report intact even with an explicit discard request. */
    memcpy(image, baseline, sizeof(image)); image[1][0] = 0;
    watch_hits = 0; mutate_payload = 0;
    assert(fs_cd("/docs") == 0 && fs_write("/docs/note", "keep") == 0);
    int cwd_before_failure = fs_cwd(); fs_export(preview);
    load_info.slot = 99; load_info.generation = 99; load_info.fallback_or_uncertain = 99;
    assert(disk_load_report(1, &load_info) == DISK_IO_ERROR);
    fs_export(sentinel);
    assert(!memcmp(preview, sentinel, sizeof(preview)) && fs_has_unsaved_changes() && fs_cwd() == cwd_before_failure);
    assert(load_info.slot == 99 && load_info.generation == 99 && load_info.fallback_or_uncertain == 99);
    assert(write_operations == load_writes);
    watch_lba = -1; mutate_on_hit = 0; memcpy(image, baseline, sizeof(image));
    assert(disk_load(1) == DISK_OK && !fs_has_unsaved_changes());
    memset(sentinel, 0xA5, sizeof(sentinel));
    /* Corrupt the newest slot's payload; the previous generation survives. */
    unsigned int data_sectors = (FS_SNAPSHOT_SIZE + 511u) / 512u;
    unsigned int second_slot_data = 1u + (1u + data_sectors) + 1u;
    image[second_slot_data][0] ^= 1;
    memset(preview, 0xA5, sizeof(preview)); generation = 99;
    assert(disk_read_snapshot(1, preview, sizeof(preview), &generation) == DISK_NO_SNAPSHOT);
    assert(generation == 99 && !memcmp(preview, sentinel, sizeof(preview)));
    assert(disk_verify(&report) == DISK_OK && report.newest == 0);
    assert(report.slots[0].state == DISK_SLOT_VALID && report.slots[1].state == DISK_SLOT_INVALID);
    assert(disk_compare(&comparison) == DISK_OK && comparison.slot == 0 && !comparison.matches);
    assert(fs_write("/docs/note", "scratch") == 0);
    assert(disk_load_slot(1, 1) == DISK_NO_SNAPSHOT && fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "scratch"));
    assert(disk_load_slot(0, 1) == DISK_OK && !fs_has_unsaved_changes());
    assert(!strcmp(fs_read(fs_resolve("/docs/note")), "original"));
    assert(disk_load_slot(1, 0) == DISK_NO_SNAPSHOT && !fs_has_unsaved_changes());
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
    /* Use two valid slots so a lost header invalidation is observable. */
    assert(fs_write("/docs/note", "second format fixture") == 0);
    assert(disk_save() == DISK_OK);
    assert(disk_verify(&report) == DISK_OK && report.slots[0].state == DISK_SLOT_VALID &&
           report.slots[1].state == DISK_SLOT_VALID);
    assert(fs_cd("/docs") == 0);
    fs_export(preview);
    int format_cwd = fs_cwd();
    /* Formatting can fail after any write reached the disk or any flush.
       A successful explicit destructive reformat starts a new history. */
    memcpy(baseline, image, sizeof(image));
    /* Reported-success writes may be silently dropped or corrupted. Confirm
       abort before publication on invalidations, and never clear the guard. */
    for (int corrupt = 0; corrupt < 2; ++corrupt) for (int failure = 0; failure < 4; ++failure) {
        memcpy(image, baseline, sizeof(image));
        int start = write_operations;
        if (corrupt) corrupt_on_write = start + failure + 1;
        else ignore_on_write = start + failure + 1;
        assert(disk_format() == DISK_IO_ERROR && disk_write_uncertain() && fs_has_unsaved_changes());
        corrupt_on_write = ignore_on_write = -1;
        /* Writes 2 and 3 share a flush, but publication is write 4. */
        assert(write_operations - start == (failure == 0 ? 1 : failure < 3 ? 3 : 4));
        if (failure == 0) assert(!memcmp(image[1], baseline[1], (data_count + 1u) * 512u));
        if (failure > 0 && failure < 3) {
            assert(disk_status() == DISK_UNFORMATTED && image[0][0] == 0);
        }
        fs_export(sentinel);
        assert(!memcmp(preview, sentinel, sizeof(preview)) && fs_cwd() == format_cwd);
        assert_save_blocked();
        assert(disk_format() == DISK_OK && !disk_write_uncertain());
    }
    /* Inject failure into every pre- and post-publication readback. */
    const int format_write_counts[] = {1, 3, 3, 4, 4, 4};
    const int format_read_counts[] = {1, 1, 2, 1, 2, 3};
    for (unsigned int i = 0; i < sizeof(format_write_counts) / sizeof(format_write_counts[0]); ++i) {
        memcpy(image, baseline, sizeof(image));
        int start = write_operations;
        read_after_write = start + format_write_counts[i];
        read_after_count = 0; fail_after_read = format_read_counts[i];
        assert(disk_format() == DISK_IO_ERROR && disk_write_uncertain() && fs_has_unsaved_changes());
        read_after_write = fail_after_read = -1;
        assert(write_operations - start == format_write_counts[i]);
        if (format_write_counts[i] < 4) assert(image[0][0] == 0);
        fs_export(sentinel);
        assert(!memcmp(preview, sentinel, sizeof(preview)) && fs_cwd() == format_cwd);
        assert_save_blocked();
        assert(disk_format() == DISK_OK && !disk_write_uncertain());
    }
    /* A header that changes after pre-publication verification is detected by
       the final pass, even though the newly published signature is readable. */
    for (unsigned int slot = 0; slot < 2; ++slot) {
        memcpy(image, baseline, sizeof(image));
        watch_lba = (int)(1u + slot * (1u + data_count));
        watch_hits = 0; mutate_on_hit = 2; mutate_payload = 0;
        assert(disk_format() == DISK_IO_ERROR && disk_write_uncertain());
        watch_lba = -1; mutate_on_hit = 0;
        assert(disk_status() == DISK_OK);
        assert_save_blocked();
        assert(disk_format() == DISK_OK && !disk_write_uncertain());
    }
    memcpy(image, baseline, sizeof(image));
    assert(disk_format() == DISK_OK && !disk_write_uncertain());
    assert(disk_verify(&report) == DISK_OK && report.newest == -1 &&
           report.slots[0].state == DISK_SLOT_INVALID && report.slots[1].state == DISK_SLOT_INVALID);
    assert(fs_has_unsaved_changes() && fs_cwd() == format_cwd);
    fs_export(sentinel); assert(!memcmp(preview, sentinel, sizeof(preview)));
    for (int failure = 0; failure < 4; ++failure) {
        memcpy(image, baseline, sizeof(image));
        complete_then_fail = write_operations + failure + 1;
        assert(disk_format() == DISK_IO_ERROR && fs_has_unsaved_changes());
        complete_then_fail = -1;
        assert_save_blocked();
        if (failure < 3) {
            assert(disk_acknowledge_write() == DISK_UNFORMATTED && disk_write_uncertain());
        } else {
            assert(disk_acknowledge_write() == DISK_OK && !disk_write_uncertain());
        }
        assert(disk_format() == DISK_OK && !disk_write_uncertain());
    }
    for (int failure = 0; failure < 3; ++failure) {
        memcpy(image, baseline, sizeof(image));
        flushes = 0; fail_flush_after = failure;
        assert(disk_format() == DISK_IO_ERROR && fs_has_unsaved_changes());
        fail_flush_after = -1;
        assert_save_blocked();
        assert(disk_format() == DISK_OK && !disk_write_uncertain());
    }
    memcpy(image, baseline, sizeof(image));
    writes = 0; fail_after = 0;
    assert(disk_format() == DISK_IO_ERROR && fs_has_unsaved_changes());
    fail_after = -1;
    assert_save_blocked();
    present = 0;
    assert(disk_format() == DISK_NO_DEVICE && disk_write_uncertain());
    assert(disk_acknowledge_write() == DISK_NO_DEVICE && disk_write_uncertain());
    present = 1;
    puts("disk snapshot, recovery, and validation tests passed");
}
