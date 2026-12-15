#ifndef BOREAL_SNAPSHOT_BROWSER_H
#define BOREAL_SNAPSHOT_BROWSER_H
#include <stdint.h>
/* Browse a validated immutable snapshot without changing the live filesystem.
   Returns -1 for invalid data; caller retains ownership of the buffer. */
int snapshot_browser_run(const uint8_t *data, unsigned int slot, uint32_t generation);
#endif
