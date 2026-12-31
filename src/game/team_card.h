/* CTeamCardDrawer (FUN_08acd908): the team card the Team Formation screens show, in
 * the shapes the game uses there:
 *   - TEAM_CARD_TOP (types 2 / 3, FUN_08aca50c): bm_cat00, the number, name, owner,
 *     the members' names and pictures, the emblem, the formation grid, and in Battle
 *     Mode "Battles No." and "Rating"; the top menu's (CTeamDataWnd type 3 at
 *     (0xBE, 0x41)) and Select Team's list (type 2);
 *   - TEAM_CARD_MEMBERS (type 4, FUN_08aca850): bm_can00, the same without the grid
 *     and the records (Register Member's, at (0xCD, 0xC)).
 * An unused team shows the background and its number only. */
#ifndef GAME_TEAM_CARD_H
#define GAME_TEAM_CARD_H

#include <stdbool.h>

#define TEAM_CARD_W 0x115 /* FUN_08ad2c44 */

enum { TEAM_CARD_TOP = 2, TEAM_CARD_MEMBERS = 4 };
#define TEAM_CARD_REPLAY_MEMBERS 3
#define TEAM_CARD_REPLAY_W 0xCC

int team_card_height(int type);
/* Team `team` (or -1) with `number` (1-16) at (x, y); `lit` picks the green
 * background (the window's sub-type 1), else the red one. Returns the height. */
int team_card_draw(int team, int number, int type, int x, int y, bool lit);
/* The Test Program's card of a battle team (type 8): side 0 Enemy, 1 Friend.
 * Returns its height. */
int team_card_draw_battle(int side, int x, int y);

/* The Replay Data screen's team panel (CReplayFileWnd FUN_08a59bc4: the drawer with
 * the layout at 0x08c26690, name (0x2C, 0x11), members (0x38, 0x2D), grid (8, 0x2F),
 * nothing else): bm_can00, 0xCC wide, in palette 0 (`friend_side`, green) or 1 (red), the team's
 * name, "1 2 3" and up to three members' names, and the grid with their marks at
 * `spot` (-1 none). */
void team_card_draw_replay(bool friend_side, const char *team, const char *const names[TEAM_CARD_REPLAY_MEMBERS],
                           const int spot[TEAM_CARD_REPLAY_MEMBERS], int x, int y);

/* CTeamFormationWnd (0x22 square, at (0x1B6, 0x12) on Register Member): the grid
 * with member `slot` marked; `moving_spot` >= 0 draws that member there instead. */
void team_formation_draw(int team, int slot, int moving_spot, int x, int y);

/* The team's 32 x 32 emblem (FUN_08ad2b54's texture) at (x, y). */
void team_card_draw_emblem(int team, int x, int y);
/* The same squeezed to size x size (the league table draws it 16 x 16). */
void team_card_draw_emblem_size(int team, int x, int y, int size);
/* Select Team's column of team cards (FUN_08acfde8: x 0xBE, y 0x10), shared by
 * Team Formation and the Battle Arena; the card under `cursor` framed. */
#define TEAM_LIST_X 0xBE
#define TEAM_LIST_Y 0x10
#define TEAM_LIST_PITCH 0x68 /* measured on the owner's PPSSPP shot; the game bends its cards on a carousel */
#define TEAM_LIST_ROWS 2
void team_card_list_draw(int cursor, int scroll, bool keys);
/* The port's mouse on that list: pointing at a team card in view moves the cursor to
 * it, a click picks it (circle on the next frame). True when the cursor moved. */
bool team_card_list_mouse(int *cursor);
/* The same column for any list: entry i is team card teams[i] (i itself when teams is
 * NULL), numbered first_number + i; the mouse on a list of `count`. */
void team_card_list_draw_teams(const int *teams, int count, int first_number, int cursor, int scroll, bool keys);
bool team_card_list_mouse_n(int *cursor, int count);

#endif
