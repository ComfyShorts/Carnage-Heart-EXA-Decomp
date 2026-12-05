/* See movie_avi.h. The JPEG tables below are the JPEG standard's own examples (ITU-T
 * T.81 Annex K), not the game's. */
#include "movie_avi.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- baseline JPEG ---- */

static const uint8_t k_zigzag[64] = {
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48,
    41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23,
    30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

static const uint8_t k_quant_luma[64] = {
    16, 11, 10, 16, 24,  40,  51,  61,  12, 12, 14, 19, 26,  58,  60,  55,  14, 13, 16, 24, 40,  57,
    69, 56, 14, 17, 22,  29,  51,  87,  80, 62, 18, 22, 37,  56,  68,  109, 103, 77, 24, 35, 55, 64,
    81, 104, 113, 92, 49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99};

static const uint8_t k_quant_chroma[64] = {
    17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99,
    99, 99, 47, 66, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99};

static const uint8_t k_dc_luma_bits[16] = {0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0};
static const uint8_t k_dc_chroma_bits[16] = {0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0};
static const uint8_t k_dc_vals[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
static const uint8_t k_ac_luma_bits[16] = {0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d};
static const uint8_t k_ac_luma_vals[162] = {
    0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71,
    0x14, 0x32, 0x81, 0x91, 0xa1, 0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72,
    0x82, 0x09, 0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37,
    0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59,
    0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83,
    0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3,
    0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3,
    0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2,
    0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa};
static const uint8_t k_ac_chroma_bits[16] = {0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77};
static const uint8_t k_ac_chroma_vals[162] = {
    0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22,
    0x32, 0x81, 0x08, 0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15, 0x62, 0x72, 0xd1,
    0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36,
    0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58,
    0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a,
    0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a,
    0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba,
    0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda,
    0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa};

typedef struct Huff {
    uint16_t code[256];
    uint8_t len[256];
} Huff;

static void huff_build(Huff *h, const uint8_t bits[16], const uint8_t *vals)
{
    memset(h, 0, sizeof *h);
    int k = 0;
    uint16_t code = 0;
    for (int l = 1; l <= 16; l++) {
        for (int i = 0; i < bits[l - 1]; i++, k++) {
            h->code[vals[k]] = code++;
            h->len[vals[k]] = (uint8_t)l;
        }
        code <<= 1;
    }
}

typedef struct Out {
    uint8_t *p;
    size_t n, cap;
    uint32_t acc;
    int bits;
    bool full;
} Out;

static void put8(Out *o, uint8_t b)
{
    if (o->n < o->cap)
        o->p[o->n++] = b;
    else
        o->full = true;
}

static void put16(Out *o, int v)
{
    put8(o, (uint8_t)(v >> 8));
    put8(o, (uint8_t)v);
}

static void put_bits(Out *o, uint32_t v, int n)
{
    o->acc = (o->acc << n) | (v & ((1u << n) - 1u));
    o->bits += n;
    while (o->bits >= 8) {
        uint8_t b = (uint8_t)(o->acc >> (o->bits - 8));
        put8(o, b);
        if (b == 0xFF)
            put8(o, 0);
        o->bits -= 8;
    }
}

static void flush_bits(Out *o)
{
    if (o->bits > 0)
        put_bits(o, 0x7F, 8 - o->bits);
}

typedef struct Jpeg {
    int quality;
    float q[2][64]; /* divisors in natural order, with the DCT's scale */
    uint8_t qt[2][64]; /* zigzag order, for the header */
    Huff dc[2], ac[2];
} Jpeg;

static void jpeg_init(Jpeg *j, int quality)
{
    if (quality < 1)
        quality = 1;
    if (quality > 100)
        quality = 100;
    j->quality = quality;
    int s = quality < 50 ? 5000 / quality : 200 - quality * 2;
    for (int t = 0; t < 2; t++)
        for (int i = 0; i < 64; i++) {
            int v = ((t ? k_quant_chroma : k_quant_luma)[i] * s + 50) / 100;
            v = v < 1 ? 1 : v > 255 ? 255 : v;
            j->q[t][i] = (float)v;
        }
    for (int t = 0; t < 2; t++)
        for (int i = 0; i < 64; i++)
            j->qt[t][i] = (uint8_t)j->q[t][k_zigzag[i]];
    huff_build(&j->dc[0], k_dc_luma_bits, k_dc_vals);
    huff_build(&j->dc[1], k_dc_chroma_bits, k_dc_vals);
    huff_build(&j->ac[0], k_ac_luma_bits, k_ac_luma_vals);
    huff_build(&j->ac[1], k_ac_chroma_bits, k_ac_chroma_vals);
}

static float g_cos[8][8]; /* c(u) cos((2x + 1) u pi / 16) / 2 */

static void dct_init(void)
{
    if (g_cos[0][0] != 0.0f)
        return;
    for (int u = 0; u < 8; u++)
        for (int x = 0; x < 8; x++)
            g_cos[u][x] = (u == 0 ? 0.70710678f : 1.0f) * 0.5f * cosf((float)((2 * x + 1) * u) * 3.14159265f / 16.0f);
}

/* Forward DCT of a block (values -128..127), quantized, in zigzag order. */
static void dct_quant(const float in[64], const float q[64], int out[64])
{
    float tmp[64], co[64];
    for (int y = 0; y < 8; y++)
        for (int u = 0; u < 8; u++) {
            float s = 0.0f;
            for (int x = 0; x < 8; x++)
                s += in[y * 8 + x] * g_cos[u][x];
            tmp[y * 8 + u] = s;
        }
    for (int u = 0; u < 8; u++)
        for (int v = 0; v < 8; v++) {
            float s = 0.0f;
            for (int y = 0; y < 8; y++)
                s += tmp[y * 8 + u] * g_cos[v][y];
            co[v * 8 + u] = s;
        }
    for (int i = 0; i < 64; i++) {
        float c = co[k_zigzag[i]] / q[k_zigzag[i]];
        out[i] = (int)(c < 0.0f ? c - 0.5f : c + 0.5f);
    }
}

static int bit_size(int v)
{
    if (v < 0)
        v = -v;
    int n = 0;
    while (v) {
        n++;
        v >>= 1;
    }
    return n;
}

static void put_value(Out *o, int v, int n)
{
    if (n)
        put_bits(o, (uint32_t)(v < 0 ? v - 1 : v), n);
}

static void encode_block(Out *o, const Jpeg *j, int t, const float in[64], int *pred)
{
    int c[64];
    dct_quant(in, j->q[t], c);
    int d = c[0] - *pred;
    *pred = c[0];
    int n = bit_size(d);
    put_bits(o, j->dc[t].code[n], j->dc[t].len[n]);
    put_value(o, d, n);
    int run = 0;
    for (int i = 1; i < 64; i++) {
        if (c[i] == 0) {
            run++;
            continue;
        }
        while (run > 15) {
            put_bits(o, j->ac[t].code[0xF0], j->ac[t].len[0xF0]);
            run -= 16;
        }
        n = bit_size(c[i]);
        int sym = run << 4 | n;
        put_bits(o, j->ac[t].code[sym], j->ac[t].len[sym]);
        put_value(o, c[i], n);
        run = 0;
    }
    if (run)
        put_bits(o, j->ac[t].code[0], j->ac[t].len[0]);
}

static void put_dht(Out *o, int cls, int id, const uint8_t bits[16], const uint8_t *vals)
{
    int n = 0;
    for (int i = 0; i < 16; i++)
        n += bits[i];
    put16(o, 0xFFC4);
    put16(o, 2 + 1 + 16 + n);
    put8(o, (uint8_t)(cls << 4 | id));
    for (int i = 0; i < 16; i++)
        put8(o, bits[i]);
    for (int i = 0; i < n; i++)
        put8(o, vals[i]);
}

static size_t jpeg_encode(const Jpeg *j, const uint32_t *rgba, int w, int h, uint8_t *dst, size_t cap)
{
    dct_init();
    Out o = {dst, 0, cap, 0, 0, false};
    put16(&o, 0xFFD8);
    put16(&o, 0xFFE0); /* JFIF */
    put16(&o, 16);
    put8(&o, 'J'), put8(&o, 'F'), put8(&o, 'I'), put8(&o, 'F'), put8(&o, 0);
    put16(&o, 0x0101);
    put8(&o, 0), put16(&o, 1), put16(&o, 1), put8(&o, 0), put8(&o, 0);
    for (int t = 0; t < 2; t++) {
        put16(&o, 0xFFDB);
        put16(&o, 67);
        put8(&o, (uint8_t)t);
        for (int i = 0; i < 64; i++)
            put8(&o, j->qt[t][i]);
    }
    put16(&o, 0xFFC0);
    put16(&o, 17);
    put8(&o, 8);
    put16(&o, h);
    put16(&o, w);
    put8(&o, 3);
    put8(&o, 1), put8(&o, 0x22), put8(&o, 0);
    put8(&o, 2), put8(&o, 0x11), put8(&o, 1);
    put8(&o, 3), put8(&o, 0x11), put8(&o, 1);
    put_dht(&o, 0, 0, k_dc_luma_bits, k_dc_vals);
    put_dht(&o, 1, 0, k_ac_luma_bits, k_ac_luma_vals);
    put_dht(&o, 0, 1, k_dc_chroma_bits, k_dc_vals);
    put_dht(&o, 1, 1, k_ac_chroma_bits, k_ac_chroma_vals);
    put16(&o, 0xFFDA);
    put16(&o, 12);
    put8(&o, 3);
    put8(&o, 1), put8(&o, 0x00);
    put8(&o, 2), put8(&o, 0x11);
    put8(&o, 3), put8(&o, 0x11);
    put8(&o, 0), put8(&o, 63), put8(&o, 0);
    int pred[3] = {0, 0, 0};
    float yb[4][64], cb[64], cr[64];
    for (int my = 0; my < h; my += 16)
        for (int mx = 0; mx < w; mx += 16) {
            memset(cb, 0, sizeof cb);
            memset(cr, 0, sizeof cr);
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    uint32_t p = rgba[(my + y) * w + mx + x];
                    float r = (float)(p & 0xFF), g = (float)((p >> 8) & 0xFF), b = (float)((p >> 16) & 0xFF);
                    int blk = (y >> 3) * 2 + (x >> 3);
                    yb[blk][(y & 7) * 8 + (x & 7)] = 0.299f * r + 0.587f * g + 0.114f * b - 128.0f;
                    int ci = (y >> 1) * 8 + (x >> 1);
                    cb[ci] += (-0.168736f * r - 0.331264f * g + 0.5f * b) * 0.25f;
                    cr[ci] += (0.5f * r - 0.418688f * g - 0.081312f * b) * 0.25f;
                }
            for (int k = 0; k < 4; k++)
                encode_block(&o, j, 0, yb[k], &pred[0]);
            encode_block(&o, j, 1, cb, &pred[1]);
            encode_block(&o, j, 1, cr, &pred[2]);
        }
    flush_bits(&o);
    put16(&o, 0xFFD9);
    return o.full ? 0 : o.n;
}

size_t movie_jpeg_encode(const uint32_t *rgba, int w, int h, int quality, uint8_t *out, size_t cap)
{
    Jpeg j;
    jpeg_init(&j, quality);
    return jpeg_encode(&j, rgba, w, h, out, cap);
}

/* ---- the AVI ---- */

typedef struct IndexEntry {
    uint32_t id, flags, offset, size;
} IndexEntry;

struct MovieAvi {
    FILE *f;
    Jpeg jpeg;
    uint8_t *buf;
    size_t cap;
    IndexEntry *index;
    int entries, index_cap;
    int frames;
    uint32_t samples;
    uint32_t largest;
    long movi_at; /* the "movi" fourcc */
    bool error;
};

#define FCC(a, b, c, d) ((uint32_t)(a) | (uint32_t)(b) << 8 | (uint32_t)(c) << 16 | (uint32_t)(d) << 24)

static void w32(MovieAvi *m, uint32_t v)
{
    uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    if (fwrite(b, 1, 4, m->f) != 4)
        m->error = true;
}

static void w16(MovieAvi *m, uint16_t v)
{
    uint8_t b[2] = {(uint8_t)v, (uint8_t)(v >> 8)};
    if (fwrite(b, 1, 2, m->f) != 2)
        m->error = true;
}

static void at32(MovieAvi *m, long pos, uint32_t v)
{
    long here = ftell(m->f);
    fseek(m->f, pos, SEEK_SET);
    w32(m, v);
    fseek(m->f, here, SEEK_SET);
}

/* The fixed header's places (bytes from the file's start). */
#define AT_RIFF_SIZE 4
#define AT_AVIH_FRAMES 48
#define AT_AVIH_BUFFER 60
#define AT_VIDS_LENGTH 140
#define AT_VIDS_BUFFER 144
#define AT_AUDS_LENGTH 264
#define AT_MOVI_SIZE 318

static void write_header(MovieAvi *m)
{
    uint32_t us = (uint32_t)(1000000000ull / MOVIE_RATE);
    w32(m, FCC('R', 'I', 'F', 'F'));
    w32(m, 0);
    w32(m, FCC('A', 'V', 'I', ' '));
    w32(m, FCC('L', 'I', 'S', 'T'));
    w32(m, 4 + 64 + 124 + 102);
    w32(m, FCC('h', 'd', 'r', 'l'));
    w32(m, FCC('a', 'v', 'i', 'h')); /* 24 */
    w32(m, 56);
    w32(m, us);
    w32(m, 0);
    w32(m, 0);
    w32(m, 0x10); /* AVIF_HASINDEX */
    w32(m, 0);    /* 48: frames */
    w32(m, 0);
    w32(m, 2);
    w32(m, 0); /* 60: largest chunk */
    w32(m, MOVIE_W);
    w32(m, MOVIE_H);
    for (int i = 0; i < 4; i++)
        w32(m, 0);
    /* 88: the video stream */
    w32(m, FCC('L', 'I', 'S', 'T'));
    w32(m, 4 + 64 + 48);
    w32(m, FCC('s', 't', 'r', 'l'));
    w32(m, FCC('s', 't', 'r', 'h'));
    w32(m, 56);
    w32(m, FCC('v', 'i', 'd', 's'));
    w32(m, FCC('M', 'J', 'P', 'G'));
    w32(m, 0);
    w32(m, 0);
    w32(m, 0);
    w32(m, 1000);       /* scale */
    w32(m, MOVIE_RATE); /* rate */
    w32(m, 0);
    w32(m, 0); /* 140: length */
    w32(m, 0); /* 144: buffer */
    w32(m, 0xFFFFFFFFu);
    w32(m, 0);
    w16(m, 0), w16(m, 0), w16(m, MOVIE_W), w16(m, MOVIE_H);
    w32(m, FCC('s', 't', 'r', 'f'));
    w32(m, 40);
    w32(m, 40);
    w32(m, MOVIE_W);
    w32(m, MOVIE_H);
    w16(m, 1);
    w16(m, 24);
    w32(m, FCC('M', 'J', 'P', 'G'));
    w32(m, MOVIE_W * MOVIE_H * 3);
    for (int i = 0; i < 4; i++)
        w32(m, 0);
    /* 212: the sound stream */
    w32(m, FCC('L', 'I', 'S', 'T'));
    w32(m, 4 + 64 + 26);
    w32(m, FCC('s', 't', 'r', 'l'));
    w32(m, FCC('s', 't', 'r', 'h'));
    w32(m, 56);
    w32(m, FCC('a', 'u', 'd', 's'));
    w32(m, 0);
    w32(m, 0);
    w32(m, 0);
    w32(m, 0);
    w32(m, 1);              /* scale */
    w32(m, MOVIE_AUDIO_HZ); /* rate */
    w32(m, 0);
    w32(m, 0); /* 264: length in samples */
    w32(m, MOVIE_AUDIO_HZ * 4);
    w32(m, 0xFFFFFFFFu);
    w32(m, 4);
    w16(m, 0), w16(m, 0), w16(m, 0), w16(m, 0);
    w32(m, FCC('s', 't', 'r', 'f'));
    w32(m, 18);
    w16(m, 1);
    w16(m, 2);
    w32(m, MOVIE_AUDIO_HZ);
    w32(m, MOVIE_AUDIO_HZ * 4);
    w16(m, 4);
    w16(m, 16);
    w16(m, 0);
    /* 314: the data */
    w32(m, FCC('L', 'I', 'S', 'T'));
    w32(m, 0); /* 318 */
    m->movi_at = ftell(m->f);
    w32(m, FCC('m', 'o', 'v', 'i'));
}

MovieAvi *movie_avi_open(const char *path, int quality)
{
    MovieAvi *m = calloc(1, sizeof *m);
    if (!m)
        return NULL;
    m->f = fopen(path, "wb");
    m->cap = (size_t)MOVIE_W * MOVIE_H * 3;
    m->buf = malloc(m->cap);
    if (!m->f || !m->buf) {
        if (m->f)
            fclose(m->f);
        free(m->buf);
        free(m);
        return NULL;
    }
    jpeg_init(&m->jpeg, quality);
    write_header(m);
    if (m->error) {
        fclose(m->f);
        free(m->buf);
        free(m);
        return NULL;
    }
    return m;
}

static bool chunk(MovieAvi *m, uint32_t id, const void *data, uint32_t size, uint32_t flags)
{
    if (m->entries == m->index_cap) {
        int n = m->index_cap ? m->index_cap * 2 : 4096;
        IndexEntry *e = realloc(m->index, (size_t)n * sizeof *e);
        if (!e)
            return false;
        m->index = e;
        m->index_cap = n;
    }
    long at = ftell(m->f);
    m->index[m->entries++] = (IndexEntry){id, flags, (uint32_t)(at - m->movi_at), size};
    w32(m, id);
    w32(m, size);
    if (size && fwrite(data, 1, size, m->f) != size)
        m->error = true;
    if (size & 1)
        fputc(0, m->f);
    if (size > m->largest)
        m->largest = size;
    return !m->error;
}

bool movie_avi_frame(MovieAvi *m, const uint32_t *rgba)
{
    size_t n = jpeg_encode(&m->jpeg, rgba, MOVIE_W, MOVIE_H, m->buf, m->cap);
    if (!n)
        return false;
    m->frames++;
    return chunk(m, FCC('0', '0', 'd', 'c'), m->buf, (uint32_t)n, 0x10);
}

bool movie_avi_audio(MovieAvi *m, const int16_t *stereo, int frames)
{
    if (frames <= 0)
        return true;
    m->samples += (uint32_t)frames;
    return chunk(m, FCC('0', '1', 'w', 'b'), stereo, (uint32_t)frames * 4u, 0x10);
}

bool movie_avi_close(MovieAvi *m)
{
    if (!m)
        return false;
    long end = ftell(m->f);
    w32(m, FCC('i', 'd', 'x', '1'));
    w32(m, (uint32_t)m->entries * 16u);
    for (int i = 0; i < m->entries; i++) {
        w32(m, m->index[i].id);
        w32(m, m->index[i].flags);
        w32(m, m->index[i].offset);
        w32(m, m->index[i].size);
    }
    long total = ftell(m->f);
    at32(m, AT_RIFF_SIZE, (uint32_t)(total - 8));
    at32(m, AT_AVIH_FRAMES, (uint32_t)m->frames);
    at32(m, AT_AVIH_BUFFER, m->largest);
    at32(m, AT_VIDS_LENGTH, (uint32_t)m->frames);
    at32(m, AT_VIDS_BUFFER, m->largest);
    at32(m, AT_AUDS_LENGTH, m->samples);
    at32(m, AT_MOVI_SIZE, (uint32_t)(end - m->movi_at));
    bool ok = !m->error && fclose(m->f) == 0;
    free(m->index);
    free(m->buf);
    free(m);
    return ok;
}

int movie_avi_frames(const MovieAvi *m) { return m ? m->frames : 0; }

uint64_t movie_avi_bytes(const MovieAvi *m)
{
    return m && m->f ? (uint64_t)ftell(m->f) : 0;
}
