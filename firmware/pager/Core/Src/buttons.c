/*
 * buttons.c
 *
 *  Created on: 10 Dec 2026
 *      Author: nader
 */
#include "main.h"
#include "buttons.h"
#include "motor.h"

static volatile uint8_t BTN_SELECT_status = 0;
static volatile uint8_t BTN_UP_status = 0;
static volatile uint8_t BTN_DOWN_status = 0;

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin) {
    if (GPIO_Pin == BTN_SELECT_Pin) {
        // SELECT pressed
    	BTN_SELECT_status = 1;
    } else if (GPIO_Pin == BTN_UP_Pin) {
        // UP pressed
    	BTN_UP_status = 1;
    } else if (GPIO_Pin == BTN_DOWN_Pin) {
        // DOWN pressed
    	BTN_DOWN_status = 1;
    }
}

void button_update(void) {
	if (BTN_SELECT_status == 1) {
//		motor_start(500);
		BTN_SELECT_status = 0;
	}
	if (BTN_UP_status == 1) {
//		motor_start(500);
		BTN_UP_status = 0;
	}
	if (BTN_DOWN_status == 1) {
//		motor_start(500);
		BTN_DOWN_status = 0;
	}

	return;
}
