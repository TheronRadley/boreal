#ifndef BOREAL_PAGING_H
#define BOREAL_PAGING_H
#include <stdint.h>
/* Supervisor-only paging. Map/unmap require page-aligned addresses and must
   not be called from interrupt context. Mappings below 1 GiB are reserved. */
void paging_init(void);
int paging_map(uint32_t virtual_address, uint32_t physical_address);
int paging_unmap(uint32_t virtual_address);
/* Single-CPU address spaces: construction and destruction while inactive only.
   The caller owns mapped data frames and frees them after destroying the space. */
uint32_t paging_space_create(void);
int paging_space_map_user(uint32_t space, uint32_t virt, uint32_t phys, int writable);
int paging_space_readable(uint32_t space, uint32_t address, uint32_t length);
int paging_space_writable(uint32_t space, uint32_t address, uint32_t length);
void paging_space_activate(uint32_t space);
void paging_activate_kernel(void);
void paging_space_destroy(uint32_t space);
#endif
