/* What START and SELECT do in a battle, as CBattleDisplayMngr runs them:
 *
 *   - START (CBattleScene FUN_08863fc4) flips pause flag 0; CBattlePauseWnd
 *     (FUN_0885d954, draw FUN_0885de20) shows bd_pause while it is set.
 *   - SELECT (FUN_088620b8) opens the battle menu, CBattleMenuWnd (mode 1:
 *     FUN_0882dd18 opens, FUN_0882e6b8 updates, FUN_08835b40 draws). SELECT or cross
 *     closes it. Pause flag 1 holds the battle while it is open.
 *   - The menu's choices are the 12 display words of the save (+0x40C08); word 11 is
 *     the battle speed, which CBattleScene's update reads (0x08865100).
 *
 * Text comes from the user's EBOOT (CBattleDisplayString). What isn't ported is listed
 * in docs/battle.md. */
#ifndef GAME_BATTLE_PAUSE_H
#define GAME_BATTLE_PAUSE_H

#include <stdbool.h>
#include <stdint.h>

/* Display word 11 (FUN_0889c50c). */
enum { BSPEED_FAST = 0, BSPEED_NORMAL = 1, BSPEED_SLOW = 2, BSPEED_FRAME = 3 };

/* The menu types (eMENU_TYPE, 0x12 of them). */
enum {
    BMENU_CAMERA = 0,
    BMENU_RADAR = 1,
    BMENU_RADAR_LEVEL = 2,
    BMENU_TIME = 3,
    BMENU_OKE_INFO = 4,
    BMENU_SOFTWARE = 7,
    BMENU_COUNTER = 10,
    BMENU_SPEED = 11,
    BMENU_NOTES = 12,
    BMENU_REPLAY_CAMERA = 13,
    BMENU_RESTART = 14,
    BMENU_END = 15,
    BMENU_QUIT = 16,
    BMENU_END_MATCH = 17,
    BMENU_TYPES = 18,
};

/* The battle's kind (CBattleParam +0x6c4, FUN_0887e440), which picks the menu's rows
 * from the masks at 0x08bce418: Test Program 1, Battle Arena 2, Matchmaking 3 (the
 * flow's FUN_08948798..: FUN_0887e438(param, 3)), a Battle Mode mission 6 (7 outside
 * missions 0-0x25). */
enum { BKIND_TEST = 1, BKIND_ARENA = 2, BKIND_MATCH = 3, BKIND_MISSION = 6 };

/* The speed rule (CBattleScene update): how many battle steps this update runs and
 * how long each is. Normal: one of dt. Slow / Frame: one of dt when the time since
 * the last step is past 0.1 / 0.5 s (+0xd4bc8), else none. Fast: steps of 1/30 s
 * with the screen drawn once in 30 (the frame manager's no-draw flag); the port
 * returns the 30 and the caller stops early when its time budget is spent. */
typedef struct BattleSpeedClock {
    float acc; /* +0xd4bc8 */
} BattleSpeedClock;

int battle_speed_steps(int speed, float dt, BattleSpeedClock *clock, float *step_dt);

/* Port: Normal speed in steps of BATTLE_FIXED_STEP instead of one step of the frame's
 * length, so two PCs step a battle alike (Network Play, docs/network-play.md). The PSP
 * steps once a frame with the frame's length, which is 1/30 s at its usual 30 fps
 * (main loop: vblanks / 60; CBattleScene update FUN_08864c64). Up to
 * BATTLE_FIXED_MAX steps an update; time beyond that is dropped (the battle slows
 * rather than freezing the screen). Off by default; --fixed-step turns it on. */
#define BATTLE_FIXED_STEP (1.0f / 30.0f)
#define BATTLE_FIXED_MAX 4
extern bool g_battle_fixed_step;

/* The menu's rows (FUN_0882c210 then FUN_08835708): bit t is set when the kind's mask
 * and the save's battle menu limit for type t (CMenuLimitDataBase word 0x70 + t, not 0)
 * both allow it. Network play and replays, which narrow it further, aren't ported. */
uint32_t battle_menu_row_mask(int kind, const int limits[BMENU_TYPES]);
/* In a network battle (CBattleScene +0xd4b60) FUN_0882c210 keeps only rows 0-6 and
 * Notes (mask 0x107F): no Software / Counter display, Battle Speed, Restart, End or
 * Quit. */
uint32_t battle_menu_row_mask_net(uint32_t mask);

/* What the menu asked the battle to do. */
enum { BPAUSE_NONE, BPAUSE_RESTART, BPAUSE_END };

void battle_pause_reset(int kind);
/* One update: START, SELECT and the open menu's input. `manual_watched`: the watched
 * OKE is one the player drives (Camera Mode is locked then). */
int battle_pause_update(float dt, bool manual_watched);
bool battle_pause_holds(void); /* either pause flag: no battle steps */
bool battle_pause_menu_open(void);
void battle_pause_draw(void);  /* over the HUD */

/* Network Play (after battle_pause_reset). START / SELECT only change the flags this
 * PC sends with its pad (battle_pause_net_flags); each stepped lockstep frame then
 * gives this PC's own flags back, which pause / open the menu, and the other players'
 * flags, which show "Paused" / "Viewing the menu." (CNetBattlePauseInfoWnd). */
void battle_pause_set_net(bool on);
uint8_t battle_pause_net_flags(void);
void battle_pause_net_frame(uint8_t own, uint8_t others);

/* CBattleDisplayString's "Yes" / "No" (0x34 / 0x35), for the battle's other questions. */
const char *battle_yes_no(bool yes);

#endif
