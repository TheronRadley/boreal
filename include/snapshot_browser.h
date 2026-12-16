#ifndef BOREAL_SNAPSHOT_BROWSER_H
#define BOREAL_SNAPSHOT_BROWSER_H
#include <stdint.h>
/* Browse immutable saved data. D lists all path differences; C compares a file
   at the same path in RAM without changes;
   R can restore a file to RAM after confirmation.
   Returns -1 for invalid data, 0 if unchanged, 1 if a file was restored.
   The caller retains ownership of the buffer; disk is never written here. */
int snapshot_browser_run(const uint8_t *data, unsigned int slot, uint32_t generation);
#endif
