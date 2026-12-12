/*
 * radio.h
 *
 *  Created on: 11 Dec 2026
 *      Author: nader
 */

#ifndef INC_RADIO_H_
#define INC_RADIO_H_

void radio_init(void);
void radio_set_frequency(uint64_t frequency);
uint8_t radio_get_status(void);
uint8_t radio_get_command_status(void);
uint8_t radio_get_mode(void);
uint16_t radio_get_errors(void);

#endif /* INC_RADIO_H_ */
