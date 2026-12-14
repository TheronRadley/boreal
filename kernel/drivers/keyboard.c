#include "keyboard.h"
#include "idt.h"
#include "io.h"
#include <stdint.h>

/* Set 1 scancodes, indexed by make code. */
static const char normal[128] = {
    [0x01]=KEY_ESCAPE,
    [0x02]='1', [0x03]='2', [0x04]='3', [0x05]='4', [0x06]='5',
    [0x07]='6', [0x08]='7', [0x09]='8', [0x0A]='9', [0x0B]='0',
    [0x0C]='-', [0x0D]='=', [0x0E]='\b', [0x0F]='\t',
    [0x10]='q', [0x11]='w', [0x12]='e', [0x13]='r', [0x14]='t',
    [0x15]='y', [0x16]='u', [0x17]='i', [0x18]='o', [0x19]='p',
    [0x1A]='[', [0x1B]=']', [0x1C]='\n',
    [0x1E]='a', [0x1F]='s', [0x20]='d', [0x21]='f', [0x22]='g',
    [0x23]='h', [0x24]='j', [0x25]='k', [0x26]='l', [0x27]=';',
    [0x28]='\'', [0x29]='`', [0x2B]='\\',
    [0x2C]='z', [0x2D]='x', [0x2E]='c', [0x2F]='v', [0x30]='b',
    [0x31]='n', [0x32]='m', [0x33]=',', [0x34]='.', [0x35]='/',
    [0x39]=' '
};
static const char shifted[128] = {
    [0x02]='!', [0x03]='@', [0x04]='#', [0x05]='$', [0x06]='%',
    [0x07]='^', [0x08]='&', [0x09]='*', [0x0A]='(', [0x0B]=')',
    [0x0C]='_', [0x0D]='+', [0x1A]='{', [0x1B]='}', [0x27]=':',
    [0x28]='"', [0x29]='~', [0x2B]='|', [0x33]='<', [0x34]='>', [0x35]='?'
};

/* One slot is reserved to distinguish full from empty. */
static volatile char buffer[256];
static volatile uint8_t head, tail;
static uint8_t left_shift, right_shift, caps_lock, caps_down, extended, left_ctrl, right_ctrl;

static void enqueue(char c)
{
    uint8_t next = (uint8_t)(head + 1);
    if (next != tail) { buffer[head] = c; head = next; }
}

static void keyboard_irq(void)
{
    uint8_t code = inb(0x60);
    if (code == 0xE0 || code == 0xE1) { extended = 1; return; }
    if (extended) {
        extended = 0;
        if (code == 0x1D) right_ctrl = 1;
        else if (code == 0x9D) right_ctrl = 0;
        else if (code == 0x48) enqueue(KEY_UP);
        else if (code == 0x50) enqueue(KEY_DOWN);
        else if (code == 0x4B) enqueue(KEY_LEFT);
        else if (code == 0x4D) enqueue(KEY_RIGHT);
        else if (code == 0x53) enqueue(KEY_DELETE);
        return;
    }
    if (code == 0x1D) { left_ctrl = 1; return; }
    if (code == 0x9D) { left_ctrl = 0; return; }
    if (code == 0x2A) { left_shift = 1; return; }
    if (code == 0xAA) { left_shift = 0; return; }
    if (code == 0x36) { right_shift = 1; return; }
    if (code == 0xB6) { right_shift = 0; return; }
    if (code == 0x3A) {
        if (!caps_down) caps_lock ^= 1;
        caps_down = 1;
        return;
    }
    if (code == 0xBA) { caps_down = 0; return; }
    if (code & 0x80) return;

    char c = normal[code];
    if (left_ctrl || right_ctrl) {
        if (c == 'q') enqueue(KEY_CTRL_Q);
        else if (c == 's') enqueue(KEY_CTRL_S);
        return;
    }
    uint8_t shift = left_shift | right_shift;
    if (c >= 'a' && c <= 'z') {
        if (shift ^ caps_lock) c = (char)(c - 'a' + 'A');
    } else if (shift && shifted[code]) c = shifted[code];
    if (c) enqueue(c);
}

void keyboard_init(void)
{
    irq_register_handler(1, keyboard_irq);
}

char keyboard_getchar(void)
{
    for (;;) {
        __asm__ volatile ("cli" : : : "memory");
        if (head != tail) {
            char c = buffer[tail];
            tail = (uint8_t)(tail + 1);
            __asm__ volatile ("sti" : : : "memory");
            return c;
        }
        /* STI delays interrupt delivery until after HLT, avoiding a lost wakeup. */
        __asm__ volatile ("sti; hlt" : : : "memory");
    }
}
