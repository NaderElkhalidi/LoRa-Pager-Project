/*
 * hop.c
 *
 *  Created on: 17 Dec 2026
 *      Author: nader
 */

#include "hop.h"

static uint32_t state = 1;	// starts at 1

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
