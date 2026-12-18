/*
 * radio.h
 *
 *  Created on: 11 Dec 2026
 *      Author: nader
 */

#ifndef INC_RADIO_H_
#define INC_RADIO_H_

typedef enum {
	OFF,     		// RF_SW_1: low , RF_SW_2: low
	RECIEVE,         // RF_SW_1: high, RF_SW_2: low
	TRANSMIT,       // RF_SW_1: low, RF_SW_2: high
} RF_switch_state;


void radio_init(void);
void radio_set_frequency(uint64_t frequency);
uint8_t radio_get_status(void);
uint8_t radio_get_command_status(void);
uint8_t radio_get_mode(void);
uint16_t radio_get_errors(void);
void radio_set_switch(RF_switch_state state);
void radio_start_recieve(void);
uint8_t radio_read_packet(uint8_t *buffer);
void radio_send(uint8_t *data, uint8_t length);
void radio_update(void);
void radio_standby(void);

#endif /* INC_RADIO_H_ */
