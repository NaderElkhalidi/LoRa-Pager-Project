/*
 * hop.h
 *
 *  Created on: 17 Dec 2026
 *      Author: nader
 *
 *  Frequency hopping schedule. Must be identical on the pager and the base station.
 */

#ifndef INC_HOP_H_
#define INC_HOP_H_

#include <stdint.h>

#define HOP_CHANNELS    16
#define HOP_BASE_FREQ   915400000	// channel 0, Hz
#define HOP_SPACING     600000		// gap between channels, Hz

void hop_seed(uint32_t seed);
uint32_t hop_random(void);
void hop_init(uint32_t seed);
uint8_t hop_channel(uint32_t frame);
uint32_t hop_frequency(uint8_t channel);

#endif /* INC_HOP_H_ */
