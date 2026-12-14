#include "ata.h"
#ifdef BOREAL_ATA_TEST
#include "tests/ata_test_io.h"
#else
#include "io.h"
#endif
#include "timer.h"

#define DATA 0x1F0
#define STATUS 0x1F7
#define CONTROL 0x3F6
#define BSY 0x80
#define DRQ 0x08
#define ERR 0x01
#define DF 0x20
/* Wall-clock bound while IRQ0 is running. The independent poll bound prevents
   hangs if the timer is stopped; reset it whenever the clock advances. */
#define ATA_TIMEOUT_TICKS (5u * TIMER_HZ)
#ifndef ATA_STALLED_POLL_LIMIT
#define ATA_STALLED_POLL_LIMIT 50000000u
#endif
static uint32_t sectors;
static enum ata_phase phase;
static struct ata_error last_error;

void ata_last_error(struct ata_error *error)
{
    if (error) *error = last_error;
}
static int fail(enum ata_error_reason reason, uint8_t status)
{
    if (last_error.reason == ATA_ERROR_NONE) {
        last_error.phase = phase; last_error.reason = reason; last_error.status = status;
    }
    return -1;
}

static void delay_400ns(void)
{
    for (int i = 0; i < 4; ++i) (void)inb(CONTROL);
}
/* mode 0: no DRQ, 1: DRQ set, 2: only wait for BSY to clear. */
static int wait_status(int mode)
{
    uint32_t start = timer_ticks(), previous = start, stalled = 0;
    for (;;) {
        uint8_t status = inb(STATUS);
        if (status == 0 || status == 0xFF) return fail(ATA_ERROR_STATUS, status);
        if (!(status & BSY)) {
            if (status & (ERR | DF)) return fail(ATA_ERROR_STATUS, status);
            if (mode == 2 || (mode == 1 ? (status & DRQ) : !(status & DRQ))) return 0;
        }
        uint32_t now = timer_ticks();
        if ((uint32_t)(now - start) >= ATA_TIMEOUT_TICKS) return fail(ATA_ERROR_TIMEOUT, status);
        if (now != previous) { previous = now; stalled = 0; }
        else if (++stalled >= ATA_STALLED_POLL_LIMIT) return fail(ATA_ERROR_TIMEOUT, status);
    }
}
int ata_probe(void)
{
    sectors = 0;
    phase = ATA_PHASE_IDENTIFY;
    last_error.phase = ATA_PHASE_NONE; last_error.reason = ATA_ERROR_NONE; last_error.status = 0;
    outb(CONTROL, 2); /* disable IDE interrupts: the driver polls */
    outb(0x1F6, 0xA0); delay_400ns();
    outb(0x1F2, 0); outb(0x1F3, 0); outb(0x1F4, 0); outb(0x1F5, 0);
    outb(STATUS, 0xEC); delay_400ns();
    if (wait_status(2)) return -1;
    /* ATAPI devices advertise a nonzero signature in these registers. */
    if (inb(0x1F4) || inb(0x1F5) || wait_status(1)) return -1;
    uint16_t words[256];
    for (unsigned int i = 0; i < 256; ++i) words[i] = inw(DATA);
    delay_400ns();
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
    phase = ATA_PHASE_READ;
    if (select_lba(lba)) return -1;
    outb(STATUS, 0x20); delay_400ns();
    if (wait_status(1)) return -1;
    for (unsigned int i = 0; i < 256; ++i) {
        uint16_t word = inw(DATA); sector[2*i] = (uint8_t)word; sector[2*i+1] = (uint8_t)(word >> 8);
    }
    delay_400ns();
    return wait_status(0);
}
int ata_write(uint32_t lba, const uint8_t *sector)
{
    phase = ATA_PHASE_WRITE;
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
    phase = ATA_PHASE_FLUSH;
    if (!sectors || wait_status(0)) return -1;
    outb(STATUS, 0xE7); delay_400ns();
    return wait_status(0);
}
