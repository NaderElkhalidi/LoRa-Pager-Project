/*
 * radio.c
 *
 *  Created on: 11 Dec 2026
 *      Author: nader
 */

#include "main.h"
#include "radio.h"

extern SUBGHZ_HandleTypeDef hsubghz;

static volatile uint8_t packet_ready = 0;
static volatile uint8_t tx_done = 0;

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

	uint8_t calibrate_image[] = { 0xE1, 0xE9 };	// image calibration for the 902-928 MHz band
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_CALIBRATEIMAGE, calibrate_image, 2);

	uint8_t buffer_base[] = { 0x00, 0x00 };	// TX and RX both start at 0 in the 256 byte buffer (never TX and RX at once)
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_BUFFERBASEADDRESS, buffer_base, 2);

	uint8_t radio_modulation_params[] = { 0x09, 0x04, 0x01, 0x00 };	// SF9, 125kHz BW, CR 4/5, LDRO off (only needed for SF11+)
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_MODULATIONPARAMS, radio_modulation_params, 4);

	uint8_t radio_packet_params[] = { 0x00, 0x08, 0x00, 0xFF, 0x01, 0x00 };	// 8 symbol preamble, explicit header, max 255 bytes, CRC on, IQ standard
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_PACKETPARAMS, radio_packet_params, 6);

	HAL_SUBGHZ_WriteRegister(&hsubghz, 0x0740, 0x14);	// LoRa sync word, high byte
	HAL_SUBGHZ_WriteRegister(&hsubghz, 0x0741, 0x24);	// LoRa sync word, low byte (0x1424 = private network, same as the Nucleo)

	uint8_t power_amp_config[] = { 0x02, 0x02, 0x00, 0x01 };	// HP PA, duty 0x02, hpMax 0x02 -> ~+14dBm (RM0453 PA table)
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_PACONFIG, power_amp_config, 4);

	uint8_t tx_params_config[] = { 0x16, 0x04 };	// power 22 (limited to ~14dBm by the PA config above), 200us ramp
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_TXPARAMS, tx_params_config, 2);

	uint8_t standby_hse32[] = { 0x01 };	// standby using the TCXO (HSE32), mode should now read 3
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_STANDBY, standby_hse32, 1);

	radio_set_frequency(916800000);	// 916.8 MHz, same channel as the Nucleo

	uint8_t irq_config[] = { 0x02, 0x63,  0x02, 0x63,  0x00, 0x00,  0x00, 0x00 };
	// RF interrupt configuration
	// record and interrupt on TX done, RX done, header error, CRC error and timeout

	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_CFG_DIOIRQ, irq_config, 8);

	return;
}

void radio_set_frequency(uint64_t frequency) {
	frequency = frequency << 25;	// RM0453: register = frequency x 2^25 / 32MHz (64 bit so it doesn't overflow)
	uint32_t freq2 = frequency / 32000000;
	uint8_t bytes[] = {((freq2 >> 24) & 0xFF), ((freq2 >> 16) & 0xFF), ((freq2 >> 8) & 0xFF), (freq2 & 0xFF)};	// MSB first
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_RFFREQUENCY, bytes, 4);
	return;
}

uint8_t radio_get_status(void) {
	uint8_t status = 0;
	HAL_SUBGHZ_ExecGetCmd(&hsubghz, RADIO_GET_STATUS, &status, 1);
	// get the command_status and mode from	the radio.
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

uint16_t radio_get_errors(void) {
	uint8_t error_bytes[2] = { 0, 0 };
	HAL_SUBGHZ_ExecGetCmd(&hsubghz, RADIO_GET_ERROR, error_bytes, 2);
	uint16_t errors = (error_bytes[0] << 8) | error_bytes[1];

	return errors;
}

void radio_set_switch(RF_switch_state state) {
	if (state == OFF) {
		HAL_GPIO_WritePin(RF_SW_1_GPIO_Port, RF_SW_1_Pin, GPIO_PIN_RESET);
		HAL_GPIO_WritePin(RF_SW_2_GPIO_Port, RF_SW_2_Pin, GPIO_PIN_RESET);
	} else if (state == RECIEVE) {
		HAL_GPIO_WritePin(RF_SW_1_GPIO_Port, RF_SW_1_Pin, GPIO_PIN_SET);
		HAL_GPIO_WritePin(RF_SW_2_GPIO_Port, RF_SW_2_Pin, GPIO_PIN_RESET);
	} else if (state == TRANSMIT) {
		HAL_GPIO_WritePin(RF_SW_1_GPIO_Port, RF_SW_1_Pin, GPIO_PIN_RESET);
		HAL_GPIO_WritePin(RF_SW_2_GPIO_Port, RF_SW_2_Pin, GPIO_PIN_SET);
	}

	return;
}

void radio_start_recieve(void) {
	radio_set_switch(RECIEVE);

	uint8_t set_rx[] = { 0xFF, 0xFF, 0xFF };
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_RX, set_rx, 3);

	return;
}

void HAL_SUBGHZ_RxCpltCallback(SUBGHZ_HandleTypeDef *hsubghz) {
	packet_ready = 1;
}

uint8_t radio_read_packet(uint8_t *buffer) {
	if (packet_ready == 0) {
		return 0;
	}
	packet_ready = 0;

	uint8_t rx_status[2];

	HAL_SUBGHZ_ExecGetCmd(&hsubghz, RADIO_GET_RXBUFFERSTATUS, rx_status, 2);

	uint8_t payload_length = rx_status[0];
	uint8_t start_position = rx_status[1];

	HAL_SUBGHZ_ReadBuffer(&hsubghz, start_position, buffer, payload_length);

	return payload_length;
}

void radio_send(uint8_t *data, uint8_t length) {
	uint8_t standby_hse32[] = { 0x01 };	// leave RX: the radio can't start TX from continuous receive
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_STANDBY, standby_hse32, 1);

	radio_set_switch(TRANSMIT);	// antenna to the transmitter

	HAL_SUBGHZ_WriteBuffer(&hsubghz, 0x00, data, length);	// load the packet at TX base address 0

	uint8_t packet_params[] = { 0x00, 0x08, 0x00, length, 0x01, 0x00 };	// same as init, but payload length = this packet
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_PACKETPARAMS, packet_params, 6);

	uint8_t tx_timeout[] = { 0x02, 0xEE, 0x00 };	// 3 s safety timeout (192000 x 15.625us)
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_TX, tx_timeout, 3);	// start transmitting, TX done interrupt follows

	return;
}

void HAL_SUBGHZ_TxCpltCallback(SUBGHZ_HandleTypeDef *hsubghz) {
	tx_done = 1;
}

void radio_update(void) {
	if (tx_done == 1) {
		tx_done = 0;

		uint8_t packet_params[] = { 0x00, 0x08, 0x00, 0xFF, 0x01, 0x00 };	// back to max 255 byte packets for RX
		HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_PACKETPARAMS, packet_params, 6);

		radio_start_recieve();	// TX finished, go back to listening
	}

	return;
}

void radio_standby(void) {
	uint8_t standby_hse32[] = { 0x01 };	// standby using the TCXO: idle, ready to change frequency or start TX/RX quickly
	HAL_SUBGHZ_ExecSetCmd(&hsubghz, RADIO_SET_STANDBY, standby_hse32, 1);

	return;
}
