#include "ata.h"
#include "io.h"

#define DATA 0x1F0
#define STATUS 0x1F7
#define CONTROL 0x3F6
#define BSY 0x80
#define DRQ 0x08
#define ERR 0x01
#define DF 0x20
#define TIMEOUT 1000000u
static uint32_t sectors;

static void delay_400ns(void)
{
    for (int i = 0; i < 4; ++i) (void)inb(CONTROL);
}
static int wait_status(int need_drq)
{
    for (uint32_t i = 0; i < TIMEOUT; ++i) {
        uint8_t status = inb(STATUS);
        if (status == 0 || status == 0xFF) return -1;
        if (status & BSY) continue;
        if (status & (ERR | DF)) return -1;
        if (need_drq ? (status & DRQ) : !(status & DRQ)) return 0;
    }
    return -1;
}
int ata_probe(void)
{
    sectors = 0;
    outb(CONTROL, 2); /* disable IDE interrupts: the driver polls */
    outb(0x1F6, 0xA0); delay_400ns();
    outb(0x1F2, 0); outb(0x1F3, 0); outb(0x1F4, 0); outb(0x1F5, 0);
    outb(STATUS, 0xEC); delay_400ns();
    uint8_t status = inb(STATUS);
    if (status == 0 || status == 0xFF) return -1;
    /* ATAPI devices advertise a nonzero signature in these registers. */
    for (uint32_t i = 0; i < TIMEOUT && (status & BSY); ++i) status = inb(STATUS);
    if ((status & BSY) || inb(0x1F4) || inb(0x1F5) || wait_status(1)) return -1;
    uint16_t words[256];
    for (unsigned int i = 0; i < 256; ++i) words[i] = inw(DATA);
    if (!(words[49] & (1u << 9))) return -1;
    /* ATA word 106: bit 12 means a logical sector is longer than 512 bytes. */
    if ((words[106] & 0xC000u) == 0x4000u && (words[106] & 0x1000u)) return -1;
    sectors = (uint32_t)words[60] | ((uint32_t)words[61] << 16);
    if (sectors > 0x10000000u) sectors = 0x10000000u;
    return sectors ? 0 : -1;
}
uint32_t ata_sectors(void) { return sectors; }
static int select_lba(uint32_t lba)
{
    if (!sectors || lba >= sectors || lba >= 0x10000000u) return -1;
    if (wait_status(0)) return -1;
    outb(0x1F6, (uint8_t)(0xE0 | (lba >> 24))); delay_400ns();
    outb(0x1F2, 1); outb(0x1F3, (uint8_t)lba);
    outb(0x1F4, (uint8_t)(lba >> 8)); outb(0x1F5, (uint8_t)(lba >> 16));
    return 0;
}
int ata_read(uint32_t lba, uint8_t *sector)
{
    if (select_lba(lba)) return -1;
    outb(STATUS, 0x20); delay_400ns();
    if (wait_status(1)) return -1;
    for (unsigned int i = 0; i < 256; ++i) {
        uint16_t word = inw(DATA); sector[2*i] = (uint8_t)word; sector[2*i+1] = (uint8_t)(word >> 8);
    }
    return wait_status(0);
}
int ata_write(uint32_t lba, const uint8_t *sector)
{
    if (select_lba(lba)) return -1;
    outb(STATUS, 0x30); delay_400ns();
    if (wait_status(1)) return -1;
    for (unsigned int i = 0; i < 256; ++i)
        outw(DATA, (uint16_t)(sector[2*i] | ((uint16_t)sector[2*i+1] << 8)));
    delay_400ns();
    return wait_status(0);
}
int ata_flush(void)
{
    if (!sectors || wait_status(0)) return -1;
    outb(STATUS, 0xE7); delay_400ns();
    return wait_status(0);
}
