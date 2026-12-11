/*
 * radio.c
 *
 *  Created on: 11 Dec 2026
 *      Author: nader
 */

#include "main.h"
#include "radio.h"

extern SUBGHZ_HandleTypeDef hsubghz;

void radio_init(void) {


	return;
}

uint8_t radio_get_status(void) {
	uint8_t status = 0;
	HAL_SUBGHZ_ExecGetCmd(&hsubghz, RADIO_GET_STATUS, &status, 1); // get the command_status and mode from
																   // the radio.

	return status;
}

uint8_t radio_get_command_status(void) {
	uint8_t status = radio_get_status();

	// the status is stored in bits 3 to 1
	status = status >> 1;
	status = status & 0b111;

	return status;
}

uint8_t radio_get_mode(void) {
	uint8_t mode = radio_get_status();

	// the mode is stored in bits 6 to 4
	mode = mode >> 4;
	mode = mode & 0b111;

	return mode;
}
