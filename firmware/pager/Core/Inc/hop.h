/*
 * hop.h
 *
 *  Created on: 17 Dec 2026
 *      Author: nader
 */

#ifndef INC_HOP_H_
#define INC_HOP_H_

#define HOP_CHANNELS 16

#include <stdint.h>

void hop_seed(uint32_t seed);
uint32_t hop_random(void);
void hop_init(uint32_t seed);
uint8_t hop_channel(uint32_t frame);

#endif /* INC_HOP_H_ */
