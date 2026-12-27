/* The game's sound effects: CSound / CAplSound (the SE table and the banks) on top of
 * CSoundDriver (the sound thread) and the Sony sound library's sceSas voices.
 * Hand-written from the functions named in sound.c; see docs/screens.md ("Sound").
 *
 * An effect is a row of sound/sound_se_tbl.bin (in the "boot" file set): either a
 * program of one of three banks (sound/se/seset_00sys, _01bat, _02adv: .phd header,
 * .pbd ADPCM samples) or an ATRAC3plus file (sound/se/at3se/NNN.at3). */
#ifndef GAME_SOUND_H
#define GAME_SOUND_H

#include <stdbool.h>
#include <stdint.h>

/* The menu effects (rows of the SE table) the game plays by number. */
enum {
    SE_CURSOR = 9,   /* a menu cursor moved */
    SE_START = 10,   /* Start / a mode chosen on the title */
    SE_CANCEL = 0xB, /* back out (cross) */
    SE_DECIDE = 0xC, /* choose (circle) */
    SE_OK = 0xD,     /* a question answered yes, a purchase */
    SE_ERROR = 0xF,  /* not allowed */
};

/* The banks (CAplSound's three PHD slots). */
enum { SE_BANK_SYS = 0, SE_BANK_BATTLE = 1, SE_BANK_ADV = 2 };

/* CSoundDriver::initLibrary (FUN_08b2d01c) and the start of CSound: the sas core
 * (32 voices, grain 0x200), the output channel and its thread, the SE table
 * (FUN_08b3697c) and the system bank. Needs the "boot" file set open. */
void sound_init(void);
void sound_shutdown(void);
/* For tests: the same without the thread or the output channel; sound_mix then
 * renders one grain (0x200 stereo samples) at a time. */
void sound_init_offline(void);
void sound_mix(int16_t *out);

/* CSound::ResPHDOpen (FUN_08b26998) / its release: a bank in or out. */
bool sound_bank_open(int bank);
void sound_bank_close(int bank);

/* FUN_08b36b6c: SE table row `id` at `volume` (1 = the table's). Returns a handle
 * (> 0) or 0 when nothing plays. */
int sound_se(int id, float volume);
/* The same, repeating if its sample has loop marks, until sound_se_stop_all or
 * sound_se_stop: the story scenes' background sounds. (The game starts every effect
 * this way; the port only where it is known what ends it.) */
int sound_se_loop(int id, float volume);
/* FUN_08b2797c: cut off the effect a handle from sound_se names, if it still plays. */
void sound_se_stop(int handle);
/* FUN_08b36cac's simplified form: the same with a pan (-1 left .. 1 right) and a
 * volume worked out by the caller from the listener (battle effects). */
int sound_se_pan(int id, float volume, float pan);

/* CSound::seCalc3DVolume (FUN_08b37174) for FUN_08b36cac: the listener (the camera's
 * eye and the point it looks at), then an effect at a world position. Full volume
 * within the row's +0x2C units, then less by its +0x28 per unit; the pan is the
 * direction across the view. */
void sound_set_listener(const float eye[3], const float at[3]);
int sound_se_3d(int id, float volume, const float pos[3]);

/* The same for a sound that is kept up to date while it plays, as the game does for up
 * to 48 of them (FUN_08b36cac's table, FUN_08b36eb0 once a frame): its volume and pan
 * follow the listener and its place. `loop`: the sample repeats at its own loop marks
 * until it is stopped. Returns a handle (> 0) or 0. sound_3d_move gives it a new place,
 * sound_3d_bend a pitch bend of -1..1 (FUN_08b280b0; 1 is the tone's bend range, 12
 * semitones), sound_3d_stop ends it; a handle whose sound has ended does nothing. */
int sound_3d_start(int id, float volume, const float pos[3], bool loop);
void sound_3d_move(int handle, const float pos[3]);
void sound_3d_bend(int handle, float bend);
void sound_3d_stop(int handle);
bool sound_3d_playing(int handle);
/* Once a frame after sound_set_listener. */
void sound_3d_update(void);

/* CSoundDriver's five sound categories (CSoundUnitCATE, FUN_08b2c2e8): 0 music,
 * 1 voice, 2-4 the effects (an SE row's +0x16 names its own). Each has a volume
 * 0..1 (FUN_08b31c1c, +0xC) that the System Menu's Sound Levels sets from the system
 * data (CSound FUN_08b35770 music, FUN_08b3551c effects, FUN_08b359e4 voice). */
enum { SOUND_CAT_MUSIC = 0, SOUND_CAT_VOICE = 1, SOUND_CAT_SE = 2, SOUND_CATS = 5 };
void sound_set_category_volume(int cat, float volume);
float sound_category_volume(int cat);

/* For the debug menu's SE TEST: the SE table's rows, row `id` (0x38 bytes, NULL out of
 * range). */
int sound_se_count(void);
const uint8_t *sound_se_row(int id);
/* Stop every effect (FUN_08b27a60): the debug menu and the story scenes (op 0x1B). */
void sound_se_stop_all(void);
/* Once a frame: the delayed effects (the table's random delays). */
void sound_update(void);

#endif
