/*
 * buttons.c
 *
 *  Created on: 10 Dec 2026
 *      Author: nader
 */
#include "main.h"
#include "buttons.h"
#include "motor.h"

#define DEBOUNCE_MS 30

static volatile uint8_t BTN_SELECT_status = 0;
static volatile uint8_t BTN_UP_status = 0;
static volatile uint8_t BTN_DOWN_status = 0;

// for debouncing
static volatile uint32_t BTN_SELECT_edge_time;
static volatile uint32_t BTN_UP_edge_time ;
static volatile uint32_t BTN_DOWN_edge_time;

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    if (GPIO_Pin == BTN_SELECT_Pin) {
        // SELECT pressed
    	if (BTN_SELECT_status == 0) { // if not already waiting to be checked
			BTN_SELECT_status = 1;	// waiting to be checked after it's debounce
			BTN_SELECT_edge_time = HAL_GetTick();
    	}
    } else if (GPIO_Pin == BTN_UP_Pin) {
        // UP pressed
    	if (BTN_UP_status == 0) { // if not already waiting to be checked
			BTN_UP_status = 1;	// waiting to be checked after it's debounce
			BTN_UP_edge_time = HAL_GetTick();
    	}
    } else if (GPIO_Pin == BTN_DOWN_Pin) {
        // DOWN pressed
    	if (BTN_DOWN_status == 0) {	// if not already waiting to be checked
			BTN_DOWN_status = 1;	// waiting to be checked after it's debounce
			BTN_DOWN_edge_time = HAL_GetTick();
    	}
    }
}

void button_update(void) {
	if ((BTN_SELECT_status == 1) && ((HAL_GetTick() - BTN_UP_edge_time) >= DEBOUNCE_MS)) {
		/// => real press
		motor_start(100);
		///
		BTN_SELECT_status = 0;
	}
	if ((BTN_UP_status == 1) && ((HAL_GetTick() - BTN_UP_edge_time) >= DEBOUNCE_MS)) {
		/// => real press
		motor_start(100);
		///
		BTN_UP_status = 0;
	}
	if ((BTN_DOWN_status == 1) && ((HAL_GetTick() - BTN_DOWN_edge_time) >= DEBOUNCE_MS)) {
		/// => real press
		motor_start(100);
		///
		BTN_DOWN_status = 0;
	}

	return;
}
