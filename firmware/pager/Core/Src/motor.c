/*
 * motor.c
 *
 *  Created on: 10 Dec 2026
 *      Author: nader
 */
#include "main.h"
#include "motor.h"

static uint8_t motor_status = 0;
static uint32_t start_time;
static uint32_t duration;

void motor_start (int time_on) {
	start_time = HAL_GetTick();
	duration = time_on;
	// current time + the time the motor is on
	HAL_GPIO_WritePin(MOTOR_EN_GPIO_Port, MOTOR_EN_Pin, GPIO_PIN_SET);
	motor_status = 1;

	return;
}

void motor_update (void) {
	if ((motor_status == 1) && ((HAL_GetTick() - start_time) >= duration)) {
		HAL_GPIO_WritePin(MOTOR_EN_GPIO_Port, MOTOR_EN_Pin, GPIO_PIN_RESET);
		motor_status = 0;
	}

	return;
}

