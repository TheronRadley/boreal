#include "../ata.h"
#include "../timer.h"
#include "ata_test_io.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Minimal ATA register model: status evolves as the command and data transfer
   proceed. No real I/O ports are used in these host tests. */
static uint8_t status = 0x40, command, failed_command;
static uint16_t words[256], written[256];
static unsigned int index_word, status_reads, busy_reads, command_busy;
static unsigned int ticks_calls, tick_interval = 10;
static uint32_t clock_ticks;
static int stuck_busy, inject_error;
uint32_t timer_ticks(void)
{
    if (tick_interval && ++ticks_calls % tick_interval == 0) ++clock_ticks;
    return clock_ticks;
}
uint8_t inb(uint16_t port)
{
    if (port == 0x1F4 || port == 0x1F5) return 0;
    if (port != 0x1F7) return 0;
    ++status_reads;
    if (stuck_busy || busy_reads) { if (busy_reads) --busy_reads; return 0x80; }
    if (inject_error && command == failed_command) return 0x41;
    return status;
}
void outb(uint16_t port, uint8_t value)
{
    if (port != 0x1F7) return;
    command = value; index_word = 0; busy_reads = command_busy;
    status = value == 0xE7 ? 0x40 : 0x48;
}
uint16_t inw(uint16_t port)
{
    assert(port == 0x1F0 && index_word < 256);
    uint16_t value = words[index_word++];
    if (index_word == 256) status = 0x40;
    return value;
}
void outw(uint16_t port, uint16_t value)
{
    assert(port == 0x1F0 && index_word < 256);
    written[index_word++] = value;
    if (index_word == 256) status = 0x40;
}
int main(void)
{
    struct ata_error error;
    uint8_t data[512];
    words[49] = 1u << 9; words[60] = 1000;
    assert(ata_probe() == 0 && ata_sectors() == 1000);
    ata_last_error(&error); assert(error.reason == ATA_ERROR_NONE);
    for (unsigned int i = 0; i < 256; ++i) words[i] = (uint16_t)(i * 17u);
    /* A command remains busy for longer than the stalled-clock poll bound;
       clock progress must prevent an early failure. */
    command_busy = 250;
    clock_ticks = 0xFFFFFFF0u; ticks_calls = 0;
    assert(ata_read(3, data) == 0);
    for (unsigned int i = 0; i < 256; ++i)
        assert(data[2*i] == (uint8_t)words[i] && data[2*i+1] == (uint8_t)(words[i] >> 8));
    assert(ata_write(3, data) == 0);
    for (unsigned int i = 0; i < 256; ++i) assert(written[i] == words[i]);
    assert(ata_flush() == 0);
    assert(ata_read(1000, data) < 0);
    command_busy = 0;
    inject_error = 1; failed_command = 0x30;
    assert(ata_write(3, data) < 0);
    ata_last_error(&error);
    assert(error.phase == ATA_PHASE_WRITE && error.reason == ATA_ERROR_STATUS && error.status == 0x41);
    /* Record the first failure even if verification performs more I/O. */
    inject_error = 0; status = 0x40; stuck_busy = 1; tick_interval = 1;
    assert(ata_flush() < 0);
    ata_last_error(&error); assert(error.phase == ATA_PHASE_WRITE && error.reason == ATA_ERROR_STATUS);
    /* A new probe clears the record. A stopped timer still has a finite bound. */
    stuck_busy = 0; status = 0x40; tick_interval = 10;
    memset(words, 0, sizeof(words)); words[49] = 1u << 9; words[60] = 1000;
    assert(ata_probe() == 0);
    stuck_busy = 1; tick_interval = 0; status_reads = 0;
    assert(ata_flush() < 0 && status_reads == 100);
    ata_last_error(&error);
    assert(error.phase == ATA_PHASE_FLUSH && error.reason == ATA_ERROR_TIMEOUT && error.status == 0x80);
    stuck_busy = 0; tick_interval = 10; status = 0x40;
    assert(ata_probe() == 0);
    stuck_busy = 1; tick_interval = 1; status_reads = 0;
    assert(ata_read(0, data) < 0 && status_reads < 1000);
    ata_last_error(&error);
    assert(error.phase == ATA_PHASE_READ && error.reason == ATA_ERROR_TIMEOUT);
    puts("ATA polling, timeout and diagnostic tests passed");
    return 0;
}
