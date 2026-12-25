/* The game's debug menu (CDebugMenu, FUN_088b8434 .. FUN_088b861c), built by the root
 * test (FUN_08a60ac8) that the root screen (FUN_088f1d98) opens when its game flow
 * ends. The port opens it with --debug-menu (docs/mod-features/debug-menu.md). */
#ifndef GAME_DEBUG_MENU_H
#define GAME_DEBUG_MENU_H

#include <stdbool.h>
#include <stdint.h>

#include "debug_sound.h"

extern bool g_debug_menu; /* --debug-menu: start in the debug menu */

enum {
    DEBUG_MENU_RUNNING = 1,
    DEBUG_MENU_LEAVE = 0,       /* cross on the top menu: the root screen's game flow */
    DEBUG_MENU_ENTRANCE = 2,    /* ENTRANCE: the game flow (FUN_088d2d30) */
    DEBUG_MENU_BATTLE_MODE = 3, /* BATTLE_MODE: CBattleModeFlow (FUN_088372a0) */
    DEBUG_MENU_BRIEFING = 4,    /* BRIEFING: CBriefingMngr (FUN_088926d0) */
    DEBUG_MENU_NET_PLAY = 5,    /* NET PLAY TEST: CNetPlayFlow (FUN_0897b778), Battle save */
};

void debug_menu_start(void);
/* One step; a DEBUG_MENU_* value. After DEBUG_MENU_BATTLE_MODE the caller runs Battle
 * Mode and calls debug_menu_resume when it ends. */
int debug_menu_update(float dt);
void debug_menu_resume(void);

/* For the test: the menu's depth (1 = top), its cursor, its item count, and the name
 * of item i of the open menu (read from the EBOOT). */
int debug_menu_depth(void);
int debug_menu_cursor(void);
int debug_menu_count(void);
const char *debug_menu_name(int i);
/* The port's line for an item it doesn't run yet (empty when none is shown). */
const char *debug_menu_note(void);
/* Is OKE Configuration (DESIGN) open? */
bool debug_menu_in_design(void);
/* Steps with the given buttons pressed (for the test; no pad). */
int debug_menu_step(float dt, unsigned pressed);
/* The same with the three kinds of press (the sound tests use repeat and trigger). */
int debug_menu_step_pad(float dt, const DebugPad *pad);
/* Is a SOUND TEST tool open? */
bool debug_menu_in_sound(void);
/* SYSTEM > PAD: open?, and row `row` (0 Push .. 4 Delay) as text: the row's label, then
 * the names of the buttons it shows this frame, space-separated (for the test). */
bool debug_menu_in_pad_test(void);
/* SYSTEM > UTILITY > OSK: the keyboard open? */
bool debug_menu_in_osk(void);
/* DIALOG TEST: open?, its dialog shown?, its "No" line. */
bool debug_menu_in_dialog_test(void);
bool debug_menu_dialog_open(void);
const char *debug_menu_dialog_title(void);
/* SYSTEM > MODEL: open? */
bool debug_menu_in_model(void);
/* SYSTEM > PRIM: open?, its shapes loaded (of 4), its camera's x and y turn. */
bool debug_menu_in_prim(void);
int debug_menu_prim_shapes(void);
void debug_menu_prim_turn(float out[2]);
/* SYSTEM > SPRITE: open?, its picture (title/logo_a.gim) loaded? */
bool debug_menu_in_sprite(void);
bool debug_menu_sprite_loaded(void);
/* SYSTEM > FONT: open, and its settings: direction, clip, spacing, size, colour, font,
 * recorded list (0/1) */
bool debug_menu_in_font(void);
void debug_menu_font_state(int out[7]);
/* SYSTEM > CHIP: open, its chip's 8 bytes and whether its cursor is on */
bool debug_menu_in_chip(void);
void debug_menu_chip_state(uint8_t out[8], bool *cursor);
/* SYSTEM > EFFECT: the effect number (+0x8404), the effects playing, and where the
 * next one plays (the matrix's translation). */
bool debug_menu_in_effect(void);
void debug_menu_effect_state(int *id, int *count, float at[3]);
/* SYSTEM > OKE VIEW: open, the body of the card it shows (-1: no model), and its
 * camera's turn about x and y. */
bool debug_menu_in_oke_view(void);
int debug_menu_oke_view_body(void);
void debug_menu_oke_view_turn(float out[2]);
/* SYSTEM > GIM IMAGE VIEWER: open, and its id, clear colour's place, x, y, drawn width
 * and height, and size factor x 10; the screen's clear colour (CRender's, ABGR). */
bool debug_menu_in_gim(void);
void debug_menu_gim_state(int out[7]);
uint32_t debug_menu_clear(void);
/* SYSTEM > ADHOC: open, and its CAdhocctl state (1 out, 7 connecting, 3 / 2 in), the
 * stand-in dialog up, the PDP socket (-1 none, 1 open, 2 deleted), the first matching
 * context (1 off, 2 host, 3 client), datagrams sent, read, and hellos heard. */
bool debug_menu_in_adhoc(void);
/* UTILITY > MSGDIALOG: open, and the dialog up (0 none, 1 the error, 2 the yes / no
 * question), its cursor (0 Yes), dialogs shown so far, the question's text. */
bool debug_menu_in_msgdialog(void);
/* ADV DEBUG FLAG: open; its row (returned) and the three switch words. */
bool debug_menu_in_adv_flag(void);
int debug_menu_adv_flag(int out[3]);
int debug_menu_msgdialog(int *cursor, int *shown, const char **text);
void debug_menu_adhoc_state(int out[7]);
/* The stick (raw 0..255, 0x80 centred) the next steps see; debug_menu_update reads the
 * pad's. */
void debug_menu_set_stick(uint8_t lx, uint8_t ly);
/* The screen's clear colour (CRender +0x4F8; 0 = black, no colour clear). */
uint32_t debug_menu_clear_color(void);
const char *debug_pad_line(int row);

/* The 8 x 8 debug font (FUN_08b78250's glyphs at 0x08c50e78, a byte a row, the lowest
 * bit on the left): row r of character c. */
unsigned debug_font_row(int c, int r);
/* The game's debug print (FUN_08b78250) in a colour. */
void debug_print_color(int x, int y, uint32_t color, const char *s);

#endif
