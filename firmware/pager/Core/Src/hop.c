/*
 * hop.c
 *
 *  Created on: 17 Dec 2026
 *      Author: nader
 */

#include "hop.h"

static uint32_t state = 1;	// starts at 1
static uint8_t sequence[HOP_CHANNELS];

void hop_seed(uint32_t seed) {
	state = seed;

	return;
}

uint32_t hop_random(void) {
	uint32_t shifted = state << 13;   // a copy of the state, moved 13 bits left (top 13 bits fall off)
	state = state ^ shifted;          // XOR the copy back into the state

	shifted = state >> 17;
	state = state ^ shifted;

	shifted = state << 5;
	state = state ^ shifted;

	return state;
}

void hop_init(uint32_t seed) {
	hop_seed(seed);	// restart the generator so the order depends only on the seed

	// 1. fill: entry k holds channel k
	for (int k = HOP_CHANNELS - 1; k >= 0; k--) {
		sequence[k] = k;
	}

	// 2. shuffle (Fisher-Yates): walk down from the last entry to entry 1
	for (int i = HOP_CHANNELS - 1; i >= 1; i--) {
		uint8_t j = hop_random() % (i + 1);	// random position from 0 to i

		uint8_t temp = sequence[i];	// save entry i before it gets overwritten
		sequence[i] = sequence[j];	// move entry j into position i
		sequence[j] = temp;	// put the saved value into position j
	}

	return;
}

uint8_t hop_channel(uint32_t frame) {
	return sequence[frame % HOP_CHANNELS];	// wraps back to the start every 16 frames
}

uint32_t hop_frequency(uint8_t channel) {
	uint32_t new_frequency = HOP_BASE_FREQ + (channel * HOP_SPACING);

	return new_frequency;
}
