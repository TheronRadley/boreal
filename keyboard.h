#ifndef BOREAL_KEYBOARD_H
#define BOREAL_KEYBOARD_H

#define KEY_UP ((char)0x80)
#define KEY_DOWN ((char)0x81)

void keyboard_init(void);
char keyboard_getchar(void);

#endif
