#ifndef BOREAL_ATA_H
#define BOREAL_ATA_H
#include <stdint.h>
/* Legacy primary IDE master, LBA28, 512-byte sectors. No AHCI/ATAPI. */
int ata_probe(void);
uint32_t ata_sectors(void);
int ata_read(uint32_t lba, uint8_t *sector);
int ata_write(uint32_t lba, const uint8_t *sector);
int ata_flush(void);
#endif
