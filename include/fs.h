#ifndef BOREAL_FS_H
#define BOREAL_FS_H
#include <stddef.h>
#include <stdint.h>
#define FS_MAX_NODES 32
#define FS_NAME_MAX 31
#define FS_FILE_MAX 1023
#define FS_PATH_MAX (FS_MAX_NODES * (FS_NAME_MAX + 1) + 1)
#define FS_SNAPSHOT_RECORD (4u + FS_NAME_MAX + 1u + FS_FILE_MAX + 1u)
#define FS_SNAPSHOT_SIZE (FS_MAX_NODES * FS_SNAPSHOT_RECORD)

struct fs_usage {
    unsigned int nodes, files, directories;
    uint32_t text_bytes;
};
/* A bounded in-memory filesystem. Persistence is explicit via disk save/load. */
void fs_init(void);
int fs_resolve(const char *path);
int fs_mkdir(const char *path);
int fs_touch(const char *path);
int fs_write(const char *path, const char *text);
int fs_remove(const char *path);
/* Copy files; move files/directories. Never overwrite an existing destination. */
int fs_copy(const char *source, const char *target);
int fs_move(const char *source, const char *target);
int fs_cd(const char *path);
int fs_is_dir(int node);
const char *fs_read(int node);
const char *fs_name(int node);
int fs_parent(int node);
int fs_cwd(void);
/* Absolute path for a live node. Failure leaves the output untouched. */
int fs_get_path(int node, char *out, size_t capacity);
/* Counts include root and exclude unused nodes. This is RAM usage, not disk space. */
void fs_get_usage(struct fs_usage *usage);
/* Conservative change flag: clean means no mutations since boot or the last
   successful disk save/load, not proof that a disk backup exists. */
int fs_has_unsaved_changes(void);
void fs_mark_saved(void);
void fs_mark_unsaved(void);
void fs_list(int node, void (*callback)(const char *, int));
/* Return the zero-based child node, or -1 for invalid input / end of list.
   Ordering follows node allocation and may change after filesystem mutations. */
int fs_child_at(int node, unsigned int index);
void fs_export(uint8_t *out);
int fs_snapshot_valid(const uint8_t *data);
/* Read-only accessors require an immutable FS_SNAPSHOT_SIZE buffer that has
   already passed fs_snapshot_valid. Node indices are local to the snapshot. */
int fs_snapshot_is_dir(const uint8_t *data, int node);
const char *fs_snapshot_name(const uint8_t *data, int node);
const char *fs_snapshot_read(const uint8_t *data, int node);
int fs_snapshot_parent_node(const uint8_t *data, int node);
int fs_snapshot_child_at(const uint8_t *data, int node, unsigned int index);
int fs_snapshot_get_path(const uint8_t *data, int node, char *out, size_t capacity);
/* Restore one validated snapshot file to a new RAM path. Never overwrites;
   failures leave the entire live filesystem and its dirty flag unchanged. */
int fs_restore_snapshot_file(const uint8_t *data, int node, const char *destination);
/* Per-path differences relative to a validated saved snapshot. Root is excluded.
   A type conflict appears once; descendants missing on either side are listed
   separately. Node IDs are valid only until RAM or the snapshot changes. */
#define FS_DIFF_MAX (2 * (FS_MAX_NODES - 1))
enum fs_diff_kind { FS_DIFF_SAVED_ONLY, FS_DIFF_RAM_ONLY, FS_DIFF_CHANGED, FS_DIFF_TYPE };
struct fs_diff_entry { enum fs_diff_kind kind; int saved_node, live_node; };
struct fs_diff { unsigned int count; struct fs_diff_entry entries[FS_DIFF_MAX]; };
/* -1 on invalid input; output is untouched on failure. Read-only. */
int fs_snapshot_diff(const uint8_t *data, struct fs_diff *out);
/* Logical tree comparison; ignores node allocation order and unused padding. */
int fs_snapshot_matches(const uint8_t *data);
int fs_import(const uint8_t *data);
#endif
