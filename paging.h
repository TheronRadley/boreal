#ifndef BOREAL_PAGING_H
#define BOREAL_PAGING_H
#include <stdint.h>
/* Supervisor-only paging. Map/unmap require page-aligned addresses and must
   not be called from interrupt context. Mappings below 1 GiB are reserved. */
void paging_init(void);
int paging_map(uint32_t virtual_address, uint32_t physical_address);
int paging_map_user(uint32_t virtual_address, uint32_t physical_address, int writable);
int paging_unmap(uint32_t virtual_address);
#endif
