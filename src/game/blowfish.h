/* The game's Blowfish (FUN_08b06cdc .. FUN_08b079c0): standard Blowfish in ECB mode,
 * used by the Matchmaking transfer files (match_export.c) with a key from the pack.
 *
 *   - FUN_08b06cdc makes the context, FUN_08b06d94 runs the standard key schedule
 *     (key bytes taken big-endian, wrapping around the key);
 *   - FUN_08b06ff8 encrypts `len` bytes (zero-padded to a multiple of 8) and returns
 *     the bytes written, FUN_08b07298 decrypts;
 *   - a block is two native (little-endian) 32-bit words, L the first.
 *
 * The starting P-array and S-boxes (the digits of pi, as in every Blowfish) are read
 * from the user's EBOOT at run time (P at 0x08c8bfd0, S at 0x08c8c018); without the
 * EBOOT blowfish_init fails. */
#ifndef GAME_BLOWFISH_H
#define GAME_BLOWFISH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct Blowfish {
    uint32_t p[18];
    uint32_t s[4][256];
} Blowfish;

/* The key schedule over 1..56 key bytes. False without the EBOOT or with a bad key. */
bool blowfish_init(Blowfish *bf, const uint8_t *key, size_t len);
/* `len` bytes from src to dst, padded with zeros to a multiple of 8 when encrypting
 * (dst must have room); src and dst may be the same. Returns the bytes written. */
size_t blowfish_encrypt(const Blowfish *bf, const uint8_t *src, uint8_t *dst, size_t len);
size_t blowfish_decrypt(const Blowfish *bf, const uint8_t *src, uint8_t *dst, size_t len);
/* One block (tests). */
void blowfish_encrypt_block(const Blowfish *bf, uint32_t *l, uint32_t *r);
void blowfish_decrypt_block(const Blowfish *bf, uint32_t *l, uint32_t *r);

/* FUN_08b1385c + FUN_08b12a60: a key file from the pack ("key/match.dat"), at most
 * 0x38 bytes; its length, or -1 when it's missing or bigger. */
#define BLOWFISH_KEY_MAX 0x38
int blowfish_pack_key(const char *path, uint8_t key[BLOWFISH_KEY_MAX]);

#endif
