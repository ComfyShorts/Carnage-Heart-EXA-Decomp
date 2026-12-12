/* See blowfish.h. Hand-written standard Blowfish; the tables come from the EBOOT. */
#include "blowfish.h"

#include <string.h>

#include <SDL3/SDL.h>

#include "gamedata.h"
#include "packfile.h"

#define P_INIT 0x00487FD0u /* 0x08c8bfd0: 18 words */
#define S_INIT 0x00488018u /* 0x08c8c018: 4 x 256 words */

static uint32_t f(const Blowfish *bf, uint32_t x)
{
    uint32_t h = bf->s[0][x >> 24] + bf->s[1][(x >> 16) & 0xFF];
    return (h ^ bf->s[2][(x >> 8) & 0xFF]) + bf->s[3][x & 0xFF];
}

void blowfish_encrypt_block(const Blowfish *bf, uint32_t *l, uint32_t *r)
{
    uint32_t a = *l, b = *r;
    for (int i = 0; i < 16; i += 2) {
        a ^= bf->p[i];
        b ^= f(bf, a);
        b ^= bf->p[i + 1];
        a ^= f(bf, b);
    }
    a ^= bf->p[16];
    b ^= bf->p[17];
    *l = b;
    *r = a;
}

void blowfish_decrypt_block(const Blowfish *bf, uint32_t *l, uint32_t *r)
{
    uint32_t a = *l, b = *r;
    for (int i = 17; i > 1; i -= 2) {
        a ^= bf->p[i];
        b ^= f(bf, a);
        b ^= bf->p[i - 1];
        a ^= f(bf, b);
    }
    a ^= bf->p[1];
    b ^= bf->p[0];
    *l = b;
    *r = a;
}

bool blowfish_init(Blowfish *bf, const uint8_t *key, size_t len)
{
    if (!gamedata_available() || !key || len == 0 || len > BLOWFISH_KEY_MAX)
        return false;
    for (int i = 0; i < 18; i++)
        bf->p[i] = gamedata_word(P_INIT + 4u * (uint32_t)i, 0);
    for (int b = 0; b < 4; b++)
        for (int i = 0; i < 256; i++)
            bf->s[b][i] = gamedata_word(S_INIT + 4u * (uint32_t)(b * 256 + i), 0);
    size_t j = 0;
    for (int i = 0; i < 18; i++) {
        uint32_t d = 0;
        for (int k = 0; k < 4; k++) {
            d = d << 8 | key[j];
            j = (j + 1) % len;
        }
        bf->p[i] ^= d;
    }
    uint32_t l = 0, r = 0;
    for (int i = 0; i < 18; i += 2) {
        blowfish_encrypt_block(bf, &l, &r);
        bf->p[i] = l;
        bf->p[i + 1] = r;
    }
    for (int b = 0; b < 4; b++)
        for (int i = 0; i < 256; i += 2) {
            blowfish_encrypt_block(bf, &l, &r);
            bf->s[b][i] = l;
            bf->s[b][i + 1] = r;
        }
    return true;
}

static size_t run(const Blowfish *bf, const uint8_t *src, uint8_t *dst, size_t len, bool enc)
{
    size_t out = (len + 7) & ~(size_t)7;
    for (size_t o = 0; o < out; o += 8) {
        uint8_t blk[8] = {0};
        memcpy(blk, src + o, len - o < 8 ? len - o : 8);
        uint32_t l, r;
        memcpy(&l, blk, 4);
        memcpy(&r, blk + 4, 4);
        if (enc)
            blowfish_encrypt_block(bf, &l, &r);
        else
            blowfish_decrypt_block(bf, &l, &r);
        memcpy(dst + o, &l, 4);
        memcpy(dst + o + 4, &r, 4);
    }
    return out;
}

size_t blowfish_encrypt(const Blowfish *bf, const uint8_t *src, uint8_t *dst, size_t len)
{
    return run(bf, src, dst, len, true);
}

size_t blowfish_decrypt(const Blowfish *bf, const uint8_t *src, uint8_t *dst, size_t len)
{
    return run(bf, src, dst, len & ~(size_t)7, false);
}

int blowfish_pack_key(const char *path, uint8_t key[BLOWFISH_KEY_MAX])
{
    Pack pack;
    if (pack_open(&pack, "disc0:/PSP_GAME/USRDIR") < 0)
        return -1;
    const PackEntry *e = pack_find(&pack, path);
    long n = -1;
    if (e && e->size > 0 && e->size <= BLOWFISH_KEY_MAX)
        n = pack_read(&pack, e, key, BLOWFISH_KEY_MAX);
    pack_close(&pack);
    if (n <= 0)
        SDL_Log("[blowfish] %s: not in the pack", path);
    return n > 0 ? (int)n : -1;
}
