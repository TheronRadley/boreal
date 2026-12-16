#ifndef BOREAL_DISK_H
#define BOREAL_DISK_H
#include <stddef.h>
#include <stdint.h>
/* All operations target only the legacy primary IDE master. Formatting is
   destructive. Saving/loading uses explicit user commands, never boot-time. */
enum disk_result { DISK_OK, DISK_NO_DEVICE, DISK_UNFORMATTED, DISK_NO_SNAPSHOT, DISK_IO_ERROR, DISK_UNSAVED, DISK_AMBIGUOUS, DISK_WRITE_UNCERTAIN };
enum disk_slot_state { DISK_SLOT_UNKNOWN, DISK_SLOT_INVALID, DISK_SLOT_VALID, DISK_SLOT_IO_ERROR };
struct disk_slot_info { enum disk_slot_state state; uint32_t generation; };
struct disk_report {
    struct disk_slot_info slots[2];
    /* -1 if no valid slot, a read error, or ambiguous generation ordering. */
    int newest;
};
enum disk_result disk_status(void);
/* Read-only: validates both slot payloads. It does not load or repair them.
   DISK_AMBIGUOUS means both are valid but neither can be ordered safely. */
enum disk_result disk_verify(struct disk_report *report);
struct disk_comparison { unsigned int slot; uint32_t generation; int matches; };
/* Compare logical RAM files with the newest validated snapshot; no writes,
   imports or dirty-flag changes. Output is set only on success. */
enum disk_result disk_compare(struct disk_comparison *comparison);
/* Validate and copy exactly one slot without touching live RAM or writing disk.
   Buffer and generation are unchanged on failure; no fallback to another slot. */
enum disk_result disk_read_snapshot(unsigned int slot, uint8_t *out, size_t capacity, uint32_t *generation);
/* Session-only guard against another save after a failed disk write attempt.
   It is lost at reboot and does not prove the state or durability of the disk. */
int disk_write_uncertain(void);
/* Explicitly accept the risk after review. Fresh verification must succeed;
   this does not repair the disk, write it, or change the RAM dirty flag. */
enum disk_result disk_acknowledge_write(void);
enum disk_result disk_format(void);
enum disk_result disk_save(void);
struct disk_load_info {
    unsigned int slot;
    uint32_t generation;
    /* Initial slot read error or fallback after the preferred slot failed. */
    int fallback_or_uncertain;
};
/* With discard_changes == 0, refuse to replace a modified RAM filesystem.
   Report the exact loaded slot and generation; info is unchanged on failure.
   A fallback/uncertain load may not contain the newest snapshot. */
enum disk_result disk_load_report(int discard_changes, struct disk_load_info *info);
enum disk_result disk_load(int discard_changes);
/* Load exactly slot 0 or 1; never fall back to the other slot. */
enum disk_result disk_load_slot(unsigned int slot, int discard_changes);
#endif
