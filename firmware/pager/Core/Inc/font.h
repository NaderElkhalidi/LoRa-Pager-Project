/*
 * font.h
 *
 *  Created on: 10 Dec 2026
 *      Author: nader
 */

#ifndef INC_FONT_H_
#define INC_FONT_H_

#include <stdint.h>

#define FONT_FIRST_CHAR   32      /* ' ' */
#define FONT_LAST_CHAR    126     /* '~' */
#define FONT_CHAR_COUNT   (FONT_LAST_CHAR - FONT_FIRST_CHAR + 1)   /* 95 */

/* Describes one font. All three fonts use this same shape, so one draw_char()
 * function can draw any of them. */
typedef struct {
    uint8_t width;              /* pixels per character, including spacing */
    uint8_t height;             /* pixels per character (rows)             */
    const uint8_t *glyphs;      /* the table: FONT_CHAR_COUNT x height bytes */
} font_t;

extern const font_t font_medium;   /* 6 x 10, message text      */
extern const font_t font_small;    /* 5 x 8,  status bar, labels */
extern const font_t font_bold;     /* 8 x 8,  logo / start-up    */

/* Returns row `row` (0 = top) of character `c` in `font`.
 * Characters outside ' '..'~' come back blank. */
static inline uint8_t font_row(const font_t *font, char c, int row)
{
    if (c < FONT_FIRST_CHAR || c > FONT_LAST_CHAR || row < 0 || row >= font->height) {
        return 0;
    }
    int index = (c - FONT_FIRST_CHAR) * font->height + row;
    return font->glyphs[index];
}

#endif /* INC_FONT_H_ */

