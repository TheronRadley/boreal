#ifndef BOREAL_ATA_H
#define BOREAL_ATA_H
#include <stdint.h>
/* Legacy primary IDE master, LBA28, 512-byte sectors. No AHCI/ATAPI. */
enum ata_phase { ATA_PHASE_NONE, ATA_PHASE_IDENTIFY, ATA_PHASE_READ, ATA_PHASE_WRITE, ATA_PHASE_FLUSH };
enum ata_error_reason { ATA_ERROR_NONE, ATA_ERROR_TIMEOUT, ATA_ERROR_STATUS };
struct ata_error { enum ata_phase phase; enum ata_error_reason reason; uint8_t status; };
/* First polling error since the most recent probe, for diagnostics only. */
void ata_last_error(struct ata_error *error);
int ata_probe(void);
uint32_t ata_sectors(void);
int ata_read(uint32_t lba, uint8_t *sector);
int ata_write(uint32_t lba, const uint8_t *sector);
int ata_flush(void);
#endif
