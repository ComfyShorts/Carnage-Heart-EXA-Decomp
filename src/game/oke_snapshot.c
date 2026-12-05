/* The OKE card's picture: the 48 x 48 close-up its card window shows. See
 * oke_snapshot.h. */
#include "oke_snapshot.h"

#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "gamedata.h"
#include "gu.h"
#include "oke_view.h"
#include "okedb.h"
#include "savedata.h"
#include "ui.h"

#define SNAP_X 0xC0
#define SNAP_Y 0x58
#define SNAP_SRC 0x60 /* the square drawn, halved into the picture */
#define SNAP_SIZE 0x30
#define HW_PICTURE 0x2B0
#define HW_PALETTE (HW_PICTURE + SNAP_SIZE * SNAP_SIZE)
#define BACK_COLORS 0x00486A00u /* 8 greys (0x08c8aa00, FUN_08a7740c) */

static bool g_queue[SAVE_CARDS];

/* One pixel of the draw buffer as R, G, B. */
static void read_pixel(const uint8_t *fb, int psm, int fbw, int x, int y, int rgb[3])
{
    if (psm == GU_PSM_8888) {
        const uint8_t *p = fb + 4 * (y * fbw + x);
        rgb[0] = p[0];
        rgb[1] = p[1];
        rgb[2] = p[2];
        return;
    }
    uint16_t v;
    memcpy(&v, fb + 2 * (y * fbw + x), 2);
    if (psm == GU_PSM_5650) {
        rgb[0] = (v & 31) * 255 / 31;
        rgb[1] = (v >> 5 & 63) * 255 / 63;
        rgb[2] = (v >> 11 & 31) * 255 / 31;
    } else if (psm == GU_PSM_5551) {
        rgb[0] = (v & 31) * 255 / 31;
        rgb[1] = (v >> 5 & 31) * 255 / 31;
        rgb[2] = (v >> 10 & 31) * 255 / 31;
    } else {
        rgb[0] = (v & 15) * 17;
        rgb[1] = (v >> 4 & 15) * 17;
        rgb[2] = (v >> 8 & 15) * 17;
    }
}

/* ---- 256 colours by median cut (the game's own quantizer, FUN_08a37184, isn't
 * ported: the colours it picks may differ) ---- */

typedef struct Box {
    int first, count; /* into the pixel order */
} Box;

static uint32_t g_px[SNAP_SIZE * SNAP_SIZE]; /* 0x00BBGGRR */
static int g_order[SNAP_SIZE * SNAP_SIZE];
static int g_axis;

static int channel(uint32_t c, int axis)
{
    return (int)(c >> (8 * axis) & 0xFF);
}

static int by_axis(const void *a, const void *b)
{
    return channel(g_px[*(const int *)a], g_axis) - channel(g_px[*(const int *)b], g_axis);
}

static int box_range(const Box *b, int *axis)
{
    int lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0};
    for (int i = 0; i < b->count; i++)
        for (int a = 0; a < 3; a++) {
            int v = channel(g_px[g_order[b->first + i]], a);
            if (v < lo[a])
                lo[a] = v;
            if (v > hi[a])
                hi[a] = v;
        }
    int best = 0;
    for (int a = 1; a < 3; a++)
        if (hi[a] - lo[a] > hi[best] - lo[best])
            best = a;
    *axis = best;
    return hi[best] - lo[best];
}

static void quantize(uint8_t *index, uint32_t *palette)
{
    int n = SNAP_SIZE * SNAP_SIZE;
    for (int i = 0; i < n; i++)
        g_order[i] = i;
    static Box boxes[256];
    int count = 1;
    boxes[0] = (Box){0, n};
    while (count < 256) {
        int pick = -1, pick_range = 0, pick_axis = 0;
        for (int b = 0; b < count; b++) {
            int axis = 0, r = boxes[b].count > 1 ? box_range(&boxes[b], &axis) : 0;
            if (r > pick_range) {
                pick = b;
                pick_range = r;
                pick_axis = axis;
            }
        }
        if (pick < 0)
            break;
        g_axis = pick_axis;
        Box *b = &boxes[pick];
        qsort(g_order + b->first, (size_t)b->count, sizeof g_order[0], by_axis);
        int half = b->count / 2;
        boxes[count++] = (Box){b->first + half, b->count - half};
        b->count = half;
    }
    memset(palette, 0, 256 * sizeof palette[0]);
    for (int b = 0; b < count; b++) {
        long sum[3] = {0, 0, 0};
        for (int i = 0; i < boxes[b].count; i++) {
            int p = g_order[boxes[b].first + i];
            for (int a = 0; a < 3; a++)
                sum[a] += channel(g_px[p], a);
            index[p] = (uint8_t)b;
        }
        uint32_t c = 0xFF000000u;
        for (int a = 0; a < 3; a++)
            c |= (uint32_t)(sum[a] / boxes[b].count) << (8 * a);
        palette[b] = c;
    }
}

/* The square copied out of the draw buffer (sceGuCopyImage, inside the frame's packet:
 * the screen's draws run later, so the buffer is read back on a later frame). */
static uint32_t g_copy[SNAP_SRC * SNAP_SRC];
static int g_pending = -1, g_pending_psm, g_wait;

bool oke_snapshot_take(int number)
{
    OkeDataBase *card = savedata_card_edit(number);
    if (!card || !card->header[0])
        return false;
    /* FUN_08a77758: the card's background grey (+0x1EB8, 0-7), the OKE over it */
    int back = card->color_block[6];
    uint32_t color = back >= 0 && back < 8 ? gamedata_word(BACK_COLORS + 4u * (uint32_t)back, 0) : 0;
    if (!color)
        color = 0xFF3F3F3Fu;
    ui_fill(SNAP_X, SNAP_Y, SNAP_SRC, SNAP_SRC, color);
    if (!oke_view_draw_snapshot(card, SNAP_X, SNAP_Y, SNAP_SRC, SNAP_SRC))
        return false;
    int psm = 0, fbw = 0;
    /* render.c builds the frame's packet, swaps buffers, then runs it: the packet draws
     * into the buffer on display while it is built */
    void *fb = psp_gu_frame_buffer(true, &psm, &fbw);
    if (!fb || fbw <= 0)
        return false;
    sceGuCopyImage(psm, SNAP_X, SNAP_Y, SNAP_SRC, SNAP_SRC, fbw, fb, 0, 0, SNAP_SRC, g_copy);
    g_pending = number;
    g_pending_psm = psm;
    g_wait = 2;
    return true;
}

/* The copied square halved into the card's 48 x 48 picture and its 256 colours. */
static void finish(int number)
{
    OkeDataBase *card = savedata_card_edit(number);
    if (!card || !card->header[0])
        return;
    /* the game's sprite copy (FUN_08b767ec / 08b76808) filters it; here each picture
     * pixel is the mean of its four */
    for (int y = 0; y < SNAP_SIZE; y++)
        for (int x = 0; x < SNAP_SIZE; x++) {
            int sum[3] = {0, 0, 0}, rgb[3];
            for (int k = 0; k < 4; k++) {
                read_pixel((const uint8_t *)g_copy, g_pending_psm, SNAP_SRC, 2 * x + (k & 1), 2 * y + (k >> 1), rgb);
                for (int a = 0; a < 3; a++)
                    sum[a] += rgb[a];
            }
            g_px[y * SNAP_SIZE + x] = (uint32_t)(sum[0] / 4) | (uint32_t)(sum[1] / 4) << 8 | (uint32_t)(sum[2] / 4) << 16;
        }
    uint8_t index[SNAP_SIZE * SNAP_SIZE];
    uint32_t palette[256];
    quantize(index, palette);
    memcpy(card->hardware + HW_PICTURE, index, sizeof index);
    memcpy(card->hardware + HW_PALETTE, palette, sizeof palette);
    SDL_Log("[oke] card %d: picture taken", number + 1);
}

bool oke_snapshot_blank(int number)
{
    const OkeDataBase *card = savedata_card(number);
    if (!card || !card->header[0])
        return false;
    for (int i = 0; i < 256; i++) {
        uint32_t w;
        memcpy(&w, card->hardware + HW_PALETTE + 4 * i, 4);
        if (w)
            return false;
    }
    return true;
}

void oke_snapshot_queue(int number)
{
    if (number >= 0 && number < SAVE_CARDS)
        g_queue[number] = true;
}

void oke_snapshot_queue_blank(void)
{
    for (int i = 0; i < SAVE_CARDS; i++)
        if (oke_snapshot_blank(i))
            g_queue[i] = true;
}

bool oke_snapshot_run(void)
{
    if (g_pending >= 0) {
        if (--g_wait > 0)
            return true;
        finish(g_pending);
        oke_view_snapshot_release();
        g_pending = -1;
    }
    for (int i = 0; i < SAVE_CARDS; i++)
        if (g_queue[i]) {
            g_queue[i] = false;
            if (oke_snapshot_take(i))
                return true;
        }
    return false;
}
