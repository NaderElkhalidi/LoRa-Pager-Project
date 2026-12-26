/*
 * crypto.c
 *
 *  AES-256-GCM for pager packets.
 */

#include "main.h"
#include <string.h>
#include "crypto.h"

extern CRYP_HandleTypeDef hcryp;

// TEST KEY ONLY: bytes 00 01 02 ... 1F. The real key moves into keys.h (kept off GitHub) in step 5.
static uint32_t key[8] = { 0x00010203, 0x04050607, 0x08090A0B, 0x0C0D0E0F,
                           0x10111213, 0x14151617, 0x18191A1B, 0x1C1D1E1F };

// Scratch buffers for the AES block. It reads and writes whole 4-byte words, so these are
// lined up on 4-byte boundaries and bigger than any packet (256 bytes each).
static uint32_t in_buf[64];
static uint32_t out_buf[64];

// Load the key, nonce and header into the AES block, ready for one GCM packet.
// The nonce must never repeat for the same key:
//   word 0 = boot counter (step 3, 0 for now), word 1 = frame number,
//   word 2 = packet type ('P', 'D', ...), word 3 = the counter word the HAL needs, always 2 for GCM
static void setup_gcm(uint32_t iv[4], uint32_t *header_word) {
	CRYP_ConfigTypeDef cfg;
	HAL_CRYP_GetConfig(&hcryp, &cfg);
	cfg.DataType = CRYP_DATATYPE_8B;
	cfg.KeySize = CRYP_KEYSIZE_256B;
	cfg.pKey = key;
	cfg.Algorithm = CRYP_AES_GCM_GMAC;
	cfg.pInitVect = iv;
	cfg.Header = header_word;	// checked by the tag, but not hidden
	cfg.HeaderSize = 1;	// 1 word
	cfg.HeaderWidthUnit = CRYP_HEADERWIDTHUNIT_WORD;
	cfg.DataWidthUnit = CRYP_DATAWIDTHUNIT_BYTE;	// message size in bytes: any length works
	HAL_CRYP_SetConfig(&hcryp, &cfg);
	return;
}

// Encrypt a packet's text and make its tag (used by the sender).
// cipher gets len scrambled bytes, tag gets TAG_LEN bytes.
void crypto_seal(const uint8_t header[4], uint32_t frame, const uint8_t *plain, uint8_t len,
                 uint8_t *cipher, uint8_t *tag) {
	if (len == 0) {
		return;
	}

	uint32_t iv[4] = { 0, frame, header[1], 0x00000002 };
	uint32_t header_word;
	memcpy(&header_word, header, 4);	// the 4 header bytes as one word

	memset(in_buf, 0, sizeof in_buf);	// clean buffer, then the text
	memcpy(in_buf, plain, len);

	setup_gcm(iv, &header_word);

	uint32_t full_tag[4];	// the AES block always makes a 16-byte tag
	HAL_CRYP_Encrypt(&hcryp, in_buf, len, out_buf, 100);
	HAL_CRYPEx_AESGCM_GenerateAuthTAG(&hcryp, full_tag, 100);

	memcpy(cipher, out_buf, len);
	memcpy(tag, full_tag, TAG_LEN);	// we only send the first TAG_LEN bytes
	return;
}

// Decrypt a packet and check its tag (used by the receiver).
// Returns 1 if the packet is genuine (plain then holds the text, with a '\0' on the end),
// or 0 if it was changed, damaged or made up (plain is left alone - don't use it).
uint8_t crypto_open(const uint8_t header[4], uint32_t frame, const uint8_t *cipher, uint8_t len,
                    const uint8_t *tag, uint8_t *plain) {
	if (len == 0) {
		return 0;
	}

	uint32_t iv[4] = { 0, frame, header[1], 0x00000002 };
	uint32_t header_word;
	memcpy(&header_word, header, 4);

	// When decrypting, the bytes just after the message must be 0, otherwise the AES block mixes
	// them into the tag. In a received packet those bytes are the tag itself, so copy the message
	// into a clean, zero-filled buffer first.
	memset(in_buf, 0, sizeof in_buf);
	memcpy(in_buf, cipher, len);

	setup_gcm(iv, &header_word);

	uint32_t full_tag[4];
	HAL_CRYP_Decrypt(&hcryp, in_buf, len, out_buf, 100);
	HAL_CRYPEx_AESGCM_GenerateAuthTAG(&hcryp, full_tag, 100);

	if (memcmp(full_tag, tag, TAG_LEN) != 0) {
		return 0;	// tag doesn't match: changed, damaged or fake
	}

	memcpy(plain, out_buf, len);
	plain[len] = '\0';	// end marker, so it can go straight to draw_string_LCD
	return 1;
}
