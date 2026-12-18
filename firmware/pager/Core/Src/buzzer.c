/*
 * buzzer.c
 *
 *  Created on: 18 Dec 2026
 *      Author: nader
 */

#include "main.h"
#include "buzzer.h"

extern TIM_HandleTypeDef htim2;

static uint8_t buzzer_status = 0;
static uint32_t start_time;
static uint32_t duration;

void buzzer_start(uint32_t frequency, uint32_t time_ms) {
	uint32_t period = 48000000 / frequency - 1;	// how high the timer counts for this note
	uint32_t compare = (period + 1) / 2;	// pin high for half the count = 50% duty

	__HAL_TIM_SET_AUTORELOAD(&htim2, period);	// set the frequency
	__HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, compare);	// keep it at 50% duty

	start_time = HAL_GetTick();
	duration = time_ms;

	__HAL_TIM_SET_COUNTER(&htim2, 0);	// restart the count so it never ends up above the new period
	HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1);	// start the square wave

	buzzer_status = 1;

	return;
}

void buzzer_update(void) {
	if ((buzzer_status == 1) && ((HAL_GetTick() - start_time) >= duration)) {
		HAL_TIM_PWM_Stop(&htim2, TIM_CHANNEL_1);	// turns off the buzzer
		buzzer_status = 0;
	}

	return;
}
