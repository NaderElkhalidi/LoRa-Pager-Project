/*
 * buttons.h
 *
 *  Created on: 10 Dec 2026
 *      Author: nader
 */

#ifndef INC_BUTTONS_H_
#define INC_BUTTONS_H_

typedef enum {
	BTN_SELECT,     // = 0
    BTN_UP,         // = 1
    BTN_DOWN,       // = 2
    BUTTON_COUNT       // = 3, how many buttons there are
} button_t;

int button_pressed(button_t button); // for use in the UI file (or elsewhere), an abstraction of buttons.c.

void button_update(void);

#endif /* INC_BUTTONS_H_ */
