/*
 * lcd.c
 *
 *  Created on: 9 Dec 2026
 *      Author: nader
 */
//int time_since_startup;

#include "main.h"
#include "lcd.h"
#include "font.h"
#include <string.h>

extern SPI_HandleTypeDef hspi1;
extern LPTIM_HandleTypeDef hlptim1;

static uint8_t framebuffer[128][16];   // [line][byte]: 128 x 16 = 2048 bytes
static uint8_t dirty[128];   // dirty[y] = 1 means line y needs sending

// The following are exclusive to this driver
static void lcd_select(void) {
	HAL_GPIO_WritePin(LCD_SCS_GPIO_Port, LCD_SCS_Pin, GPIO_PIN_SET);
	for (volatile uint32_t i = 0; i < 100; i++) { }	// roughly a 10us delay

	return;
}

static void lcd_deselect(void) {
	for (volatile uint32_t i = 0; i < 50; i++) { }	// roughly a 5us delay
	HAL_GPIO_WritePin(LCD_SCS_GPIO_Port, LCD_SCS_Pin, GPIO_PIN_RESET);
	for (volatile uint32_t i = 0; i < 100; i++) { }	// roughly a 10us delay

	return;
}
//

void clear_LCD(void) {
	lcd_select();
	uint8_t command[] = {0x04, 0x00};		// 0x04 for clear, then 0x00 for an extra delay
	HAL_SPI_Transmit(&hspi1, command, 2, 10);
	lcd_deselect();
	memset(framebuffer, 0xFF, sizeof framebuffer);   // all pixels white (1 = white)
	memset(dirty, 0x00, sizeof dirty);               // nothing needs sending

	return;
}

void init_LCD(void) {
	HAL_Delay(1);
	clear_LCD();
	HAL_GPIO_WritePin(LCD_DISP_GPIO_Port, LCD_DISP_Pin, GPIO_PIN_SET);
	for (volatile uint32_t i = 0; i < 400; i++) { }	// roughly a 40us delay
	HAL_LPTIM_PWM_Start(&hlptim1, 32767, 16383);	// extcomin 1Hz PWM wave
	for (volatile uint32_t i = 0; i < 400; i++) { }	// roughly a 40us delay

	return;
}

void set_pixel_LCD(int x, int y, int colour) {
	// staying within the display bounds
	if (x >= 128 || y >= 128 || x < 0 || y < 0) {
		return;
	}

	// Rotation issue patch
	int px = 127 - y;   // panel x
	int py = x;         // panel y
	//

	int byte = px / 8;
	int bit = px % 8;

	uint8_t mask = 1 << bit;    // bit = 2 -> 0b00000100
	if (colour == LCD_BLACK) {
		framebuffer[py][px / 8] =  framebuffer[py][px / 8] & ~(mask);
	} else {
		framebuffer[py][px / 8] =  framebuffer[py][px / 8] | (mask);
	}

	dirty[py] = 1; 	// the line that now needs updating
	return;
}

void update_LCD(void) {
	uint8_t mode = 0x01;
	lcd_select();
	HAL_SPI_Transmit(&hspi1, &mode, 1, 10);

	for (int y = 0; y < 128; y++) {
		// search for dirty lines
		if (dirty[y] == 1) {
			uint8_t packet[18];
			packet[0] = y + 1;
			for (int i = 0; i < 16; i++) {
			    packet[1 + i] = framebuffer[y][i];
			}
			packet[17] = 0x00;
			HAL_SPI_Transmit(&hspi1, packet, 18, 10);
		}

	}

	mode = 0x00;
	HAL_SPI_Transmit(&hspi1, &mode, 1, 10);
	lcd_deselect();
	memset(dirty, 0x00, sizeof dirty);

	return;
}

void draw_char_LCD(int x, int y, char c, const font_t *font) {
	for (int row = 0; row < font->height; row++) {
		uint8_t bits = font_row(font, c, row);
		for (int col = 0; col < font->width; col++) {
			int bit_number = font->width - 1 - col;
			uint8_t mask = 1 << bit_number;
			if ((bits & mask) != 0) {
				// pixel found that needs changing
				set_pixel_LCD(x + col, y + row, LCD_BLACK);
			}
		}
	}
	return;
}

void draw_string_LCD(int x, int y, const char *text, const font_t *font) {
	for (int i = 0; text[i] != '\0'; i++) {
	    draw_char_LCD(x + i*font->width, y, text[i], font);
	    int char_x = x + i * font->width;
	    if (char_x + font->width > 128) {
	        break;      // the rest won't fit, stop the loop here
	    }
	}


	return;
}
