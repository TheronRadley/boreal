#ifndef BOREAL_KEYBOARD_H
#define BOREAL_KEYBOARD_H

#define KEY_UP ((char)0x80)
#define KEY_DOWN ((char)0x81)
#define KEY_LEFT ((char)0x82)
#define KEY_RIGHT ((char)0x83)
#define KEY_DELETE ((char)0x84)
#define KEY_CTRL_Q ((char)0x11)
#define KEY_CTRL_S ((char)0x13)
#define KEY_ESCAPE ((char)0x1B)

void keyboard_init(void);
char keyboard_getchar(void);

#endif
