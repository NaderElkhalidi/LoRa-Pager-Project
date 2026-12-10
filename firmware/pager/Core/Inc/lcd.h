/*
 * lcd.h
 *
 *  Created on: 9 Dec 2026
 *      Author: nader
 */

#ifndef INC_LCD_H_
#define INC_LCD_H_

#include <font.h>

#define LCD_BLACK 0
#define LCD_WHITE 1

void clear_LCD(void);
void init_LCD(void);
void set_pixel_LCD(int x, int y, int colour);
void update_LCD(void);
void draw_char_LCD(int x, int y, char c, const font_t *font);
void draw_string_LCD(int x, int y, const char *text, const font_t *font);

#endif /* INC_LCD_H_ */

