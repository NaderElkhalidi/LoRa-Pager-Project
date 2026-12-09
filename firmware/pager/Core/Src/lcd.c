/*
 * lcd.c
 *
 *  Created on: 9 Dec 2026
 *      Author: nader
 */
//int time_since_startup;

#include "main.h"
#include "lcd.h"
#include <string.h>

extern SPI_HandleTypeDef hspi1;
extern LPTIM_HandleTypeDef hlptim1;

static uint8_t framebuffer[128][16];   // [line][byte]: 128 x 16 = 2048 bytes
static uint8_t dirty[16];              // 1 bit per line: 128 bits = 16 bytes

void clear_LCD(void) {
	HAL_GPIO_WritePin(LCD_SCS_GPIO_Port, LCD_SCS_Pin, GPIO_PIN_SET);
	for (volatile uint32_t i = 0; i < 100; i++) { }	// roughly a 10us delay
	uint8_t command[] = {0x04, 0x00};		// 0x04 for clear, then 0x00 for an extra delay
	HAL_SPI_Transmit(&hspi1, command, 2, 10);
	for (volatile uint32_t i = 0; i < 50; i++) { }	// roughly a 5us delay
	HAL_GPIO_WritePin(LCD_SCS_GPIO_Port, LCD_SCS_Pin, GPIO_PIN_RESET);
	for (volatile uint32_t i = 0; i < 100; i++) { }	// roughly a 10us delay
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
