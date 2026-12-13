/* Software Setup's direction and elevation editors (CSoftDesignMngr modes 0x18 /
 * 0x19): CSoftDirectionWnd (FUN_08a98d3c) and CSoftElevationWnd (FUN_08a9ab50), each
 * a whole-screen 3D view drawn with the game's own models (parts/soft/gmo/, CSoftModel
 * FUN_08a9c7d4) plus a small window with the value. The rules for the value itself
 * are in pgchip_edit.c (pgchip_angle_edit); oke_param.c owns the editing. See
 * docs/screens.md ("Software Setup"). */
#ifndef GAME_SOFT_ANGLE_H
#define GAME_SOFT_ANGLE_H

#include <stdbool.h>
#include <stdint.h>

#include "okedb.h"

/* Opens the view (the camera back at its start: FUN_08a9941c / FUN_08a9b1b0). */
void soft_angle_open(bool elevation);
/* The stick turns the direction view's camera (FUN_08a9974c); call once a frame
 * with the frame's time. */
void soft_angle_input(float dt);
/* CAnalogRotator, one axis (FUN_08b04840 / FUN_08b048f8 / FUN_08b04ce4): the stick
 * level -63..63 sets a speed of max * level / 63 a frame, reached over `time` with a
 * half-sine ease. Exposed for the tests. */
typedef struct {
    float max, time;
    int level;
    float from, to, t;
    bool running;
} SoftRotator;
int soft_stick_level(int raw);
void soft_rotator_init(SoftRotator *r, float max, float time);
void soft_rotator_step(SoftRotator *r, float dt, int level);
float soft_rotator_speed(const SoftRotator *r);
/* Draws the view of `centideg` (hundredths of a degree), with `card`'s OKE in the
 * direction view, and the value window ("Direct." / "Elevat."); `tenths` shows one
 * decimal (a step of 10). */
void soft_angle_draw(const OkeDataBase *card, bool elevation, int centideg, bool tenths);
/* Software Setup's range editor (mode 0x17, CSoftRangeWnd FUN_08a9ec84): the same
 * floor with the fan or box of the range `r` (the chip's 4 range bytes) laid on it,
 * zoomed by the range's scale level. Open, then draw once a frame; the stick turns
 * the camera through soft_angle_input. */
void soft_range_open(const uint8_t *r);
void soft_range_draw(const OkeDataBase *card, const uint8_t *r);
/* The range's scale level 0-4 (FUN_08a9dac0) and the step of a distance in metres
 * (FUN_089fc410); exposed for the tests. */
int soft_range_level(const uint8_t *r);
int soft_range_step(int metres);
void soft_angle_release(void);

#endif
