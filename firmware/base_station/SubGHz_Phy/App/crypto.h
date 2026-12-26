/*
 * crypto.h
 *
 *  AES-256-GCM for pager packets: the text is hidden, and a tag proves
 *  nobody changed the packet (or made it up) without the key.
 */

#ifndef INC_CRYPTO_H_
#define INC_CRYPTO_H_

#include <stdint.h>

#define TAG_LEN 8	// bytes of the 16-byte GCM tag we send (8 is plenty, and saves ~40 ms of airtime)

void crypto_seal(const uint8_t header[4], uint32_t frame, const uint8_t *plain, uint8_t len,
                 uint8_t *cipher, uint8_t *tag);
uint8_t crypto_open(const uint8_t header[4], uint32_t frame, const uint8_t *cipher, uint8_t len,
                    const uint8_t *tag, uint8_t *plain);

#endif /* INC_CRYPTO_H_ */
