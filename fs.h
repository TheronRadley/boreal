#ifndef BOREAL_FS_H
#define BOREAL_FS_H
#include <stddef.h>
#define FS_MAX_NODES 32
#define FS_NAME_MAX 31
#define FS_FILE_MAX 1023

/* A bounded in-memory filesystem; all data is lost on reboot. */
void fs_init(void);
int fs_resolve(const char *path);
int fs_mkdir(const char *path);
int fs_touch(const char *path);
int fs_write(const char *path, const char *text);
int fs_remove(const char *path);
int fs_cd(const char *path);
int fs_is_dir(int node);
const char *fs_read(int node);
const char *fs_name(int node);
int fs_parent(int node);
int fs_cwd(void);
void fs_list(int node, void (*callback)(const char *, int));
#endif
