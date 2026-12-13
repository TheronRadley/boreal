#ifndef BOREAL_DISK_H
#define BOREAL_DISK_H
/* All operations target only the legacy primary IDE master. Formatting is
   destructive. Saving/loading uses explicit user commands, never boot-time. */
enum disk_result { DISK_OK, DISK_NO_DEVICE, DISK_UNFORMATTED, DISK_NO_SNAPSHOT, DISK_IO_ERROR };
enum disk_result disk_status(void);
enum disk_result disk_format(void);
enum disk_result disk_save(void);
enum disk_result disk_load(void);
#endif
