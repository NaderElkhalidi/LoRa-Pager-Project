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
	uint8_t standby_rc[] = { 0x00 };	// standby using the RC oscillator (RM0453)
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_STANDBY, standby_rc, 1);

	uint8_t power_regulator[] = { 0x01 }; //  SMPS//DC-DC (more efficient than an LDO)
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_REGULATORMODE, power_regulator, 1);

	uint8_t tcxo_mode[] = { 0x06, 0x00, 0x00, 0x40 };	// 3V, 1ms settle time (64 x 15.625us)
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_TCXOMODE, tcxo_mode, 4);

	HAL_SUBGHZ_WriteRegister(&hsubghz, 0x0911, 0x00);	// turn off the internal load capacitors (not needed with a TCXO)

	uint8_t calibrate_all[] = { 0x7F };	// calibrate all radio blocks, using the TCXO as the reference
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_CALIBRATE, calibrate_all, 1);

	uint8_t clear_errors[] = { 0x00, 0x00 };	// clear the start-up error flags (TCXO start error is expected)
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_CLR_ERROR, clear_errors, 2);

	uint8_t packet_type[] = { 0x01 }; // LoRa = 0x01
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_PACKETTYPE, packet_type, 1);

	uint8_t calibrate_image[] = { 0xE1, 0xE9 };
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_CALIBRATEIMAGE, calibrate_image, 2);

	uint8_t standby_hse32[] = { 0x01 };	// standby using the TCXO (HSE32), mode should now read 3
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_STANDBY, standby_hse32, 1);

	radio_set_frequency(916800000);

	return;
}

void radio_set_frequency(uint64_t frequency) {
	frequency = frequency << 25;
	uint32_t freq2 = frequency / 32000000;
	uint8_t bytes[] = {((freq2 >> 24) & 0xFF), ((freq2 >> 16) & 0xFF), ((freq2 >> 8) & 0xFF), (freq2 & 0xFF)};
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_RFFREQUENCY, bytes, 4);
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
