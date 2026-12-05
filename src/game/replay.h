/* Battle replays, as CReplayCenter does them (scene +0xd4c80, FUN_08a57140 and on).
 *
 * The game doesn't record pictures. It records what drives the battle and runs the
 * battle again:
 *   - each of the six OKEs has a CReplayController (ctor FUN_08b0e48c), a pad
 *     controller over 9000 run-length entries of 4 bytes (buttons, stick x / y and a
 *     6-bit repeat count; record FUN_08b0e5ac, play FUN_08b0e538 / FUN_08b0e69c).
 *     CBattleScene::ControllerSet gives a manual OKE the real pad wrapped in the
 *     recorder, or, in a replay, the recorded pad instead (FUN_08b0ecfc);
 *   - program-driven OKEs just run their chips again, from the same random seed
 *     (CBattleParam, set before each battle by FUN_0887e46c);
 *   - once a second it also keeps each OKE's HP, lock-on target, position and facing
 *     (SOkeSecondData, 12 bytes, FUN_08a5753c / FUN_08a5780c / FUN_08a5799c), which the
 *     Replay Camera editor's timeline and field view use.
 *
 * The port does the same with its own battle (battle_sim.c): it keeps a copy of the
 * battle's setup and OKE records, the seed, and for every battle step the step's
 * length and the pad as the manual chips read it. Running those steps again gives the
 * same battle, as long as the battle code is the same: a replay made by another port
 * build may play out differently (replay_build_matches()). */
#ifndef GAME_REPLAY_H
#define GAME_REPLAY_H

#include <stdbool.h>
#include <stdint.h>

#include "battle_menu.h"
#include "battle_sim.h"

/* One battle step as the replay keeps it. */
typedef struct ReplayStep {
    float dt;          /* the step's length in seconds */
    uint32_t buttons;  /* Battle.pad_buttons */
    uint8_t lx, ly;    /* Battle.pad_lx / pad_ly */
    uint8_t pad[2];
} ReplayStep;

/* SOkeSecondData (12 bytes, CReplayCenter +0x8ca4 per OKE, 300 of them): what the
 * Replay Camera editor's timeline and field view show for each second.
 *   flags bits 0-9:  HP percent x 10 (0: destroyed; FUN_08a5753c)
 *         bits 10-11: attacked this second: 1 fired a weapon, 2 melee (FUN_08a576e4)
 *         bit 12:     took damage (FUN_08a57784)
 *         bits 13-15: locked-on OKE, 7 none
 *   pos:  x, height, y x 32, the first of the second (FUN_08a5780c)
 *   rot:  facing and turret angles in radians x 1024 (FUN_08a5799c) */
#define REPLAY_SECONDS 300
typedef struct ReplaySecond {
    uint16_t flags;
    int16_t pos[3];
    int16_t rot[2];
} ReplaySecond;

/* SReplayCameraData (CReplayCenter +0x3a0e0, FUN_08a58288): a word then one
 * SCameraRect word per second, 0-300. A rect starts at its second:
 *   bits 0-15:  four 4-bit settings (bits 0-3 the camera type)
 *   bits 16-24: length in seconds
 *   bits 25-27: the OKE it films (the timeline row)
 *   bit 31:     used */
#define REPLAY_CAMERA_SLOTS 301
#define CAM_USED 0x80000000u
#define CAM_LEN(w) (((w) >> 16) & 0x1FFu)
#define CAM_ROW(w) (((w) >> 25) & 7u)
#define CAM_PARAM(w, i) (((w) >> (4 * (i))) & 0xFu)

typedef struct Replay {
    bool valid;
    char build[48];          /* the port build that recorded it */
    BattleSetup setup;       /* the Battle Mode choices, as battle_menu_setup() gave them */
    int count;               /* OKEs */
    OkeDataBase rec[MAX_OKES]; /* each OKE's record as the battle loaded it */
    int side[MAX_OKES], member[MAX_OKES], spot[MAX_OKES];
    uint32_t seed;           /* battle_sim_start's */
    float gravity;
    ReplayStep *step;
    int steps, cap;
    int result;              /* -1: the battle didn't end (Quit / End battle) */
    float end_time;          /* Battle.time at the end */
    uint32_t end_hash;       /* replay_hash() at the end */
    int seconds;             /* whole seconds kept in sec (CReplayCenter +0x3a59c) */
    ReplaySecond sec[MAX_OKES][REPLAY_SECONDS]; /* by Battle.oke index */
    uint32_t camera[REPLAY_CAMERA_SLOTS];
} Replay;

/* The port build's name (the compile date and time), kept in each replay. */
const char *replay_build(void);
bool replay_build_matches(const Replay *r);

/* A digest of the OKEs' places, facings and HP, to check that a replay stayed in
 * step with the battle it was made from. */
uint32_t replay_hash(const Battle *b);

/* Recording: begin after battle_sim_start (b holds the loaded records), one call per
 * battle step with what the step used, end when the battle stops. */
void replay_record_begin(const BattleSetup *set, const Battle *b, uint32_t seed);
void replay_record_step(float dt, uint32_t buttons, uint8_t lx, uint8_t ly);
void replay_record_end(const Battle *b);
/* Once per battle step after the step: keeps the second's data (CBattleScene::
 * SetData4Replay FUN_08861a30 and the commit each second FUN_08a57b04). */
void replay_record_second(const Battle *b);

/* The last battle's record, to edit its camera (the Replay Camera editor). */
Replay *replay_last_edit(void);

/* Replay files (REPL<n>.CHE in the save folders ULJM05698REPLAY<n>). The game's
 * files hold its CReplayCenter (kind 3, 0x46690 bytes); the port's hold its own
 * record instead: "CHEXA-PC REPLAY", a version, then the fields above and the steps,
 * little-endian. replay_file_size / replay_to_file fill `out` (replay_file_size bytes);
 * replay_from_file checks and reads one into `r` (its steps allocated). */
size_t replay_file_size(const Replay *r);
void replay_to_file(const Replay *r, uint8_t *out);
bool replay_from_file(Replay *r, const uint8_t *data, size_t size);
void replay_free(Replay *r);
/* An OKE's name as the record holds it (header +4, up to 0x1C bytes). */
void replay_oke_name(const Replay *r, int i, char *out, size_t n);
/* Make `r` the replay Start Replay plays (a copy; e.g. one loaded from a file). */
void replay_set_last(const Replay *r);

/* The last battle's record (the one Start Replay plays), or NULL. */
const Replay *replay_last(void);
void replay_clear(void);

#endif
