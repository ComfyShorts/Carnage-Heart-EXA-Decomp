/* chexa-debug-menu-test [--elf FILE] [--disc DIR] [-v]
 *
 * The game's debug menu (CDebugMenu, FUN_088b861c) as --debug-menu opens it: the top
 * menu's 13 items and the SYSTEM / LAND / SOUND TEST sub-menus with names read from the
 * EBOOT, up and down wrap, circle opens a sub-menu and cross goes back, cross on the top
 * menu leaves, an item the port doesn't run shows a note, and the 8 x 8 debug font
 * (lowest bit on the left). Needs the EBOOT (orig/EBOOT.elf); exits 77 without it. With
 * the disc (--disc or CHEXA_DISC) it also checks that PRIM loads its four shapes. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "debug_menu.h"
#include "adhoc_lan.h"
#include "fileio.h"
#include "gamedata.h"
#include "heap.h"
#include "oke_parts.h"
#include "osk.h"
#include "psp_shim.h"
#include "savedata.h"
#include "debug_okeedit.h"
#include "debug_stagegen.h"
#include "debug_stageobj.h"
#include "game_rng.h"
#include "terrain.h"
#include "oke_data.h"
#include "oke_script.h"
#include <SDL3/SDL.h>
#include "sound.h"

static int fails;
static bool verbose;
static bool have_disc;

static void check(bool ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        fails++;
    } else if (verbose) {
        printf("ok    %s\n", what);
    }
}

static int press(unsigned b) { return debug_menu_step(1.0f / 60.0f, b); }
/* pressed, repeat and held given apart */
static int padx(unsigned pressed, unsigned repeat, unsigned held)
{
    DebugPad p = {pressed, repeat, 0, held, 0};
    return debug_menu_step_pad(1.0f / 60.0f, &p);
}
/* a held button's repeat (no first press) */
static int hold(unsigned b)
{
    DebugPad p = {0, b, 0, 0, 0};
    return debug_menu_step_pad(1.0f / 60.0f, &p);
}

/* a menu item of MOTION's, chosen from the one it is on, then circle */
static void motion_item(int item)
{
    int at;
    for (okeedit_motion(&at, NULL, NULL, NULL, NULL); at != item; okeedit_motion(&at, NULL, NULL, NULL, NULL))
        hold(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
}
static int motion_mode(void) { return okeedit_motion(NULL, NULL, NULL, NULL, NULL); }

/* OKE EDIT's MOTION (FUN_08bb0c30), from the GLOBAL menu on WRITE (4) and back there */
static void motion_tests(void)
{
    const unsigned L = PSP_CTRL_LTRIGGER, R = PSP_CTRL_RTRIGGER;
    const OkeData *od = okeedit_data();
    const OkeDataPose *w = okeedit_work();
    int item, pose, script, cmd, n;
    OkeSkel k;
    okeedit_skel(&k);
    check(k.root[1] == 0.0f && k.q[0][3] == 1.0f && k.q[5][3] == 1.0f,
          "after ASSEMBLY the OKE stands without any turn, at the origin");
    for (int i = 0; i < 3; i++)
        press(PSP_CTRL_UP);
    press(PSP_CTRL_CIRCLE);
    check(okeedit_mode() == 6 && okeedit_motion(&item, &pose, &script, &cmd, &n) == 1 && item == 0 && pose == 0 && script == 0 && cmd == 0 && n == 0,
          "MOTION opens (GLOBAL's mode 6): EDIT, pose 1, script 1, an empty list");
    hold(PSP_CTRL_UP);
    okeedit_motion(&item, NULL, NULL, NULL, NULL);
    check(item == 30, "up wraps to the last of 31 items");
    motion_item(2);
    okeedit_skel(&k);
    check(w->n_bones == od->pose[0].n_bones && w->n_bones > 0 && !memcmp(w->rotate, od->pose[0].rotate, sizeof w->rotate) &&
              k.root[1] == od->pose[0].translate[1],
          "PLAY: the work pose is pose 1 and the OKE stands in it");
    /* the numbers: L the pose, L + R the script */
    padx(0, PSP_CTRL_LEFT, L);
    okeedit_motion(NULL, &pose, NULL, NULL, NULL);
    check(pose == 511, "L + left from pose 1: pose 512");
    padx(0, PSP_CTRL_RIGHT, L);
    padx(0, PSP_CTRL_DOWN, L);
    padx(0, PSP_CTRL_RIGHT, L);
    okeedit_motion(NULL, &pose, NULL, NULL, NULL);
    check(pose == 9, "L + right, down, right: pose 10");
    padx(0, PSP_CTRL_UP, L | R);
    okeedit_motion(&item, &pose, &script, NULL, NULL);
    check(script == 248 && pose == 9 && item == 2, "L + R + up from script 1: script 249; the pose and the menu stay");
    padx(0, PSP_CTRL_DOWN, L | R);
    /* EDIT, on the bone an X turn moves */
    motion_item(0);
    int bone = -1;
    OkeDataPose was = *w;
    hold(PSP_CTRL_DOWN);
    for (int i = 0; i < w->n_bones; i++)
        if (fabsf(w->rotate[i][0] - was.rotate[i][0]) > 0.01f)
            bone = i;
    check(bone >= 0, "EDIT turns one bone");
    if (bone < 0)
        return;
    int first = bone;
    padx(0, PSP_CTRL_UP, R);
    was = *w;
    hold(PSP_CTRL_DOWN);
    hold(PSP_CTRL_RIGHT);
    padx(0, PSP_CTRL_RIGHT, PSP_CTRL_CROSS);
    bone = (first + 1) % w->n_bones;
    check(motion_mode() == 4 && fabsf(w->rotate[bone][0] - was.rotate[bone][0] - 0.0174533f) < 1e-5f &&
              fabsf(w->rotate[bone][1] - was.rotate[bone][1] + 0.0174533f) < 1e-5f &&
              fabsf(w->rotate[bone][2] - was.rotate[bone][2] - 0.0174533f) < 1e-5f,
          "R + up: the next bone; down turns X by +1 degree, right Y by -1, cross + right Z by +1");
    padx(0, PSP_CTRL_DOWN, L);
    float tens = w->rotate[bone][0] / 0.17453292f;
    check(fabsf(tens - roundf(tens)) < 1e-4f && tens != 0.0f, "L + down: X on a whole 10 degrees");
    padx(0, PSP_CTRL_RIGHT, PSP_CTRL_SQUARE);
    padx(0, PSP_CTRL_UP, PSP_CTRL_TRIANGLE);
    padx(0, PSP_CTRL_DOWN, PSP_CTRL_SQUARE | L);
    check(fabsf(w->translate[0] - was.translate[0] - 0.01f) < 1e-5f && fabsf(w->translate[1] - was.translate[1] - 0.01f) < 1e-5f &&
              fabsf(w->translate[2] - was.translate[2] - 0.1f) < 1e-5f,
          "square + right: X + 1 cm, triangle + up: Y + 1 cm, L + square + down: Z + 10 cm");
    press(PSP_CTRL_CROSS);
    check(motion_mode() == 4, "cross alone doesn't leave EDIT");
    press(PSP_CTRL_CIRCLE);
    motion_item(1);
    check(motion_mode() == 1 && !memcmp(&od->pose[9], w, sizeof *w), "circle does; ENTER: pose 10 is the work pose");
    for (int i = 0; i < 9; i++)
        padx(0, PSP_CTRL_LEFT, L);
    motion_item(4);
    float from = w->rotate[bone][0], to = od->pose[0].rotate[bone][0];
    for (int i = 0; i < 50; i++)
        hold(PSP_CTRL_RIGHT);
    check(motion_mode() == 5 && from != to && fabsf(w->rotate[bone][0] - (from + to) / 2) < 1e-5f, "MIX 50: halfway to pose 1");
    for (int i = 0; i < 60; i++)
        hold(PSP_CTRL_RIGHT);
    check(fabsf(w->rotate[bone][0] - to) < 1e-5f && fabsf(w->translate[1] - od->pose[0].translate[1]) < 1e-5f,
          "it stops at 100: pose 1");
    press(PSP_CTRL_CIRCLE);
    /* REVERSE against the same made here from the body's lines */
    OkeDataPose want = was = *w;
    for (int i = 0; i < 24; i++) {
        int c = od->b.center[i];
        if (c != -1)
            for (int j = 1; j < 3; j++)
                want.rotate[c][j] = -want.rotate[c][j];
    }
    int pairs = 0;
    for (int i = 0; i < 8; i++) {
        int a = od->b.symmetry[i][0], b = od->b.symmetry[i][1];
        if (a == -1 || b == -1)
            continue;
        pairs++;
        for (int j = 0; j < 3; j++) {
            float t = want.rotate[a][j], s = j ? -1.0f : 1.0f;
            want.rotate[a][j] = s * want.rotate[b][j];
            want.rotate[b][j] = s * t;
        }
    }
    motion_item(3);
    int same = 1, moved = 0;
    for (int b = 0; b < 32; b++)
        for (int j = 0; j < 3; j++) {
            same &= w->rotate[b][j] == want.rotate[b][j];
            moved |= w->rotate[b][j] != was.rotate[b][j];
        }
    check(same && moved && pairs > 0, "REVERSE: the CENTER bones and SYMMETRY pairs mirrored");
    /* B FLAG: a flagged bone keeps the script's pose */
    motion_item(5);
    hold(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    check(motion_mode() == 6 && w->flag[8] && !w->flag[0], "B FLAG: down to bone 8, circle flags it");
    OkeSkel kf;
    okeedit_skel(&kf);
    float q8[4];
    oke_skel_angles(od->pose[0].rotate[8], q8);
    check(!memcmp(kf.q[8], q8, sizeof q8), "a flagged bone is drawn as in pose 1");
    hold(PSP_CTRL_LEFT);
    hold(PSP_CTRL_UP);
    hold(PSP_CTRL_RIGHT);
    press(PSP_CTRL_CIRCLE);
    check(!w->flag[8], "left, up (stays inside), right, circle: not flagged");
    press(PSP_CTRL_CROSS);
    /* the command list */
    padx(PSP_CTRL_CIRCLE, 0, L);
    okeedit_motion(NULL, NULL, NULL, &cmd, &n);
    check(n == 1 && cmd == 0 && okeedit_command(0)[0] == 0 && okeedit_command(0)[1] == 4, "L + circle: pose 1 in the list, attribute NO");
    motion_item(9); /* FRONT */
    hold(PSP_CTRL_RIGHT);
    hold(PSP_CTRL_RIGHT);
    motion_item(8); /* WAIT at the end */
    okeedit_motion(NULL, NULL, NULL, &cmd, &n);
    check(n == 3 && cmd == 2 && okeedit_command(0)[0] == 0x200 && okeedit_command(1)[0] == 0 && okeedit_command(2)[0] == 0x208,
          "FRONT goes before the chosen place, WAIT at the end");
    padx(0, PSP_CTRL_RIGHT, PSP_CTRL_TRIANGLE);
    padx(0, PSP_CTRL_RIGHT, PSP_CTRL_TRIANGLE);
    padx(0, PSP_CTRL_LEFT, PSP_CTRL_TRIANGLE);
    padx(0, PSP_CTRL_LEFT, PSP_CTRL_SQUARE);
    padx(0, PSP_CTRL_RIGHT, PSP_CTRL_SQUARE);
    check(okeedit_command(2)[2] == 1 && okeedit_command(2)[3] == 1, "triangle / square + left / right: its two numbers, not below 0");
    motion_item(0x18);
    press(PSP_CTRL_RIGHT);
    check(motion_mode() == 2 && okeedit_command(2)[1] == 0, "ATTR: right from NO wraps to WEIGHT");
    press(PSP_CTRL_CROSS);
    /* S ENTER into an empty script, S LOAD, DELETE, S DEL */
    okeedit_motion(NULL, NULL, &script, NULL, NULL);
    while (od->script[script].n) {
        padx(0, PSP_CTRL_LEFT, L | R);
        okeedit_motion(NULL, NULL, &script, NULL, NULL);
    }
    motion_item(0x1B);
    check(od->script[script].n == 3 && !memcmp(od->script[script].cmd, okeedit_command(0), 3 * 4 * sizeof(int16_t)),
          "S ENTER: the script is the list");
    for (int i = 0; i < 3; i++)
        motion_item(0x19);
    okeedit_motion(NULL, NULL, NULL, &cmd, &n);
    check(n == 0 && cmd == 0, "DELETE three times: an empty list");
    motion_item(0x1B);
    check(od->script[script].n == 3, "S ENTER with an empty list keeps the script");
    motion_item(0x1C);
    okeedit_motion(NULL, NULL, NULL, NULL, &n);
    check(n == 3 && okeedit_command(2)[0] == 0x208, "S LOAD: the list is the script");
    /* a pose only this script uses goes with it; pose 1 stays */
    int spare = 511, qc = 0;
    while (od->pose[spare].n_bones)
        spare--;
    for (okeedit_motion(NULL, &pose, NULL, NULL, NULL); pose != spare; okeedit_motion(NULL, &pose, NULL, NULL, NULL))
        padx(0, PSP_CTRL_LEFT, L);
    motion_item(1);
    padx(PSP_CTRL_CIRCLE, 0, L);
    motion_item(0x1B);
    motion_item(0x1D);
    check(od->pose[spare].n_bones > 0 && okeedit_asking(&qc) && qc == 1, "S DEL asks, on No");
    press(PSP_CTRL_CIRCLE);
    press(0);
    check(od->script[script].n == 4 && motion_mode() == 1, "No: the script stays");
    motion_item(0x1D);
    press(PSP_CTRL_LEFT);
    press(PSP_CTRL_CIRCLE);
    press(0);
    check(od->script[script].n == 0 && od->pose[spare].n_bones == 0 && od->pose[0].n_bones > 0,
          "Yes: the script is empty, its own pose gone, pose 1 (used elsewhere) stays");
    motion_item(1);
    motion_item(6);
    press(PSP_CTRL_LEFT);
    press(PSP_CTRL_CIRCLE);
    check(od->pose[spare].n_bones > 0, "P DEL asks");
    press(0);
    check(od->pose[spare].n_bones == 0, "Yes: the pose is cleared");
    motion_item(0x1E);
    hold(PSP_CTRL_RIGHT);
    for (int i = 0; i < 12; i++)
        hold(PSP_CTRL_DOWN);
    padx(0, PSP_CTRL_UP, PSP_CTRL_CROSS);
    const float *m = okeedit_mark();
    check(motion_mode() == 9 && fabsf(m[0] - 1.1f) < 1e-5f && m[1] == 0.1f && fabsf(m[2] - 1.1f) < 1e-5f,
          "MARK: X 1.1, Y stops at 0.1, cross + up Z 1.1");
    press(PSP_CTRL_CIRCLE);
    press(PSP_CTRL_CROSS);
    check(okeedit_mode() == 1 && okeedit_cursor() == 1, "cross: MOTION ends, back to GLOBAL");
    for (int i = 0; i < 3; i++)
        press(PSP_CTRL_DOWN);
}

/* S PLAY's frames, 30 a second */
static void play(unsigned pressed, unsigned held, int frames)
{
    for (int i = 0; i < frames; i++) {
        DebugPad p = {i ? 0 : pressed, i ? 0 : pressed, 0, held, 0};
        debug_menu_step_pad(1.0f / 30.0f, &p);
    }
}

/* the script `to` (from 0) chosen in MOTION's menu and loaded into the command list */
static void play_load(int to)
{
    int script;
    for (okeedit_motion(NULL, NULL, &script, NULL, NULL); script != to; okeedit_motion(NULL, NULL, &script, NULL, NULL))
        padx(0, PSP_CTRL_RIGHT, PSP_CTRL_LTRIGGER | PSP_CTRL_RTRIGGER);
    motion_item(0x1C);
}

/* OKE EDIT's S PLAY (FUN_08badc20), in an editor just opened, with body 0 chosen in
 * LOAD. OT2's scripts: 1 the walk forward (four poses of 5 frames,
 * a 0x209 of 0 frames, pose 0 over 6), 0x23 an attack. */
static void play_tests(void)
{
    const unsigned L = PSP_CTRL_LTRIGGER;
    float at[4];
    int speed, loop, mode, cmd, planted;
    press(0);
    press(PSP_CTRL_CIRCLE);
    press(PSP_CTRL_CIRCLE);
    press(0);
    check(okeedit_body(NULL) == 0 && okeedit_mode() == 1, "OT2 loaded again for S PLAY");
    press(PSP_CTRL_UP);
    press(PSP_CTRL_UP);
    press(PSP_CTRL_CIRCLE);
    press(0);
    const OkeMotion *m = okeedit_play(at, &speed, &loop, &mode);
    check(speed == 1 && loop == 0 && mode == 0 && okeedit_interval() == 1, "S PLAY's speed 1, loop 0, PHYSICS");
    float tip[3];
    for (int i = 0; i < 20; i++)
        press(0);
    check(okeedit_trail(0, &planted, tip) == 20 && planted == 0, "a TIPTOE place leaves 20 white points");
    play_load(1);
    motion_item(0x1A);
    check(motion_mode() == 3 && okeedit_interval() == 2, "S PLAY: MOTION's mode 3, a frame every 2 vertical blanks");
    play(0, 0, 10);
    m = okeedit_play(at, NULL, NULL, NULL);
    OkeSkel k;
    okeedit_skel(&k);
    check(!m->airborne && at[0] == 0.0f && fabsf(at[2]) < 1e-4f && k.root[1] == okeedit_data()->pose[0].translate[1],
          "nothing plays yet: the OKE stands in pose 1 on the ground");
    /* LOOP 1: the four steps twice, then pose 0 */
    play(PSP_CTRL_UP, L, 1);
    okeedit_play(NULL, NULL, &loop, NULL);
    check(loop == 1, "L + up: LOOP 1");
    play(PSP_CTRL_CIRCLE, 0, 1);
    check(m->pc == 1 && m->pose == okeedit_data()->script[1].cmd[1][0], "circle plays the list: its first pose at once");
    int frames = 1, red = 0;
    for (; frames < 200 && m->pc < 10; frames++) {
        play(0, 0, 1);
        okeedit_motion(NULL, NULL, NULL, &cmd, NULL);
        check(cmd == (m->pc < 9 ? m->pc : 9), "the list's star follows the script");
        okeedit_trail(0, &planted, tip);
        red |= planted > 0;
        okeedit_trail(1, &planted, tip);
        red |= planted > 0 ? 2 : 0;
    }
    okeedit_play(at, NULL, NULL, NULL);
    printf("      walked %.3f, %.3f, %.3f in %d frames\n", at[0], at[1], at[2], frames - 1);
    check(frames - 1 == 46, "2 x 20 frames and pose 0's 6");
    check(at[2] > 3.0f && fabsf(at[0]) < at[2] * 0.2f && fabsf(at[1]) < 1.0f, "the OKE walked forward (+z), on the ground");
    check(red == 3, "both feet's points were red while planted");
    /* the same script by the battle's player */
    OkeMotion b;
    float bx = 0, by = 0, bh = 180.0f;
    oke_motion_reset(&b, oke_scripts_get(0));
    for (int i = 0; i < 10; i++)
        oke_motion_step(&b, 1.0f / 30.0f, &bx, &by, &bh);
    oke_motion_start(&b, 1);
    for (int i = 0; i < 40; i++)
        oke_motion_step(&b, 1.0f / 30.0f, &bx, &by, &bh);
    printf("      the battle's player: %.3f, %.3f in 40 frames\n", bx, by);
    check(fabsf(by - at[2]) < 0.15f * by, "as far as the battle's player, within 15%");
    /* square, and MOTION: the poses alone */
    play(PSP_CTRL_SQUARE, 0, 1);
    okeedit_play(at, NULL, NULL, NULL);
    check(at[0] == 0.0f && at[1] == 0.0f && at[2] == 0.0f && at[3] == 180.0f, "square: back at the origin");
    play(PSP_CTRL_TRIANGLE, L, 1);
    play(PSP_CTRL_CIRCLE, 0, 1);
    int pose = m->pose;
    play(0, 0, 12);
    okeedit_play(at, NULL, NULL, &mode);
    check(mode == 1 && m->pose != pose && at[2] == 0.0f, "L + triangle: MODE MOTION plays the poses on the spot");
    play(PSP_CTRL_TRIANGLE, L, 1);
    /* the speed: 2 frames a step, then 0 with L + circle a step */
    play(PSP_CTRL_CIRCLE, 0, 1);
    play(PSP_CTRL_RIGHT, L, 1);
    int moved = 0;
    for (int i = 0; i < 12; i++) {
        float was = m->blend_left;
        play(0, 0, 1);
        moved += m->blend_left != was;
    }
    okeedit_play(NULL, &speed, NULL, NULL);
    check(speed == 2 && moved == 6, "L + right: the OKE moves every second frame");
    play(PSP_CTRL_LEFT, L, 1);
    play(PSP_CTRL_LEFT, L, 1);
    play(0, 0, 1);
    float was = m->blend_left;
    play(0, 0, 5);
    okeedit_play(NULL, &speed, NULL, NULL);
    check(speed == 0 && m->blend_left == was, "speed 0: it stands still");
    play(PSP_CTRL_CIRCLE, L, 1);
    play(0, 0, 3);
    check(fabsf(was - m->blend_left - 1.0f / 30.0f) < 1e-5f, "L + circle: one step");
    play(PSP_CTRL_LEFT, L, 1);
    okeedit_play(NULL, &speed, NULL, NULL);
    check(speed == 0, "the speed stops at 0");
    play(PSP_CTRL_RIGHT, L, 1);
    /* turning */
    play(PSP_CTRL_SQUARE, 0, 1);
    play(PSP_CTRL_LEFT, PSP_CTRL_LEFT, 15);
    okeedit_play(at, NULL, NULL, NULL);
    printf("      turned to %.2f\n", at[3]);
    check(at[3] < 175.0f && at[3] > 0.0f, "left held turns the OKE left (counter-clockwise from above)");
    /* the attack */
    play(PSP_CTRL_CROSS, 0, 1);
    okeedit_play(at, NULL, NULL, NULL);
    check(motion_mode() == 1 && okeedit_interval() == 1 && at[3] == 180.0f, "cross: back at the origin and to the menu, 60 frames a second");
    press(0);
    okeedit_skel(&k);
    check(k.root[1] == okeedit_work()->translate[1], "the menu shows the work pose again");
    play_load(0x23);
    motion_item(0x1A);
    play(PSP_CTRL_CIRCLE, 0, 1);
    int swung = 0;
    for (int i = 0; i < 70; i++) {
        play(0, 0, 1);
        swung += okeedit_swing(0);
    }
    printf("      the attack's area showed %d frames\n", swung);
    check(swung == 10, "the attack's two 0x20a of 5 frames show its area 10 frames");
    play(PSP_CTRL_CROSS, 0, 1);
    press(PSP_CTRL_CROSS);
    check(okeedit_mode() == 1, "MOTION ends");
}

/* OKE EDIT's MOTION_TEST (FUN_08bb3384), after play_tests: OT2 on the GLOBAL menu with
 * the cursor on MOTION. Its scripts: 1 the walk, 0x23 an attack, 0x2a a shot with its aim
 * script 0x2f (these two on the weapon layer). */
static void mtest_tests(void)
{
    int row, no[5];
    float at[4], eye[3];
    for (int i = 0; i < 3; i++)
        press(PSP_CTRL_UP);
    press(PSP_CTRL_CIRCLE);
    press(0);

    bool on = okeedit_mtest(&row, no, eye);
    check(okeedit_mode() == 13 && !on && row == 0 && !no[0] && !no[4] && okeedit_interval() == 2,
          "MOTION_TEST opens on BASE, five times script 1, 30 frames a second");
    press(PSP_CTRL_UP);
    press(PSP_CTRL_LEFT);
    okeedit_mtest(&row, no, eye);
    check(row == 0 && no[0] == 255, "up stops at the first row; left from script 1 gives 256");
    press(PSP_CTRL_RIGHT);
    press(PSP_CTRL_RIGHT); /* BASE: the walk */
    press(PSP_CTRL_DOWN);
    for (int i = 0; i < 0x2a; i++)
        press(PSP_CTRL_RIGHT);
    press(PSP_CTRL_DOWN);
    for (int i = 0; i < 0x23; i++)
        press(PSP_CTRL_RIGHT);
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_LEFT); /* 3rd: 256, which OT2 doesn't have */
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_DOWN);
    okeedit_mtest(&row, no, eye);
    check(row == 4 && no[0] == 1 && no[1] == 0x2a && no[2] == 0x23 && no[3] == 255 && no[4] == 0,
          "the numbers as set; down stops at the last row");
    const OkeMotion *m = okeedit_play(at, NULL, NULL, NULL);
    play(PSP_CTRL_UP, 0, 1);
    check(m->wscript == -1 && okeedit_mode() == 13, "nothing plays before circle");
    play(0, 0, 10);
    play(PSP_CTRL_CIRCLE, 0, 1);
    on = okeedit_mtest(&row, no, eye);
    check(on && m->script == 1 && m->loop_count == 10, "circle starts BASE, its loop 10 times");
    play(0, 0, 40);
    okeedit_play(at, NULL, NULL, NULL);
    okeedit_mtest(&row, no, eye);
    check(at[2] > 3.0f && eye[0] == at[0] && eye[2] == at[2], "the OKE walks and the camera follows it");
    /* the same by the battle's player */
    OkeMotion b;
    float bx = 0, by = 0, bh = 180.0f;
    oke_motion_reset(&b, oke_scripts_get(0));
    for (int i = 0; i < 10; i++)
        oke_motion_step(&b, 1.0f / 30.0f, &bx, &by, &bh);
    oke_motion_start(&b, 1);
    b.loop_count = 10;
    for (int i = 0; i < 40; i++)
        oke_motion_step(&b, 1.0f / 30.0f, &bx, &by, &bh);
    printf("      MOTION_TEST walked %.3f, the battle's player %.3f in 40 frames\n", at[2], by);
    check(fabsf(by - at[2]) < 0.05f * by, "as far as the battle's player, within 5%");
    /* the shot over the walk */
    play(PSP_CTRL_UP, 0, 1);
    check(m->wscript == 0x2a && m->script == 1, "up: the 1st script on the weapon layer, the walk goes on");
    play(0, 0, 1);
    check(m->wlayer, "OVERRIDE 1");
    int n = 0;
    for (; n < 200 && m->wscript == 0x2a; n++)
        play(0, 0, 1);
    printf("      the shot handed over to 0x%x after %d frames\n", m->wscript, n);
    check(m->wscript == 0x2f && m->script == 1, "the shot hands over to its aim script");
    play(PSP_CTRL_LTRIGGER, PSP_CTRL_LTRIGGER, 1);
    check(!m->wlayer && m->script == 1, "L: OVERRIDE 0");
    play(PSP_CTRL_DOWN, 0, 1);
    check(m->script == 1, "a script the OKE doesn't have changes nothing");
    /* the attack takes the whole body */
    play(PSP_CTRL_UP, 0, 3);
    check(m->wscript == 0x2a && m->wlayer, "the shot again");
    play(PSP_CTRL_RIGHT, 0, 1);
    check(m->script == 0x23 && m->wscript == -1 && !m->wlayer, "right: the attack ends the walk and the weapon layer");
    int swung = 0;
    for (n = 0; n < 200 && m->script == 0x23; n++) {
        play(0, 0, 1);
        swung += okeedit_swing(0);
    }
    check(m->script == 0 && swung == 10, "its area shows 10 frames, then the idle script");
    play(PSP_CTRL_SQUARE, 0, 1);
    okeedit_play(at, NULL, NULL, NULL);
    on = okeedit_mtest(&row, no, eye);
    check(!on && at[0] == 0.0f && at[1] == 0.0f && at[2] == 0.0f, "square: stopped, back at the origin");
    play(0, 0, 5);
    okeedit_play(at, NULL, NULL, NULL);
    check(at[2] == 0.0f && at[1] == 0.0f, "it stays there");
    play(PSP_CTRL_CROSS, 0, 1);
    check(okeedit_mode() == 1 && okeedit_interval() == 1, "cross: back to GLOBAL, 60 frames a second");
    /* S PLAY afterwards is as before */
    for (int i = 0; i < 3; i++)
        press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    press(0);
    play_load(1);
    motion_item(0x1A);
    play(PSP_CTRL_CIRCLE, 0, 1);
    play(0, 0, 20);
    okeedit_play(at, NULL, NULL, NULL);
    check(at[2] > 1.0f && m->script == 0 && m->wscript == -1, "S PLAY still plays its list");
    play(PSP_CTRL_CROSS, 0, 1);
    press(PSP_CTRL_CROSS);
}

/* BGM, SE and VOICE TEST, from SOUND TEST's list with the cursor on BGM TEST */
static void sound_tests(void)
{
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_in_sound() && debug_sound_count() == 0x36 && debug_sound_id() == 1,
          "BGM TEST: 0x36 rows, the cursor on id 1");
    hold(PSP_CTRL_UP);
    check(debug_sound_id() == 1, "a held up at the top stays");
    press(PSP_CTRL_UP);
    check(debug_sound_top() == 0x36 - 20 && debug_sound_row() == 19 && debug_sound_id() == 0x36,
          "a first up at the top wraps to the last id");
    press(PSP_CTRL_DOWN);
    check(debug_sound_id() == 1, "a first down at the bottom wraps to id 1");
    press(PSP_CTRL_RTRIGGER);
    check(debug_sound_top() == 20 && debug_sound_id() == 21, "R: 20 rows on");
    press(PSP_CTRL_RTRIGGER);
    check(debug_sound_top() == 0x36 - 20 && debug_sound_row() == 19, "R past the end: the last page, last row");
    press(PSP_CTRL_LTRIGGER);
    press(PSP_CTRL_LTRIGGER);
    check(debug_sound_top() == 0 && debug_sound_row() == 0, "L to the start: first row");

    sound_set_category_volume(SOUND_CAT_MUSIC, 0.5f);
    float before = debug_sound_volume();
    hold(PSP_CTRL_RIGHT);
    check(debug_sound_volume() > before + 0.009f && debug_sound_volume() < before + 0.011f, "right: +0.01");
    sound_set_category_volume(SOUND_CAT_MUSIC, 1.0f);
    hold(PSP_CTRL_RIGHT);
    check(debug_sound_volume() == 1.0f, "a held right at 1 stays");
    press(PSP_CTRL_RIGHT);
    check(debug_sound_volume() == 0.0f, "a first right at 1 wraps to 0");
    press(PSP_CTRL_LEFT);
    check(debug_sound_volume() == 1.0f, "a first left at 0 wraps to 1");
    sound_set_category_volume(SOUND_CAT_MUSIC, 0.3f);
    press(PSP_CTRL_CROSS);
    check(!debug_menu_in_sound() && sound_category_volume(SOUND_CAT_MUSIC) == 1.0f,
          "cross: back to the list, the volume as it was on open");
    check(debug_menu_depth() == 2 && debug_menu_cursor() == 0, "on BGM TEST again");

    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_in_sound() && debug_sound_count() == 0xF2 && debug_sound_id() == 1, "SE TEST: 0xF2 rows");
    hold(0);
    if (verbose)
        printf("      %s\n      %s\n", debug_sound_line(0), debug_sound_line(1));
    check(strstr(debug_sound_line(0), "100") != NULL, "SE: the volume line reads 100");
    press(PSP_CTRL_CROSS);

    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_in_sound() && debug_sound_count() == 0x1D && debug_sound_id() == 0,
          "VOICE TEST: 0x1D files, from id 0");
    hold(0);
    if (verbose)
        for (int i = 1; i < 4; i++)
            printf("      %s\n", debug_sound_line(i));
    check(strstr(debug_sound_line(2), "voice/") != NULL, "VOICE: row 0 names a voice file");
    check(strstr(debug_sound_line(21), "19") != NULL, "VOICE: the last row on screen is id 19");
    press(PSP_CTRL_CROSS);
    check(!debug_menu_in_sound(), "VOICE: cross ends it");
}

/* ---- LAND > STAGE GENERATE (FUN_08ae704c) ---- */

static float sg_f(int off)
{
    float f;
    memcpy(&f, stagegen_params(NULL, NULL) + off, 4);
    return f;
}
/* STAGE OBJECT EDIT (FUN_08af154c), from LAND's list on its first item and back there */
static bool soe_is(int mode, int cursor)
{
    int c, m = stageobj_mode(&c);
    if (m == mode && c == cursor)
        return true;
    printf("      window %d row %d, not %d row %d\n", m, c, mode, cursor);
    return false;
}
static bool near_to(float a, float b) { return fabsf(a - b) < 1e-4f; }
static void soe_row(int row)
{
    int c;
    for (stageobj_mode(&c); c != row; stageobj_mode(&c))
        hold(c < row ? PSP_CTRL_DOWN : PSP_CTRL_UP);
}
/* from the file menu's Load row: the stage list's row, the model, Yes */
static void soe_load(int stage_row, int model)
{
    press(PSP_CTRL_CIRCLE);
    soe_row(stage_row);
    press(PSP_CTRL_CIRCLE);
    soe_row(model);
    press(PSP_CTRL_CIRCLE);
    press(PSP_CTRL_LEFT);
    press(PSP_CTRL_CIRCLE);
}
static uint8_t *disc_file(const char *name, size_t *n)
{
    int32_t size = fileio_file_size(name);
    uint8_t *d = size > 0 ? SDL_malloc((size_t)size) : NULL;
    if (d && fileio_read_file(name, d, size) != size) {
        SDL_free(d);
        d = NULL;
    }
    *n = d ? (size_t)size : 0;
    return d;
}
/* a saved box file against the disc's, without the 12 unused bytes of each box */
static bool soe_same(const char *dir, const char *name)
{
    char path[400];
    size_t a = 0, b = 0;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    uint8_t *mine = SDL_LoadFile(path, &a), *disc = disc_file(name, &b);
    bool same = mine && disc && a == b && a >= 0x50;
    for (size_t at = 0x40; same && at + 0x30 <= a; at += 0x30) {
        memset(mine + at + 0x24, 0, 12);
        memset(disc + at + 0x24, 0, 12);
    }
    same = same && !memcmp(mine, disc, a);
    SDL_free(mine);
    SDL_free(disc);
    SDL_RemovePath(path);
    return same;
}

static void stage_object_tests(void)
{
    const unsigned L = PSP_CTRL_LTRIGGER, T = PSP_CTRL_TRIANGLE;
    int n, sel, type, model;
    float at[3], turn[2], dist;
    press(PSP_CTRL_CIRCLE);
    check(stageobj_is_open(), "STAGE OBJECT EDIT opens");
    press(0);
    check(stageobj_mode(NULL) == SOE_EDIT && stageobj_loaded(&model) == -1 && model == -1 && stageobj_state(&n, &sel, NULL) == -1,
          "on the editing view, nothing loaded");
    press(PSP_CTRL_SQUARE);
    check(stageobj_mode(NULL) == SOE_EDIT, "square does nothing without a stage object");

    /* the camera */
    stageobj_camera(at, turn, &dist);
    check(at[1] == 5.0f && near_to(turn[0], -0.2617994f) && near_to(turn[1], 0.3926991f) && dist == 36.0f, "the camera's first place");
    press(PSP_CTRL_CROSS);
    check(soe_is(SOE_SYSTEM, 0), "cross: the system menu");
    hold(PSP_CTRL_UP);
    check(soe_is(SOE_SYSTEM, 0), "a held up stops at the first row");
    { /* a fresh press wraps: the pad's trigger */
        DebugPad p = {PSP_CTRL_UP, PSP_CTRL_UP, PSP_CTRL_UP, PSP_CTRL_UP, 0};
        debug_menu_step_pad(1.0f / 60.0f, &p);
        check(soe_is(SOE_SYSTEM, 3), "a fresh up goes to the last");
    }
    soe_row(0);
    press(PSP_CTRL_CIRCLE);
    check(stageobj_mode(NULL) == SOE_CAMERA, "Camera");
    for (int i = 0; i < 60; i++)
        padx(0, 0, PSP_CTRL_UP | PSP_CTRL_LEFT);
    stageobj_camera(at, turn, &dist);
    check(fabsf(at[1] - 13.0f) < 1e-3f && fabsf(dist - 28.0f) < 1e-3f, "a second of up and left: 8 higher, 8 nearer");
    for (int i = 0; i < 300; i++)
        padx(0, 0, PSP_CTRL_LEFT);
    stageobj_camera(at, turn, &dist);
    check(dist == 2.0f, "never nearer than 2");
    debug_menu_set_stick(0xFF, 0xFF);
    for (int i = 0; i < 200; i++)
        press(0);
    debug_menu_set_stick(0x80, 0x80);
    stageobj_camera(at, turn, &dist);
    check(near_to(turn[0], 1.5707964f) && turn[1] >= -3.1415928f && turn[1] <= 3.1415928f, "the stick turns it, up to straight down or up");
    press(PSP_CTRL_CROSS);
    check(soe_is(SOE_SYSTEM, 0), "cross: back on the system menu");

    /* what is shown: circle sets a part from its mark, triangle changes the mark */
    soe_row(2);
    press(PSP_CTRL_CIRCLE);
    check(soe_is(SOE_SHOW, 0) && stageobj_shown(0) && stageobj_shown(1) && stageobj_shown(2) && stageobj_shown(3), "Show: all four parts on");
    press(PSP_CTRL_CIRCLE);
    check(!stageobj_shown(0) && stageobj_shown(1), "circle hides the plane");
    press(PSP_CTRL_CIRCLE);
    check(!stageobj_shown(0), "circle again: still hidden, the mark didn't change (the game's own way)");
    press(PSP_CTRL_TRIANGLE);
    press(PSP_CTRL_CIRCLE);
    check(stageobj_shown(0), "triangle, then circle: shown");
    press(PSP_CTRL_CROSS);

    /* the save question without anything to save */
    soe_row(1);
    press(PSP_CTRL_CIRCLE);
    soe_row(1);
    press(PSP_CTRL_CIRCLE);
    check(soe_is(SOE_SAVE, 1), "Save asks, on No");
    press(PSP_CTRL_CIRCLE);
    check(soe_is(SOE_SAVE, 1), "circle on No does nothing (the game's own way)");
    press(PSP_CTRL_LEFT);
    press(PSP_CTRL_CIRCLE);
    check(soe_is(SOE_SAVE, 0), "Yes with nothing loaded: it stays");
    press(PSP_CTRL_CROSS);
    check(soe_is(SOE_FILE, 1), "cross: the file menu");
    soe_row(0);

    if (!have_disc) {
        printf("note  STAGE OBJECT EDIT's files not checked (no disc)\n");
    } else {
        char dir[256], path[400];
        snprintf(dir, sizeof dir, "stageobj-test-%d", (int)(SDL_GetTicksNS() % 1000000));
        stageobj_set_write_dir(dir);

        /* every stage and model */
        int loaded = 0, missing = 0, wrong = 0, broken = 0;
        press(PSP_CTRL_CIRCLE);
        for (int r = 0; r < 21; r++) {
            soe_row(r);
            press(PSP_CTRL_CIRCLE);
            int models = stageobj_mode(NULL) == SOE_BUILD ? 10 : 6;
            for (int m = 0; m < models; m++) {
                soe_row(m);
                press(PSP_CTRL_CIRCLE);
                press(PSP_CTRL_LEFT);
                press(PSP_CTRL_CIRCLE);
                if (stageobj_mode(NULL) != SOE_FILE) {
                    missing++;
                    continue;
                }
                loaded++;
                int s = stageobj_loaded(&model);
                broken += stageobj_state(&n, &sel, &type) != 0;
                wrong += model != m || n > 3 || sel != (n ? 0 : -1) || type < 0 || type > 1;
                for (int i = 0; i < n; i++) {
                    const StageObjBox *b = stageobj_box(i);
                    wrong += !(b->size[0] > 0 && b->size[1] > 0 && b->size[2] > 0 && b->yaw == 0.0f);
                }
                press(PSP_CTRL_CIRCLE);
                press(PSP_CTRL_CIRCLE); /* the list opens on the stage and the model again */
                int c;
                stageobj_mode(&c);
                wrong += c != m || s < 0;
            }
            press(PSP_CTRL_CROSS);
        }
        printf("      %d models loaded, %d not on the disc\n", loaded, missing);
        check(loaded > 100 && wrong == 0 && broken == 0, "every stage's models load whole, with their boxes");
        press(PSP_CTRL_CROSS);
        check(soe_is(SOE_FILE, 0), "back on the file menu");

        /* saved as they are, the files are the disc's */
        soe_load(2, 0);
        check(soe_is(SOE_FILE, 0) && stageobj_loaded(&model) == 2 && model == 0 && stageobj_state(&n, &sel, &type) == 0 && n == 1 && sel == 0,
              "stage 2's first model: one box, selected; back on the file menu");
        soe_row(1);
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_LEFT);
        press(PSP_CTRL_CIRCLE);
        check(soe_is(SOE_FILE, 1), "Save, Yes: back on the file menu");
        check(soe_same(dir, "land/map02/map02_build00_n.bbx") && soe_same(dir, "land/map02/map02_build00_d.bbx"),
              "both files are the disc's, byte for byte (but for the unused ones)");

        /* editing */
        press(PSP_CTRL_CROSS);
        press(PSP_CTRL_CROSS);
        check(stageobj_mode(NULL) == SOE_EDIT, "cross twice: the editing view");
        StageObjBox was = *stageobj_box(0);
        const StageObjBox *b = stageobj_box(0);
        hold(PSP_CTRL_RIGHT);
        hold(PSP_CTRL_UP);
        check(near_to(b->c[0], was.c[0] + 0.05f) && near_to(b->c[2], was.c[2] - 0.05f), "right and up move the box 5 cm in x and -z");
        padx(0, PSP_CTRL_UP, T);
        padx(0, PSP_CTRL_LEFT, T);
        check(near_to(b->c[1], was.c[1] + 0.05f) && near_to(b->yaw, -2 * 0.017453292f), "with triangle: 5 cm up, 2 degrees round");
        padx(0, PSP_CTRL_RIGHT, L);
        padx(0, PSP_CTRL_DOWN, L);
        padx(0, PSP_CTRL_UP, L | T);
        check(near_to(b->size[0], was.size[0] + 0.05f) && near_to(b->size[2], was.size[2] - 0.05f) && near_to(b->size[1], was.size[1] + 0.05f),
              "with L the width and the depth, with L and triangle the height");
        for (int i = 0; i < 1000; i++)
            padx(0, PSP_CTRL_DOWN, L | T);
        check(b->size[1] == 0.0f, "a size stops at 0");

        /* add, choose, delete */
        press(PSP_CTRL_SQUARE);
        check(soe_is(SOE_EDIT_MENU, 0), "square: the edit menu");
        press(PSP_CTRL_CIRCLE);
        check(stageobj_mode(NULL) == SOE_EDIT_MENU, "no other state for a model without a broken form");
        soe_row(2);
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_CIRCLE);
        stageobj_state(&n, &sel, NULL);
        b = stageobj_box(0);
        check(stageobj_mode(NULL) == SOE_EDIT && n == 2 && sel == 0 && b->size[0] == 4.0f && b->size[1] == 4.0f && b->c[1] == 0.0f &&
                  stageobj_box(1)->size[1] == 0.0f,
              "Add, default size: a 4 m box before the selected one, and selected");
        press(PSP_CTRL_RTRIGGER);
        stageobj_state(&n, &sel, NULL);
        check(sel == 1, "R: the next box");
        press(PSP_CTRL_RTRIGGER);
        stageobj_state(&n, &sel, NULL);
        check(sel == 0, "and round to the first");
        for (int i = 0; i < 20; i++) {
            press(PSP_CTRL_SQUARE);
            soe_row(2);
            press(PSP_CTRL_CIRCLE);
            soe_row(1);
            press(PSP_CTRL_CIRCLE);
        }
        stageobj_state(&n, &sel, NULL);
        b = stageobj_box(0);
        check(n == 16 && near_to(fmodf(b->size[1] * 100 + 0.01f, 5.0f), 0.01f) && b->size[1] > 10.0f, "Add, model size: up to 16 boxes");
        for (int i = 0; i < 15; i++) {
            press(PSP_CTRL_SQUARE);
            soe_row(3);
            press(PSP_CTRL_CIRCLE);
        }
        stageobj_state(&n, &sel, NULL);
        check(n == 1 && sel == 0 && stageobj_box(0)->size[1] == 0.0f, "Delete takes the selected one; the last is the oldest");
        press(PSP_CTRL_SQUARE);
        soe_row(3);
        press(PSP_CTRL_CIRCLE);
        stageobj_state(&n, &sel, NULL);
        check(n == 0 && sel == -1 && stageobj_mode(NULL) == SOE_EDIT, "none left");
        press(PSP_CTRL_RTRIGGER);
        press(PSP_CTRL_SQUARE);
        soe_row(2);
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_CIRCLE);
        stageobj_state(&n, &sel, NULL);
        check(n == 1 && sel == 0, "a first box again");

        /* the destroy type, then save the change and load it back */
        stageobj_state(NULL, NULL, &type);
        press(PSP_CTRL_SQUARE);
        soe_row(1);
        press(PSP_CTRL_CIRCLE);
        check(soe_is(SOE_TYPE, type), "the destroy type, on the file's own");
        soe_row(1 - type);
        press(PSP_CTRL_CIRCLE);
        int type2;
        stageobj_state(NULL, NULL, &type2);
        check(type2 == 1 - type && stageobj_mode(NULL) == SOE_TYPE, "circle sets the other one");
        press(PSP_CTRL_CROSS);
        press(PSP_CTRL_CROSS);
        hold(PSP_CTRL_RIGHT);
        press(PSP_CTRL_CROSS);
        soe_row(1);
        press(PSP_CTRL_CIRCLE);
        soe_row(1);
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_LEFT);
        press(PSP_CTRL_CIRCLE);
        soe_row(0);
        soe_load(0, 0);
        soe_load(2, 0);
        stageobj_state(&n, &sel, &type);
        b = stageobj_box(0);
        check(n == 1 && type == type2 && near_to(b->c[0], 0.05f) && b->size[0] == 4.0f, "the saved file is loaded in place of the disc's");
        const char *k_mine[2] = {"land/map02/map02_build00_n.bbx", "land/map02/map02_build00_d.bbx"};
        for (int i = 0; i < 2; i++) {
            snprintf(path, sizeof path, "%s/%s", dir, k_mine[i]);
            SDL_RemovePath(path);
        }

        /* a model with a broken form: its three states */
        bool found = false;
        for (int m = 0; m < 7 && !found; m++) {
            soe_load(4, m);
            if (stageobj_mode(NULL) != SOE_FILE) { /* no such model */
                while (stageobj_mode(NULL) != SOE_FILE)
                    press(PSP_CTRL_CROSS);
                continue;
            }
            press(PSP_CTRL_CROSS);
            press(PSP_CTRL_CROSS);
            press(PSP_CTRL_SQUARE);
            press(PSP_CTRL_CIRCLE);
            found = stageobj_mode(NULL) == SOE_STATE;
            if (!found) {
                press(PSP_CTRL_CROSS);
                press(PSP_CTRL_CROSS);
                soe_row(1);
                press(PSP_CTRL_CIRCLE);
            }
        }
        check(found && soe_is(SOE_STATE, 0), "stage 4 has a model with a broken form");
        if (found) {
            hold(PSP_CTRL_DOWN);
            press(PSP_CTRL_CIRCLE);
            check(stageobj_state(NULL, NULL, NULL) == 1, "Broken");
            hold(PSP_CTRL_DOWN);
            press(PSP_CTRL_CIRCLE);
            check(stageobj_state(&n, &sel, NULL) == 2 && n == 0 && sel == -1, "Gone: no boxes");
            press(PSP_CTRL_CROSS);
            press(PSP_CTRL_CIRCLE);
            check(soe_is(SOE_STATE, 2), "the list opens on the state");
            press(PSP_CTRL_CROSS);
        }
        press(PSP_CTRL_CROSS);

        /* a piece of rubble has one file only */
        press(PSP_CTRL_CROSS);
        soe_row(1);
        press(PSP_CTRL_CIRCLE);
        soe_load(2, 7);
        check(stageobj_box(0)->c[0] == 0.0f && near_to(stageobj_box(0)->c[1], -0.05f),
              "a load rounds a centre below 0 one step up: -5 and -10 cm become 0 and -5 (the game's own way)");
        soe_load(0, 3);
        stageobj_loaded(&model);
        soe_row(1);
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_LEFT);
        press(PSP_CTRL_CIRCLE);
        SDL_PathInfo info;
        snprintf(path, sizeof path, "%s/land/map00/map00_piece_s_d.bbx", dir);
        check(model == 3 && soe_same(dir, "land/map00/map00_piece_s_n.bbx") && !SDL_GetPathInfo(path, &info), "a piece saves one file, the disc's");
        stageobj_set_write_dir(NULL);
        for (int i = 0; i < 3; i += 2) {
            snprintf(path, sizeof path, "%s/land/map%02d", dir, i);
            SDL_RemovePath(path);
        }
        snprintf(path, sizeof path, "%s/land", dir);
        SDL_RemovePath(path);
        SDL_RemovePath(dir);
        check(!SDL_GetPathInfo(dir, &info), "nothing else was written");
    }

    press(PSP_CTRL_CROSS);
    soe_row(3);
    press(PSP_CTRL_CIRCLE);
    check(soe_is(SOE_FINISH, 1), "Finish asks, on No");
    press(PSP_CTRL_CIRCLE);
    check(soe_is(SOE_SYSTEM, 3), "No: the system menu");
    press(PSP_CTRL_CIRCLE);
    press(PSP_CTRL_LEFT);
    press(PSP_CTRL_CIRCLE);
    check(stageobj_is_open(), "Yes: two more frames");
    press(0);
    press(0);
    press(0);
    check(!stageobj_is_open() && debug_menu_depth() == 2 && debug_menu_cursor() == 0, "and back on LAND's list");
}

static uint32_t sg_w(int off)
{
    uint32_t w;
    memcpy(&w, stagegen_params(NULL, NULL) + off, 4);
    return w;
}
static int sg_b(int off) { return stagegen_params(NULL, NULL)[off]; }
static bool sg_has(const char *text)
{
    for (int i = 0; stagegen_line(i, NULL, NULL, NULL); i++)
        if (!strcmp(stagegen_line(i, NULL, NULL, NULL), text))
            return true;
    return false;
}
static uint32_t sg_color(const char *start)
{
    uint32_t c = 0;
    for (int i = 0; stagegen_line(i, NULL, NULL, &c); i++)
        if (!strncmp(stagegen_line(i, NULL, NULL, NULL), start, strlen(start)))
            return c;
    return 1;
}
/* from the list: page `page`, on its row `at` */
static void sg_page(int page, int at)
{
    int c;
    for (stagegen_mode(NULL, &c); c != page; stagegen_mode(NULL, &c))
        hold(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    while (at-- > 0)
        hold(PSP_CTRL_DOWN);
}
static void sg_stage(int stage)
{
    sg_page(0, 1);
    while ((int)sg_w(8) != stage)
        press(PSP_CTRL_RIGHT);
}

/* a change of one byte or word by left / right, alone and with square held */
static void sg_step(unsigned dir, bool big) { padx(0, dir, big ? PSP_CTRL_SQUARE : 0); }

static void stage_generate_tests(void)
{
    const unsigned Lft = PSP_CTRL_LEFT, Rgt = PSP_CTRL_RIGHT;
    int page, cur, idx, count;
    game_rng_seed(game_rng_system(), 1234);
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    check(stagegen_is_open() && stagegen_mode(NULL, NULL) == 0, "STAGE GENERATE opens (mode 0)");
    press(0);
    press(0);
    stagegen_params(&idx, &count);
    check(stagegen_mode(&page, &cur) == 1 && page == -1 && cur == 0 && idx == 0 && count == 1, "then its menu, one set of values");
    int x, y;
    check(sg_has("     Generate Parameter Select      (00 / 01)") && sg_has("> Generate Execute") && stagegen_line(16, &x, &y, NULL) &&
              x == 8 && y == 0x88 && !stagegen_line(17, NULL, NULL, NULL),
          "the header and 16 pages, 8 apart");
    if (!stagegen_line(0, NULL, NULL, NULL) || verbose)
        for (int i = 0; stagegen_line(i, NULL, NULL, NULL); i++)
            printf("      [%s]\n", stagegen_line(i, NULL, NULL, NULL));
    check(!memcmp(stagegen_params(NULL, NULL), "CHLG", 4) && sg_w(8) == 0 && sg_w(0x0C) == 0x38 && sg_w(0x10) == 0x100 &&
              sg_w(0x14) == 0x40 && sg_f(0x54) == 102.0f && sg_f(0x60) == 1.0f && sg_b(0x5F) == 0 && sg_b(0xB0) == 1,
          "stage 0's first values");
    hold(PSP_CTRL_UP);
    stagegen_mode(NULL, &cur);
    check(cur == 15, "up wraps to the 16th page");
    hold(PSP_CTRL_DOWN);

    /* page 0: the stage, reset */
    sg_page(0, 1);
    press(0);
    check(stagegen_mode(&page, &cur) == 1 && page == 0 && cur == 1, "Generate Execute's page, on Stage");
    press(Lft);
    check(sg_w(8) == 11, "Stage left from 0 is 11 (the game's own wrap)");
    for (int i = 0; i < 14; i++)
        press(Rgt);
    check(sg_w(8) == 0, "and right past 24 is 0");
    press(Rgt);
    press(Rgt);
    hold(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    check(sg_w(8) == 2 && sg_w(0x40) == 0x400 && sg_f(0x60) == 0.2f && sg_b(0x5F) == 1 && sg_b(0xB0) == 0x22 && sg_b(0xB1) == 4,
          "Reset Parameter on stage 2: the built maps' values");
    press(PSP_CTRL_CROSS);
    check(stagegen_mode(&page, &cur) == 1 && page == -1 && cur == 0, "cross: the list, on the page's name");

    /* the pages' numbers */
    sg_page(1, 0);
    sg_step(Rgt, true);
    sg_step(Lft, false);
    check(sg_w(0x40) == 0x400 + 99, "Set Base: the seed by 1, or 100 with square");
    press(PSP_CTRL_CIRCLE);
    check(sg_w(0x40) != 0x400 + 99, "circle: a random seed");
    hold(PSP_CTRL_DOWN);
    for (int i = 0; i < 11; i++)
        sg_step(Rgt, true);
    check(sg_f(0x54) == 204.0f, "the height stops at 204");
    for (int i = 0; i < 21; i++)
        sg_step(Lft, true);
    check(sg_f(0x54) == 1.0f, "and at 1");
    hold(PSP_CTRL_DOWN);
    sg_step(Lft, false);
    check(sg_b(0x5E) == 0x3F, "Coerce Connect by 1");
    hold(PSP_CTRL_DOWN);
    press(Rgt);
    check(sg_b(0x5F) == 0 && sg_has("> Set Base"), "Stage Form: ARTIFACT to NATURE");
    press(PSP_CTRL_CROSS);

    sg_page(2, 0);
    sg_step(Lft, true);
    check(sg_f(0x60) == 0.2f, "Midpoint: the coefficient stops at 0.2");
    for (int i = 0; i < 20; i++)
        sg_step(Rgt, true);
    check(sg_f(0x60) == 2.0f, "and at 2");
    hold(PSP_CTRL_DOWN);
    hold(PSP_CTRL_DOWN);
    sg_step(Rgt, false);
    check(sg_b(0x65) == 0x80, "a corner is locked while the corners are random");
    hold(PSP_CTRL_UP);
    press(Lft);
    hold(PSP_CTRL_DOWN);
    sg_step(Rgt, true);
    check(sg_b(0x64) == 0 && sg_b(0x65) == 0x8A, "and moves once they aren't");
    for (int i = 0; i < 4; i++)
        hold(PSP_CTRL_DOWN);
    for (int i = 0; i < 20; i++)
        sg_step(Lft, false);
    check((int8_t)sg_b(0x69) == -16, "Combine stops at -16");
    press(PSP_CTRL_CROSS);

    sg_page(3, 0);
    sg_step(Lft, false);
    check(sg_b(0x70) == 7, "Voronoi's points");
    sg_step(Lft, true);
    check(sg_b(0x70) == 0x20, "7 - 10 wraps as a byte and stops at 32");
    press(PSP_CTRL_CROSS);

    sg_page(5, 0);
    for (int i = 0; i < 9; i++)
        sg_step(Lft, false);
    check(sg_b(0x90) == 1, "Hydraulic's Diff Max down to 1");
    sg_step(Lft, false);
    check(sg_b(0x90) == 255, "then 255, never 0");
    sg_step(Rgt, false);
    check(sg_b(0x90) == 1, "and up again: 1");
    press(PSP_CTRL_CROSS);

    sg_page(7, 1);
    for (int i = 0; i < 9; i++)
        sg_step(Rgt, false);
    check(sg_b(0xB1) == 8, "Aliasing's stretch stops at 8");
    press(PSP_CTRL_CROSS);

    sg_page(10, 0);
    for (int i = 0; i < 6; i++)
        sg_step(Rgt, true);
    check(sg_b(0xE0) == 48, "Object Set: the distance stops at twice the cells");
    hold(PSP_CTRL_DOWN);
    hold(PSP_CTRL_DOWN);
    sg_step(Rgt, true);
    check(sg_b(0xE2) == 10, "the wall count is locked on a NATURE stage");
    press(PSP_CTRL_CROSS);

    /* the land, against the battle's own generator with the disc's values */
    if (!have_disc) {
        printf("note  STAGE GENERATE's land not checked (no disc)\n");
        press(PSP_CTRL_START);
        press(0);
        press(0);
        press(Lft);
        press(PSP_CTRL_CIRCLE);
        press(0);
        press(0);
        check(!stagegen_is_open(), "ends");
        return;
    }
    char dir[256]; /* the test's own save folder, so a file saved by hand isn't loaded */
    snprintf(dir, sizeof dir, "stagegen-test-%d", (int)(SDL_GetTicksNS() % 1000000));
    stagegen_set_write_dir(dir);
    static const int k_stage[4] = {0, 2, 5, 15};
    for (int i = 0; i < 4; i++) {
        char what[96];
        sg_stage(k_stage[i]);
        press(PSP_CTRL_CROSS);
        sg_page(15, 2);
        press(PSP_CTRL_CIRCLE);
        int c = -1;
        press(0);
        bool asked = stagegen_asking(&c);
        press(Lft);
        press(PSP_CTRL_CIRCLE);
        for (int k = 0; k < 3; k++)
            press(0);
        press(PSP_CTRL_CIRCLE);
        press(0);
        press(0);
        Terrain *t = terrain_load(k_stage[i]);
        int n1 = 0, n2 = 0, p1 = 0, p2 = 0;
        const uint8_t *h1 = terrain_heights(stagegen_land(), &n1), *h2 = terrain_heights(t, &n2);
        terrain_props(stagegen_land(), &p1);
        terrain_props(t, &p2);
        snprintf(what, sizeof what, "Load stage %d from the disc: asks on No, and the battle's own land (%d objects)", k_stage[i], p1);
        check(asked && c == 1 && t && n1 == n2 && h1 && !memcmp(h1, h2, (size_t)(n1 * n1)) && p1 == p2 &&
                  stagegen_mode(&page, &cur) == 1 && page == -1,
              what);
        terrain_free(t);
    }
    stagegen_params(&idx, &count);
    check(idx == 4 && count == 5, "each generation is a new set");
    press(PSP_CTRL_LTRIGGER);
    press(PSP_CTRL_LTRIGGER);
    stagegen_params(&idx, &count);
    check(idx == 2 && count == 5 && sg_w(8) == 5, "L goes back over them");
    press(PSP_CTRL_RTRIGGER);
    stagegen_params(&idx, NULL);
    check(idx == 3, "R goes on");
    press(PSP_CTRL_TRIANGLE);
    stagegen_params(&idx, &count);
    check(idx == 4 && count == 5, "triangle: a random seed and a new set after this one");
    for (int i = 0; i < 40; i++)
        press(PSP_CTRL_TRIANGLE);
    stagegen_params(&idx, &count);
    check(idx == 31 && count == 32, "the history holds 32");
    for (int i = 0; i < 40; i++)
        press(PSP_CTRL_LTRIGGER);
    stagegen_params(&idx, NULL);
    check(idx == 0, "L stops at the oldest");
    for (int i = 0; i < 40; i++)
        press(PSP_CTRL_RTRIGGER);
    stagegen_params(&idx, NULL);
    check(idx == 31, "R at the newest");

    /* the colour code's slope map */
    sg_stage(0);
    hold(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE); /* reset */
    press(PSP_CTRL_CROSS);
    sg_page(8, 0);
    press(Rgt);
    check(sg_b(0xC0) == 1, "Colour Code: GRADIENT");
    press(PSP_CTRL_CROSS);
    press(PSP_CTRL_TRIANGLE);
    check(stagegen_land() != NULL, "a land painted by its slopes");

    /* ambient, light and fog change the land there is */
    sg_page(11, 0);
    sg_step(Rgt, true);
    check(terrain_lights(stagegen_land())->ambient == 0xFF40404Au, "Ambient changes the land's light at once");
    press(PSP_CTRL_CROSS);
    sg_page(12, 5);
    press(0);
    check(sg_has("> Rotation     135.000000"), "Light: (-5, 10, 5) is a turn of 135 degrees");
    sg_step(Lft, true);
    check(fabsf(sg_f(0x110) - cosf(125 * 0.017453292f) * cosf(atan2f(10, sqrtf(50)))) < 1e-4f, "left with square: 125");
    hold(PSP_CTRL_DOWN);
    for (int i = 0; i < 8; i++)
        sg_step(Rgt, true);
    check(fabsf(sg_f(0x114) - sinf(89 * 0.017453292f)) < 1e-4f, "the elevation stops at 89");
    sg_step(Lft, false);
    press(0);
    check(fabsf(asinf(sg_f(0x114)) * 57.29578f - 87.9f) < 0.05f, "left takes 1.1, the game's own number");
    for (int i = 0; i < 6; i++)
        hold(PSP_CTRL_UP);
    sg_step(Rgt, false); /* light 1, off */
    hold(PSP_CTRL_DOWN);
    hold(PSP_CTRL_DOWN);
    press(0);
    sg_step(Lft, false);
    check(sg_w(0x10C) == 0xFFFFFFFFu && sg_color("> Color Red") == 0x808080u, "light 1 is off: its colour is grey and locked");
    press(PSP_CTRL_CROSS);
    sg_page(13, 0);
    sg_step(Rgt, false);
    check(!terrain_fog(stagegen_land()), "Fog off");
    sg_step(Rgt, false);
    for (int i = 0; i < 4; i++)
        hold(PSP_CTRL_DOWN);
    sg_step(Rgt, true);
    check(terrain_fog(stagegen_land()) && terrain_fog(stagegen_land())->near == 110.0f, "on again, from 110");
    press(PSP_CTRL_CROSS);

    /* the debug objects and the camera */
    float at[3], pos[3], turn[2], e[4], old[3];
    sg_page(14, 0);
    check(!stagegen_object(0, at), "no debug objects yet");
    press(PSP_CTRL_CIRCLE);
    terrain_extent(stagegen_land(), e);
    bool in = true;
    for (int k = 0; k < 6; k++)
        in = in && stagegen_object(k, at) && at[0] >= e[0] && at[0] <= e[0] + e[2] && at[2] >= e[1] && at[2] <= e[1] + e[3] &&
             fabsf(at[1] - terrain_height(stagegen_land(), at[0], at[2]) - 2.0f) < 1e-4f;
    check(in, "six debug objects on the land, 2 above it");
    stagegen_object(0, old);
    press(PSP_CTRL_SELECT);
    padx(0, 0, PSP_CTRL_TRIANGLE);
    stagegen_camera(pos, turn);
    check(stagegen_mode(NULL, NULL) == 2 && fabsf(pos[2] + 0.1f) < 1e-6f && pos[0] == 0.0f && !stagegen_line(0, NULL, NULL, NULL),
          "select: the camera, without text; triangle goes 0.1 forward");
    stagegen_object(0, at);
    check(fabsf(at[0] - old[0] - 0.2f) < 1e-3f && fabsf(at[2] - old[2] - 0.3f) < 1e-3f, "and the objects walk");
    padx(0, 0, PSP_CTRL_TRIANGLE);
    float z = pos[2];
    stagegen_camera(pos, turn);
    check(fabsf(z - pos[2] - (0.1f + 2.3f * 0.04f)) < 1e-5f, "faster while it is held");
    padx(0, 0, 0);
    padx(0, 0, PSP_CTRL_LEFT);
    stagegen_camera(pos, turn);
    check(fabsf(turn[1] - 0.0017453292f) < 1e-6f, "left turns left");
    press(PSP_CTRL_SELECT);
    check(stagegen_mode(&page, &cur) == 1 && page == -1 && cur == 0, "select: the menu");
    sg_page(14, 1);
    press(PSP_CTRL_CIRCLE);
    press(PSP_CTRL_SELECT);
    padx(0, 0, PSP_CTRL_SQUARE);
    stagegen_camera(pos, turn);
    stagegen_object(0, at);
    check(pos[0] == at[0] && pos[2] == at[2] && pos[1] > at[1] && pos[1] < at[1] + 0.2f, "locked: the camera follows object 1, square raises it");
    press(PSP_CTRL_SELECT);
    sg_page(14, 0);
    press(PSP_CTRL_CIRCLE);
    check(!stagegen_object(0, at), "circle again takes the objects away");
    press(PSP_CTRL_CROSS);

    /* save and load, in a folder of the test's */
    char file[300];
    snprintf(file, sizeof file, "%s/land/param/map00_b.mpp", dir);
    uint8_t saved[TERRAIN_PARAMS];
    sg_page(15, 0);
    press(Rgt);
    check(sg_has("> Type [B]"), "Type B");
    hold(PSP_CTRL_DOWN);
    hold(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    press(0);
    check(stagegen_mode(NULL, &cur) == 4 && cur == 3 && stagegen_asking(NULL), "Load without a file: a message");
    press(PSP_CTRL_CIRCLE);
    press(0);
    press(0);
    sg_page(15, 1);
    press(PSP_CTRL_CIRCLE);
    for (int i = 0; i < 2; i++)
        press(0);
    memcpy(saved, stagegen_params(NULL, NULL), sizeof saved);
    size_t len = 0;
    uint8_t *f = SDL_LoadFile(file, &len);
    check(f && len == TERRAIN_PARAMS && !memcmp(f, saved, len), "Save writes the 0x140 bytes to land/param/map00_b.mpp");
    SDL_free(f);
    press(PSP_CTRL_CIRCLE);
    press(0);
    press(0);
    sg_page(1, 0);
    sg_step(Rgt, true);
    press(PSP_CTRL_CROSS);
    sg_page(15, 1);
    press(PSP_CTRL_CIRCLE);
    press(0);
    check(stagegen_mode(NULL, &cur) == 3 && cur == 1 && stagegen_asking(&cur) && cur == 1, "Save again asks, on No");
    press(PSP_CTRL_CIRCLE);
    press(0);
    press(0);
    sg_page(15, 2);
    press(PSP_CTRL_CIRCLE);
    press(0);
    press(Lft);
    press(PSP_CTRL_CIRCLE);
    press(0);
    press(0);
    check(!memcmp(stagegen_params(NULL, NULL), saved, sizeof saved), "No kept the file; Load brings its values back");
    press(PSP_CTRL_CIRCLE);
    press(0);
    press(0);
    stagegen_set_write_dir(NULL);
    remove(file);
    snprintf(file, sizeof file, "%s/land/param", dir);
    SDL_RemovePath(file);
    snprintf(file, sizeof file, "%s/land", dir);
    SDL_RemovePath(file);
    SDL_RemovePath(dir);

    /* every stage generates */
    int made = 0;
    for (int s = 0; s < 25; s++) {
        sg_stage(s);
        hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        hold(PSP_CTRL_UP);
        hold(PSP_CTRL_UP);
        stagegen_params(NULL, NULL);
        const Terrain *was = stagegen_land();
        press(PSP_CTRL_CIRCLE);
        int n = 0;
        terrain_props(stagegen_land(), &n);
        made += stagegen_land() && (stagegen_land() != was || s == 0) && n > 0;
        press(PSP_CTRL_CROSS);
    }
    check(made == 25, "all 25 stages generate from their first values");
    if (made != 25)
        printf("      %d of 25\n", made);

    press(PSP_CTRL_START);
    press(0);
    check(stagegen_mode(NULL, NULL) == 5 && stagegen_asking(&cur) && cur == 1, "start asks to finish, on No");
    press(PSP_CTRL_CROSS);
    press(0);
    check(stagegen_mode(NULL, NULL) == 1, "cross: back to the menu");
    press(PSP_CTRL_START);
    press(0);
    press(Lft);
    press(PSP_CTRL_CIRCLE);
    press(0);
    press(0);
    check(!stagegen_is_open() && debug_menu_depth() == 2 && debug_menu_cursor() == 1, "Yes: back on LAND's menu");
    press(PSP_CTRL_UP);
}

int main(int argc, char **argv)
{
    const char *elf = "orig/EBOOT.elf", *disc = getenv("CHEXA_DISC");
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--elf") && i + 1 < argc)
            elf = argv[++i];
        else if (!strcmp(argv[i], "--disc") && i + 1 < argc)
            disc = argv[++i];
        else if (!strcmp(argv[i], "-v"))
            verbose = true;
    }
    if (!gamedata_open(elf)) {
        printf("skip  no EBOOT at %s\n", elf);
        return 77;
    }
    if (disc && psp_io_mount_disc(disc)) {
        static uint8_t heap_mem[8 << 20];
        heap_init(&g_default_heap, heap_mem, sizeof heap_mem, "default heap");
        fileio_init();
        have_disc = packindex_read("chexa.idx");
    }
    if (!have_disc)
        printf("skip  no disc (--disc / CHEXA_DISC): PRIM's shapes aren't checked\n");
    debug_menu_start();
    check(debug_menu_depth() == 1 && debug_menu_cursor() == 0, "starts on the top menu, first item");
    /* the root test's save (FUN_08a60ac8) */
    {
        static const int body[6] = {4, 0, 10, 0x10, 5, 7};
        bool ok = true;
        for (int i = 0; i < 6; i++) {
            const OkeDataBase *c = savedata_card(i);
            ok &= c && hw_get(c, HW_BODY) == body[i] && hw_get(c, HW_PAINT) == (i < 3 ? 0 : 1) &&
                  savedata_card_status(i) == (i < 3 ? 1 : 2);
        }
        check(ok, "root test: cards 0-5 are bodies 4, 0, 10, 0x10, 5, 7 (patterns 0/0/0/1/1/1, status 1/1/1/2/2/2)");
        const OkeDataBase *c0 = savedata_card(0), *c5 = savedata_card(5);
        int priv0, priv5;
        memcpy(&priv0, c0->header + 0x20, 4);
        memcpy(&priv5, c5->header + 0x20, 4);
        check(!strcmp((const char *)c0->header + 0x24, "AYA-00") && !strcmp((const char *)c5->header + 0x24, "TRN-00") &&
                  c0->header[4] != 0 && priv0 == 0 && priv5 == 1 && !savedata_card_used(6),
              "root test: file names AYA-00 .. TRN-00, names set, card 5 private, card 6 blank");
        char name[40], owner[40], player[40];
        savedata_team_name(0, name, sizeof name);
        savedata_team_owner(15, owner, sizeof owner);
        savedata_player_name(player, sizeof player);
        check(!strcmp(name, "Team 01") && !strcmp(owner, "Owner 16") && !strcmp(player, "Player Name"),
              "root test: Team 01, Owner 16, player \"Player Name\"");
        check(savedata_team_member(2, 0) == 0 && savedata_team_member(2, 2) == 2 && savedata_team_spot(2, 1) == 4 &&
                  savedata_team_spot(2, 2) == 8 && savedata_team_word(1, 0x330) == 2000 &&
                  savedata_team_word(2, 0x334) == 1000 && savedata_team_status(0) == 1 &&
                  savedata_team_status(2) == 2 && savedata_team_member(9, 0) == 0 && savedata_team_member(9, 1) < 0 &&
                  savedata_team_count(15) == 1,
              "root test: teams 0-2 cards 0-2 on spots 0/4/8, battles 1000s, status; teams 3-15 card 0");
        check(savedata_display_setting(0) == 1 && savedata_story_step() == 0,
              "root test: display word 0 = 1, story step 0");
    }
    check(debug_menu_count() == 13, "the top menu has 13 items");
    if (verbose)
        for (int i = 0; i < debug_menu_count(); i++)
            printf("      %2d %s\n", i, debug_menu_name(i));
    check(!strcmp(debug_menu_name(0), "SYSTEM"), "item 0 is SYSTEM");
    check(!strcmp(debug_menu_name(2), "ENTRANCE"), "item 2 is ENTRANCE");
    check(!strcmp(debug_menu_name(4), "DESIGN"), "item 4 is DESIGN");
    check(strstr(debug_menu_name(8), "BATTLE") && strstr(debug_menu_name(8), "MODE"), "item 8 is BATTLE MODE");
    check(strstr(debug_menu_name(9), "SOUND") != NULL, "item 9 is SOUND TEST");

    press(PSP_CTRL_UP);
    check(debug_menu_cursor() == 12, "up from the first item wraps to the last");
    press(PSP_CTRL_DOWN);
    check(debug_menu_cursor() == 0, "down from the last wraps to the first");

    check(press(PSP_CTRL_CIRCLE) == DEBUG_MENU_RUNNING && debug_menu_depth() == 2, "circle on SYSTEM opens it");
    check(debug_menu_count() == 11 && !strcmp(debug_menu_name(0), "MODEL"), "SYSTEM: 11 tools, MODEL first");
    /* MODEL: the owner's disc has no model.txt, so the empty viewer, until cross */
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_in_model() && debug_menu_note()[0] == 0, "MODEL opens its viewer (no note)");
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_in_model() && debug_menu_cursor() == 0, "the d-pad and circle don't leave the viewer");
    check(debug_menu_clear_color() == 0x800000, "MODEL sets the clear colour 0x800000");
    press(PSP_CTRL_CROSS);
    check(!debug_menu_in_model() && debug_menu_depth() == 2 && debug_menu_cursor() == 0,
          "cross ends MODEL, back on SYSTEM's list");
    check(debug_menu_clear_color() == 0x800000, "the clear colour stays dark blue after MODEL (as the game)");
    /* PRIM: four shapes from common/simple.gmo, the camera turned by the stick */
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_in_prim() && debug_menu_note()[0] == 0, "PRIM opens (no note)");
    if (have_disc)
        check(debug_menu_prim_shapes() == 4, "PRIM loads its 4 shapes (common/simple.gmo models 0-3)");
    float turn[2];
    debug_menu_set_stick(0x80, 0xFF); /* stick down */
    debug_menu_step(0.5f, 0);
    debug_menu_prim_turn(turn);
    check(turn[0] > 0.499f && turn[0] < 0.501f && turn[1] == 0.0f, "stick down adds the frame's time to the x turn");
    debug_menu_set_stick(0x80, 0xB0); /* 0x30 off centre: the dead zone */
    debug_menu_step(0.5f, 0);
    debug_menu_prim_turn(turn);
    check(turn[0] > 0.499f && turn[0] < 0.501f, "0x30 off centre is inside the dead zone: no turn");
    debug_menu_set_stick(0x00, 0x00); /* left and up */
    debug_menu_step(0.25f, 0);
    debug_menu_prim_turn(turn);
    check(turn[0] > 0.249f && turn[0] < 0.251f && turn[1] < -0.249f && turn[1] > -0.251f,
          "stick up takes from the x turn, left from the y turn");
    debug_menu_set_stick(0x80, 0x80);
    press(PSP_CTRL_CROSS);
    check(!debug_menu_in_prim() && debug_menu_prim_shapes() == 0 && debug_menu_depth() == 2 &&
              debug_menu_cursor() == 1,
          "cross ends PRIM (shapes freed), back on SYSTEM's list");
    /* SPRITE: title/logo_a.gim drawn twice, until cross */
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_in_sprite() && debug_menu_note()[0] == 0 && debug_menu_clear_color() == 0x800000,
          "SPRITE opens (no note), the clear colour 0x800000");
    if (have_disc)
        check(debug_menu_sprite_loaded(), "SPRITE loads title/logo_a.gim");
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_in_sprite(), "the d-pad and circle don't leave SPRITE");
    press(PSP_CTRL_CROSS);
    check(!debug_menu_in_sprite() && !debug_menu_sprite_loaded() && debug_menu_depth() == 2 &&
              debug_menu_cursor() == 2,
          "cross ends SPRITE (picture released), back on SYSTEM's list");
    /* FONT: the text's settings by fresh presses, until cross */
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    {
        int f[7];
        debug_menu_font_state(f);
        check(debug_menu_in_font() && debug_menu_note()[0] == 0 && debug_menu_clear_color() == 0xFF800000u,
              "FONT opens (no note), the clear colour 0xFF800000");
        check(f[0] == 0 && f[1] == 0 && f[2] == 0 && f[3] == 16 && f[4] == 0 && f[5] == 0 && f[6] == 0,
              "FONT starts: direction 0, no clip, spacing 0, size 16, white, font 0, no list");
        for (int i = 0; i < 5; i++)
            press(PSP_CTRL_CIRCLE);
        debug_menu_font_state(f);
        check(f[0] == 1, "circle turns the direction, of 4 (5 presses: 1)");
        press(PSP_CTRL_TRIANGLE);
        debug_menu_font_state(f);
        check(f[1] == 1, "triangle turns the clip on");
        press(PSP_CTRL_TRIANGLE);
        debug_menu_font_state(f);
        check(f[1] == 0, "and off");
        for (int i = 0; i < 18; i++)
            press(PSP_CTRL_SQUARE);
        debug_menu_font_state(f);
        check(f[2] == 1, "square adds to the spacing, of 17 (18 presses: 1)");
        int sizes[34], ok = 1;
        for (int i = 0; i < 34; i++) {
            press(PSP_CTRL_RTRIGGER);
            debug_menu_font_state(f);
            sizes[i] = f[3];
        }
        /* (s - 6) % 65 + 8: 18, 20 .. 72, then 9, 11 .. */
        for (int i = 0; i < 28; i++)
            ok &= sizes[i] == 18 + 2 * i;
        ok &= sizes[28] == 9 && sizes[29] == 11 && sizes[33] == 19;
        check(ok, "R: size + 2 up to 72, then 9 (the game's (s - 6) % 65 + 8)");
        for (int i = 0; i < 7; i++)
            press(PSP_CTRL_LTRIGGER);
        debug_menu_font_state(f);
        check(f[4] == 2, "L turns the colour, of 5 (7 presses: 2)");
        press(PSP_CTRL_LEFT);
        press(PSP_CTRL_RIGHT);
        press(PSP_CTRL_RIGHT);
        debug_menu_font_state(f);
        check(f[5] == 0, "left / right leave the font at 0 (as the game's update)");
        press(PSP_CTRL_START);
        debug_menu_font_state(f);
        check(f[6] == 0 && debug_menu_in_font(), "start without the GU records nothing (the game run records)");
        press(PSP_CTRL_SELECT);
        debug_menu_font_state(f);
        check(f[0] == 0 && f[1] == 0 && f[2] == 0 && f[3] == 16 && f[4] == 0 && f[5] == 0 && f[6] == 0,
              "select puts everything back");
        press(PSP_CTRL_UP);
        press(PSP_CTRL_DOWN);
        check(debug_menu_in_font(), "up / down don't leave FONT");
        press(PSP_CTRL_CROSS);
        check(!debug_menu_in_font() && debug_menu_depth() == 2 && debug_menu_cursor() == 5,
              "cross ends FONT, back on SYSTEM's list");
        check(debug_menu_clear_color() == 0xFF800000u, "the clear colour stays dark blue after FONT");
    }
    /* CHIP: one chip, its type, directions and bit 6 by fresh presses, until cross */
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    {
        uint8_t b[8];
        bool cur;
        debug_menu_chip_state(b, &cur);
        check(debug_menu_in_chip() && debug_menu_note()[0] == 0 && debug_menu_clear_color() == 0xFF800000u,
              "CHIP opens (no note), the clear colour 0xFF800000");
        check((b[0] & 0x3F) == 1 && (b[0] & 0xC0) == 0xC0 && b[1] == 0x40 && !cur,
              "CHIP starts: type 1, bits 6 and 7 set, exit 0, branch 4, cursor off");
        if (have_disc)
            check(fileio_file_size("parts/test/sd_chip0.gim") < 0 && fileio_file_size("parts/test/sd_crsl0.gim") < 0 &&
                      fileio_file_size("parts/soft/sd_chip0.gim") > 0,
                  "CHIP's parts/test/ pictures aren't on the disc (Edit Chips' parts/soft/ ones are)");
        press(PSP_CTRL_LEFT);
        debug_menu_chip_state(b, &cur);
        check((b[0] & 0x3F) == 0x35 && (b[0] & 0xC0) == 0xC0 && b[1] == 0x40, "left from type 1 goes round to 0x35, bits kept");
        press(PSP_CTRL_RIGHT);
        press(PSP_CTRL_RIGHT);
        debug_menu_chip_state(b, &cur);
        check((b[0] & 0x3F) == 2 && b[2] == 1, "right from 0x35 goes round to 1, then 2 (its parameter set: 1)");
        for (int i = 0; i < 9; i++)
            press(PSP_CTRL_LTRIGGER);
        for (int i = 0; i < 3; i++)
            press(PSP_CTRL_RTRIGGER);
        debug_menu_chip_state(b, &cur);
        check((b[1] & 0xF) == 1 && (b[1] >> 4) == 7, "L turns the exit (9 presses: 1), R the branch (4 + 3: 7)");
        press(PSP_CTRL_RIGHT);
        debug_menu_chip_state(b, &cur);
        check((b[0] & 0x3F) == 3 && b[1] == 0x71, "a new type keeps the directions");
        press(PSP_CTRL_TRIANGLE);
        debug_menu_chip_state(b, &cur);
        check((b[0] & 0xC0) == 0x80, "triangle clears bit 6");
        press(PSP_CTRL_TRIANGLE);
        press(PSP_CTRL_CIRCLE);
        debug_menu_chip_state(b, &cur);
        check((b[0] & 0xC0) == 0xC0 && cur, "triangle again sets it; circle turns the cursor on");
        press(PSP_CTRL_UP);
        press(PSP_CTRL_DOWN);
        check(debug_menu_in_chip(), "up / down don't leave CHIP");
        press(PSP_CTRL_CROSS);
        check(!debug_menu_in_chip() && debug_menu_depth() == 2 && debug_menu_cursor() == 6,
              "cross ends CHIP, back on SYSTEM's list");
    }
    /* EFFECT: L / R pick one of the 49 model effects, circle plays it at the axis
     * object's point, the pad moves that point, triangle stops them all, cross ends */
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    {
        int id, n;
        float at[3];
        debug_menu_effect_state(&id, &n, at);
        check(debug_menu_in_effect() && debug_menu_note()[0] == 0 && id == 0 && n == 0 && at[0] == 0.0f &&
                  at[1] == 0.0f && at[2] == 0.0f,
              "EFFECT opens (no note): effect 0, none playing, the point at 0, 0, 0");
        press(PSP_CTRL_LTRIGGER);
        debug_menu_effect_state(&id, &n, at);
        check(id == 48, "L from effect 0 goes round to 48 (49 model effects)");
        press(PSP_CTRL_RTRIGGER);
        press(PSP_CTRL_RTRIGGER);
        debug_menu_effect_state(&id, &n, at);
        check(id == 1, "R from 48 goes round to 0, then 1");
        press(PSP_CTRL_CIRCLE);
        debug_menu_effect_state(&id, &n, at);
        check(n == 1, "circle plays one");
        if (have_disc) {
            /* ef_mzl01: a motion that doesn't repeat; it's dropped when it ends */
            int f = 0;
            for (; f < 600 && n; f++) {
                press(0);
                debug_menu_effect_state(&id, &n, at);
            }
            check(n == 0 && f > 1, "the effect ends with its motion and is dropped");
        }
        DebugPad right = {.held = PSP_CTRL_RIGHT};
        for (int i = 0; i < 60; i++)
            debug_menu_step_pad(1.0f / 60.0f, &right);
        DebugPad up = {.held = PSP_CTRL_UP};
        for (int i = 0; i < 30; i++)
            debug_menu_step_pad(1.0f / 60.0f, &up);
        debug_menu_effect_state(&id, &n, at);
        check(at[0] > 0.99f && at[0] < 1.01f && at[1] > 0.49f && at[1] < 0.51f && at[2] == 0.0f,
              "held right moves x by the time (1 s: 1), held up y (0.5 s: 0.5)");
        DebugPad up_cross = {.held = PSP_CTRL_UP | PSP_CTRL_CROSS | PSP_CTRL_RIGHT};
        DebugPad down_left = {.held = PSP_CTRL_DOWN | PSP_CTRL_LEFT};
        for (int i = 0; i < 30; i++)
            debug_menu_step_pad(1.0f / 60.0f, &up_cross);
        for (int i = 0; i < 30; i++)
            debug_menu_step_pad(1.0f / 60.0f, &down_left);
        debug_menu_effect_state(&id, &n, at);
        check(debug_menu_in_effect() && at[0] > 0.49f && at[0] < 0.51f && at[1] > 0.49f && at[1] < 0.51f &&
                  at[2] < -0.49f && at[2] > -0.51f,
              "held up + cross moves z (-) instead of x; held down + left moves y and x back");
        DebugPad play = {.repeat = PSP_CTRL_CIRCLE};
        for (int i = 0; i < 0x210; i++)
            debug_menu_step_pad(0.0f, &play);
        debug_menu_effect_state(&id, &n, at);
        check(n == 0x200, "circle's repeat plays one a frame; the manager holds 0x200 at most");
        press(PSP_CTRL_TRIANGLE);
        debug_menu_effect_state(&id, &n, at);
        check(n == 0 && debug_menu_in_effect(), "triangle stops them all");
        press(PSP_CTRL_CROSS);
        check(!debug_menu_in_effect() && debug_menu_depth() == 2 && debug_menu_cursor() == 7,
              "cross ends EFFECT, back on SYSTEM's list");
    }
    /* OKE VIEW: card 1's OKE (the root test's body 4) standing on the grid, the
     * camera turned by the stick, cross ends */
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    {
        float turn[2];
        debug_menu_oke_view_turn(turn);
        check(debug_menu_in_oke_view() && debug_menu_note()[0] == 0 && turn[0] == 0.0f && turn[1] == 0.0f,
              "OKE VIEW opens (no note), the camera unturned");
        if (have_disc)
            check(debug_menu_oke_view_body() == 4, "OKE VIEW loads card 1's model (body 4)");
        debug_menu_set_stick(0xFF, 0x80); /* stick right */
        for (int i = 0; i < 30; i++)
            press(0);
        debug_menu_set_stick(0x80, 0x80);
        debug_menu_oke_view_turn(turn);
        check(turn[0] == 0.0f && turn[1] > 0.499f && turn[1] < 0.501f, "stick right adds the frame's time to the y turn");
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_TRIANGLE);
        check(debug_menu_in_oke_view(), "circle and triangle don't leave OKE VIEW");
        press(PSP_CTRL_CROSS);
        check(!debug_menu_in_oke_view() && debug_menu_oke_view_body() == -1 && debug_menu_depth() == 2 &&
                  debug_menu_cursor() == 8,
              "cross ends OKE VIEW, back on SYSTEM's list");
    }
    /* GIM IMAGE VIEWER: interface picture 0x86 on white; L / R pick, circle / triangle
     * size, square the clear colour, the d-pad moves, select resets, cross ends */
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    {
        int v[7];
        debug_menu_gim_state(v);
        check(debug_menu_in_gim() && debug_menu_note()[0] == 0 && v[0] == 0x86 && v[1] == 0 && v[2] == 0 &&
                  v[3] == 0 && v[6] == 10 && debug_menu_clear() == 0xFFFFFFFFu,
              "GIM IMAGE VIEWER opens (no note) on picture 0x86 at 0, 0, size x1, white");
        int w0 = v[4], h0 = v[5];
        if (have_disc)
            check(w0 > 0 && h0 > 0, "picture 0x86 loads (its size is the drawn size)");
        press(PSP_CTRL_CIRCLE);
        debug_menu_gim_state(v);
        check(v[6] == 11 && v[4] == (int)((float)w0 * 1.1f) && v[5] == (int)((float)h0 * 1.1f),
              "circle: size x1.1, cut to whole pixels");
        for (int i = 0; i < 30; i++)
            press(PSP_CTRL_CIRCLE), press(0);
        debug_menu_gim_state(v);
        check(v[6] == 30, "circle stops at x3");
        for (int i = 0; i < 40; i++)
            press(PSP_CTRL_TRIANGLE), press(0);
        debug_menu_gim_state(v);
        check(v[6] == 3, "triangle stops at x0.3");
        press(PSP_CTRL_SQUARE);
        check(debug_menu_clear() == 0xFF7F7F7Fu, "square: grey");
        for (int i = 0; i < 5; i++)
            press(PSP_CTRL_SQUARE), press(0);
        check(debug_menu_clear() == 0xFFFFFFFFu, "square goes round the 6 colours back to white");
        press(PSP_CTRL_RTRIGGER);
        debug_menu_gim_state(v);
        check(v[0] == 0x87 && v[6] == 3, "R: the next picture, the factor kept");
        for (int i = 0; i < 0x88; i++)
            press(PSP_CTRL_LTRIGGER), press(0);
        debug_menu_gim_state(v);
        check(v[0] == 0, "L stops at 0");
        press(PSP_CTRL_RTRIGGER);
        press(0);
        press(PSP_CTRL_LTRIGGER);
        press(0);
        for (int i = 0; i < 0x2F1; i++)
            press(PSP_CTRL_RTRIGGER), press(0);
        debug_menu_gim_state(v);
        check(v[0] == 0x2F1, "R up to 0x2F1");
        press(PSP_CTRL_RTRIGGER);
        debug_menu_gim_state(v);
        check(v[0] == 0, "R after 0x2F1 goes back to 0");
        for (int i = 0; i < 5; i++)
            press(PSP_CTRL_RIGHT | PSP_CTRL_DOWN);
        for (int i = 0; i < 2; i++)
            press(PSP_CTRL_UP);
        debug_menu_gim_state(v);
        check(v[2] == 5 && v[3] == 3, "held right / down / up move 1 a frame");
        press(PSP_CTRL_SQUARE);
        press(PSP_CTRL_SELECT);
        debug_menu_gim_state(v);
        check(v[1] == 0 && v[2] == 0 && v[3] == 0 && v[6] == 10 && debug_menu_clear() == 0xFFFFFFFFu,
              "select: back to 0, 0, x1, white");
        press(PSP_CTRL_SQUARE);
        press(PSP_CTRL_CROSS);
        check(!debug_menu_in_gim() && debug_menu_depth() == 2 && debug_menu_cursor() == 9 &&
                  debug_menu_clear() == 0xFF7F7F7Fu,
              "cross ends it, back on SYSTEM's list; the clear colour stays");
    }
    /* ADHOC: circle connects to "TEST00" (the port's stand-in dialog, 1 s, then the
     * group on the home network), a PDP socket on port 0x10, triangle sends, square
     * reads, R host / L client matching, cross leaves (the socket's id is kept, so
     * sends fail after), cross again ends */
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    {
        int v[7];
        debug_menu_adhoc_state(v);
        check(debug_menu_in_adhoc() && debug_menu_note()[0] == 0 && v[0] == 1 && !v[1] && v[2] == -1 && v[3] == 1,
              "ADHOC opens (no note): out of a group, no dialog, no socket, matching off");
        press(PSP_CTRL_TRIANGLE);
        press(PSP_CTRL_RTRIGGER);
        debug_menu_adhoc_state(v);
        check(v[4] == 0 && v[3] == 1, "out of a group triangle and R do nothing");
        press(0);
        press(PSP_CTRL_CIRCLE);
        debug_menu_adhoc_state(v);
        check(v[0] == 7 && v[1], "circle: connecting, the dialog is up");
        press(PSP_CTRL_CROSS);
        debug_menu_adhoc_state(v);
        check(debug_menu_in_adhoc() && v[0] == 1 && !v[1], "cross on the dialog cancels; still in ADHOC");
        press(0);
        press(PSP_CTRL_CIRCLE);
        for (int i = 0; i < 59; i++)
            press(0);
        debug_menu_adhoc_state(v);
        check(v[0] == 7 && v[1], "the dialog is still up after 59 frames");
        AdhocLan *probe = adhoc_lan_join("probe", ADHOC_LAN_PORT); /* can this build join? */
        bool lan = probe != NULL;
        adhoc_lan_leave(probe);
        press(0);
        debug_menu_adhoc_state(v);
        check(lan ? v[0] == 3 : v[0] == 7, lan ? "after 1 s (60 frames) the group is joined" : "no network here: joining fails");
        if (lan) {
            check(!v[1], "after 1 s: in the group (connected), the dialog closed");
            press(0);
            debug_menu_adhoc_state(v);
            check(v[0] == 2 && v[2] == 1, "next frame: state 2 and the PDP socket made");
            press(PSP_CTRL_TRIANGLE);
            debug_menu_adhoc_state(v);
            check(v[4] == 1, "triangle sends to everyone");
            press(PSP_CTRL_TRIANGLE | PSP_CTRL_SQUARE);
            debug_menu_adhoc_state(v);
            check(v[4] == 2 && v[5] == 0, "triangle and square together: only triangle (send) runs");
            press(0);
            press(PSP_CTRL_SQUARE);
            debug_menu_adhoc_state(v);
            check(v[5] == 0, "square: nothing waiting (a member doesn't get its own)");
            press(PSP_CTRL_RTRIGGER);
            debug_menu_adhoc_state(v);
            check(v[3] == 2, "R: host");
            press(PSP_CTRL_LTRIGGER);
            debug_menu_adhoc_state(v);
            check(v[3] == 2, "L does nothing while host");
            press(PSP_CTRL_RTRIGGER);
            debug_menu_adhoc_state(v);
            check(v[3] == 1, "R again stops the host");
            press(PSP_CTRL_LTRIGGER);
            debug_menu_adhoc_state(v);
            check(v[3] == 3, "L: clients");
            press(0);
            press(PSP_CTRL_LTRIGGER);
            debug_menu_adhoc_state(v);
            check(v[3] == 1, "L again stops the clients");
            press(PSP_CTRL_CROSS);
            debug_menu_adhoc_state(v);
            check(debug_menu_in_adhoc() && v[0] == 1 && v[2] == 2, "cross leaves the group; the socket is deleted");
            press(PSP_CTRL_TRIANGLE);
            debug_menu_adhoc_state(v);
            check(v[4] == 2, "triangle after leaving: the kept id fails, nothing sent");
        } else {
            check(v[0] == 7 && v[1], "can't join here (no network): the dialog says so");
            press(PSP_CTRL_CROSS);
            debug_menu_adhoc_state(v);
            check(v[0] == 1 && !v[1], "cross closes it");
        }
        press(0);
        press(PSP_CTRL_CROSS);
        check(!debug_menu_in_adhoc() && debug_menu_depth() == 2 && debug_menu_cursor() == 10,
              "cross ends ADHOC, back on SYSTEM's list");
    }
    for (int i = 0; i < 7; i++)
        press(PSP_CTRL_UP);
    check(debug_menu_note()[0] == 0 && debug_menu_cursor() == 3, "moving clears the note; cursor on UTILITY");
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_depth() == 3 && debug_menu_count() == 2 && !strcmp(debug_menu_name(1), "OSK"),
          "UTILITY: MSGDIALOG, OSK");
    /* MSGDIALOG: the error dialog, then the yes / no question (system message 0x79);
     * yes starts over, no or back ends */
    press(PSP_CTRL_CIRCLE);
    {
        int cur = -1, shown = 0;
        const char *text = NULL;
        check(debug_menu_in_msgdialog() && debug_menu_msgdialog(NULL, NULL, NULL) == 0, "MSGDIALOG opens");
        press(0);
        check(debug_menu_msgdialog(NULL, &shown, NULL) == 1 && shown == 1, "next frame: the error dialog");
        press(PSP_CTRL_RIGHT);
        press(PSP_CTRL_CIRCLE);
        check(debug_menu_msgdialog(NULL, NULL, NULL) == 0, "circle closes it");
        press(0);
        check(debug_menu_msgdialog(&cur, &shown, &text) == 2 && cur == 0 && shown == 2, "then the question, on Yes");
        if (have_disc)
            check(text && !strncmp(text, "Failed to load the Installed Data.\n", 35) && strstr(text, "UMD\xc2\xae."),
                  "its text is system message 0x79, #R made the registered sign");
        press(PSP_CTRL_CIRCLE);
        press(0);
        press(0);
        check(debug_menu_msgdialog(NULL, &shown, NULL) == 1 && shown == 3, "yes: the error dialog again");
        press(PSP_CTRL_CROSS);
        press(0);
        press(PSP_CTRL_RIGHT);
        debug_menu_msgdialog(&cur, NULL, NULL);
        check(cur == 1, "right: No");
        press(PSP_CTRL_LEFT);
        press(PSP_CTRL_RIGHT);
        press(PSP_CTRL_CIRCLE);
        check(debug_menu_in_msgdialog() && debug_menu_msgdialog(NULL, NULL, NULL) == 0, "no closes the question");
        press(0);
        press(0);
        check(!debug_menu_in_msgdialog() && debug_menu_depth() == 3 && debug_menu_cursor() == 0,
              "then it ends: back on UTILITY's list");
        press(PSP_CTRL_CIRCLE);
        press(0);
        press(PSP_CTRL_CIRCLE);
        press(0);
        press(PSP_CTRL_CROSS);
        press(0);
        press(0);
        check(!debug_menu_in_msgdialog(), "back (cross) on the question ends it too");
    }
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_in_osk() && osk_active() && !strcmp(osk_text(), "CarnageHeart"),
          "OSK opens the keyboard on \"CarnageHeart\"");
    /* typed on the PC keyboard: two Backspaces, "AB", Enter (OK) */
    psp_text_push("\b\bAB\r");
    press(0);
    check(!debug_menu_in_osk() && debug_menu_depth() == 3, "OK closes it: back on UTILITY's list");
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_in_osk() && !strcmp(osk_text(), "CarnageHeaAB"), "opened again: the text typed is kept");
    psp_text_push("\x1b");
    press(0);
    check(!debug_menu_in_osk(), "Escape cancels it");
    press(PSP_CTRL_CROSS);
    press(PSP_CTRL_DOWN);
    check(debug_menu_cursor() == 4 && !strcmp(debug_menu_name(4), "PAD"), "SYSTEM item 4 is PAD");
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_in_pad_test(), "circle opens PAD");
    {
        DebugPad p = {PSP_CTRL_CIRCLE, PSP_CTRL_CIRCLE, PSP_CTRL_CIRCLE, PSP_CTRL_CIRCLE | PSP_CTRL_LTRIGGER,
                      PSP_CTRL_UP};
        debug_menu_step_pad(1.0f / 60.0f, &p);
        if (verbose)
            for (int r = 0; r < 5; r++)
                printf("      %s\n", debug_pad_line(r));
        check(strstr(debug_pad_line(0), "CI") && strstr(debug_pad_line(0), " L"), "Push: the held buttons (CI, L)");
        check(strstr(debug_pad_line(1), "UP") && !strstr(debug_pad_line(1), "CI"), "Up: the released one (UP)");
        check(strstr(debug_pad_line(2), "CI") != NULL, "One: the fresh press (CI)");
        DebugPad none = {0, 0, 0, 0, 0};
        debug_menu_step_pad(1.0f / 60.0f, &none);
        check(!strstr(debug_pad_line(0), "CI"), "nothing held: Push row empty");
    }
    press(PSP_CTRL_CROSS);
    check(!debug_menu_in_pad_test() && debug_menu_depth() == 2, "cross ends PAD, back on SYSTEM's list");
    press(PSP_CTRL_CROSS);
    check(debug_menu_depth() == 1 && debug_menu_cursor() == 0, "cross goes back to the top menu, cursor kept");

    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_depth() == 2 && debug_menu_count() == 2, "LAND: 2 tools");
    stage_object_tests();
    stage_generate_tests();
    press(PSP_CTRL_CROSS);
    for (int i = 0; i < 8; i++)
        press(PSP_CTRL_DOWN);
    check(debug_menu_cursor() == 9, "cursor on SOUND TEST");
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_depth() == 2 && debug_menu_count() == 3 && strstr(debug_menu_name(0), "BGM"),
          "SOUND TEST: BGM, SE, VOICE");
    sound_tests();
    check(debug_menu_depth() == 2 && debug_menu_cursor() == 2, "back on SOUND TEST's list after the tools");
    press(PSP_CTRL_CROSS);

    for (int i = 0; i < 7; i++)
        press(PSP_CTRL_UP);
    check(debug_menu_cursor() == 2, "cursor on ENTRANCE");
    check(press(PSP_CTRL_CIRCLE) == DEBUG_MENU_ENTRANCE, "ENTRANCE starts the game flow");

    debug_menu_start();
    for (int i = 0; i < 10; i++)
        press(PSP_CTRL_DOWN);
    check(strstr(debug_menu_name(10), "DIALOG") != NULL, "item 10 is DIALOG TEST");
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_in_dialog_test() && !debug_menu_dialog_open(), "DIALOG TEST opens without a dialog");
    check(!strcmp(debug_menu_dialog_title(), "No.-1:0:0"), "its line reads \"No.-1:0:0\"");
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_dialog_open(), "circle opens the dialog");
    for (int i = 0; i < 30; i++) /* the fade-in */
        press(0);
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_dialog_open(), "circle again opens it again");
    press(PSP_CTRL_CROSS);
    check(!debug_menu_in_dialog_test() && debug_menu_depth() == 1 && debug_menu_cursor() == 10,
          "cross ends it: back on the menu");
    debug_menu_start();
    for (int i = 0; i < 8; i++)
        press(PSP_CTRL_DOWN);
    check(press(PSP_CTRL_CIRCLE) == DEBUG_MENU_BATTLE_MODE, "BATTLE MODE starts Battle Mode");
    debug_menu_resume();
    check(debug_menu_depth() == 1 && debug_menu_cursor() == 8, "back from Battle Mode on the same item");
    check(press(PSP_CTRL_CROSS) == DEBUG_MENU_LEAVE, "cross on the top menu leaves");
    /* BRIEFING (0x08bb47e0): the save set up for Story Mode at step 0x55 with
     * everything owned, then the briefing hub */
    debug_menu_start();
    for (int i = 0; i < 3; i++)
        press(PSP_CTRL_DOWN);
    check(press(PSP_CTRL_CIRCLE) == DEBUG_MENU_BRIEFING, "BRIEFING starts the briefing");
    check(savedata_story_step() == 0x55 && savedata_story_max_cards() == 0x20, "story step 0x55, 32 OKE cards");
    check(savedata_menu_limit(0) == 2 && savedata_menu_limit(0x35) == 2 && savedata_menu_limit(0x0B) == 0 &&
              savedata_menu_limit(0x34) == 0 && savedata_menu_limit(0x6E) == 0 && savedata_menu_limit(0x2A) == 2 &&
              savedata_menu_limit(0x82) == 2,
          "menu words at 2 but 0x0B, 0x34, 0x38, 0x3C, 0x3D, 0x6A, 0x6D, 0x6E (FUN_0895df38)");
    check(savedata_stock(STOCK_BODY, 14) == 2 && savedata_stock(STOCK_OTHER, 3) == 2 &&
              savedata_stock(STOCK_OTHER, 4) == 1 && savedata_stock(STOCK_OTHER, 6) == 1 &&
              savedata_stock(STOCK_OTHER, 7) == 2,
          "everything owned but the Other items 4-6, for sale (FUN_08918de0)");
    check(savedata_map_state(13) == 1, "the first 14 maps (FUN_0882f680)");
    debug_menu_resume();
    check(debug_menu_depth() == 1 && debug_menu_cursor() == 3, "back from the briefing on the same item");

    /* ADV DEBUG FLAG (0x08bb4dc0): three switches; row 0 also writes the system data's
     * words +0x10 and +0x18 (meaning unknown) */
    debug_menu_start();
    for (int i = 0; i < 11; i++)
        press(PSP_CTRL_DOWN);
    int fl[3];
    savedata_set_system_word(0x10, 0xFFFFFFFFu);
    savedata_set_system_word(0x18, 0);
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_in_adv_flag() && debug_menu_adv_flag(fl) == 0 && !fl[0] && !fl[1] && !fl[2],
          "ADV DEBUG FLAG opens on row 0, all off");
    press(0); /* state 0 -> 1 */
    press(PSP_CTRL_UP);
    check(debug_menu_adv_flag(fl) == 2, "up from row 0 wraps to row 2");
    hold(PSP_CTRL_DOWN);
    check(debug_menu_adv_flag(fl) == 0, "down (the pad's repeat) wraps back to row 0");
    hold(PSP_CTRL_CIRCLE);
    debug_menu_adv_flag(fl);
    check(fl[0] == 1 && savedata_system_word(0x10) == 0xB && savedata_system_word(0x18) == 1,
          "circle: COMPLETE, lesson 0xB and flag 1 (FUN_0889c170 / FUN_0889c188)");
    press(PSP_CTRL_CIRCLE);
    debug_menu_adv_flag(fl);
    check(fl[0] == 2 && savedata_system_word(0x10) == 0xFFFFFFFFu && savedata_system_word(0x18) == 0,
          "circle: INITIALIZE, lesson -1 and flag 0");
    press(PSP_CTRL_CIRCLE);
    debug_menu_adv_flag(fl);
    check(fl[0] == 0 && savedata_system_word(0x10) == 0xFFFFFFFFu, "circle: back to NORMAL, system data unchanged");
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    press(PSP_CTRL_DOWN);
    press(PSP_CTRL_CIRCLE);
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_adv_flag(fl) == 2 && fl[1] == 1 && fl[2] == 0, "circle flips rows 1 and 2");
    hold(PSP_CTRL_CROSS);
    check(debug_menu_in_adv_flag(), "cross needs a fresh press (FUN_08b0ea34)");
    press(PSP_CTRL_CROSS);
    press(0);
    check(!debug_menu_in_adv_flag() && debug_menu_depth() == 1 && debug_menu_cursor() == 11,
          "cross, then the end: back on the menu");
    press(PSP_CTRL_CIRCLE);
    check(debug_menu_adv_flag(fl) == 0 && fl[1] == 1, "opened again: row 0, the switches kept");
    press(0);
    press(PSP_CTRL_CROSS);
    press(0);

    /* NET PLAY TEST (0x08bb4e4c): DESIGN's Battle Mode set-up, then Network Play's
     * lobby (run by the caller); it comes back on the same item */
    debug_menu_start();
    for (int i = 0; i < 12; i++)
        press(PSP_CTRL_DOWN);
    check(press(PSP_CTRL_CIRCLE) == DEBUG_MENU_NET_PLAY, "NET PLAY TEST starts Network Play");
    debug_menu_resume();
    check(debug_menu_depth() == 1 && debug_menu_cursor() == 12, "back from Network Play on the same item");
    press(PSP_CTRL_CROSS);

    /* OKE EDIT (0x08bb44c0): starts in LOAD with the GLOBAL cursor on LOAD. It loads
     * the body files from the disc, so it is checked only with the disc. */
    if (!have_disc)
        printf("skip  no disc: OKE EDIT isn't checked\n");
    else {
        debug_menu_start();
        for (int i = 0; i < 6; i++)
            press(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        check(okeedit_is_open() && okeedit_mode() == 0, "OKE EDIT opens (mode 0)");
        press(0);
        int pat = -1;
        check(okeedit_mode() == 8 && okeedit_cursor() == 3 && okeedit_load_cursor(&pat) == 0 && pat == 0,
              "mode 0 -> LOAD, GLOBAL cursor on LOAD (3), body 0 pattern 0");
        press(0); /* LOAD's state 0 -> 1 */
        press(PSP_CTRL_UP);
        check(okeedit_load_cursor(NULL) == 0x24, "up from the first body wraps to the 37th");
        press(PSP_CTRL_LEFT);
        check(okeedit_load_cursor(NULL) == 0x24 - 0x13, "left moves a column");
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_RIGHT);
        check(okeedit_load_cursor(NULL) == 0x12, "right from row 18 (the other column has no row 18): stays");
        press(PSP_CTRL_RTRIGGER);
        okeedit_load_cursor(&pat);
        check(pat == 1, "R: the next pattern");
        press(PSP_CTRL_LTRIGGER);
        press(PSP_CTRL_LTRIGGER);
        okeedit_load_cursor(&pat);
        check(pat == 3, "L below 0 wraps to the body's last pattern (4 patterns)");
        press(PSP_CTRL_DOWN);
        okeedit_load_cursor(&pat);
        check(pat == 0, "moving resets the pattern");
        for (int i = 0; i < 0x13; i++)
            press(PSP_CTRL_UP); /* back to body 0 */
        check(okeedit_load_cursor(NULL) == 0, "body 0 again");
        press(PSP_CTRL_CIRCLE);
        int qc = -1;
        check(okeedit_asking(&qc) && qc == 0, "circle asks Load OKE?, on Yes");
        press(PSP_CTRL_RIGHT);
        press(PSP_CTRL_CIRCLE);
        press(0); /* the dialog's answer is read the frame after it closes */
        check(!okeedit_asking(NULL) && okeedit_mode() == 8 && okeedit_body(NULL) == -1, "No: back to the list, nothing loaded");
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_CIRCLE);
        press(0);
        int wpn[5], spec = -1;
        uint32_t acc = 0, mainc = okeedit_colors(&acc, &spec, wpn);
        check(okeedit_body(&pat) == 0 && pat == 0 && okeedit_mode() == 1, "Yes: body 0 loaded, LOAD ends, the GLOBAL menu");
        check(mainc == 0xFF305858u && acc == 0xFF640064u && spec == 1 && wpn[0] == 4 && wpn[1] == 49 && wpn[4] == 60,
              "colours, specular and weapons from okeedit/ot2.txt's !PAINTCOLOR / !EQUIPMENT");
        /* the camera mode */
        float tg[3], rt[3], dd;
        check(!okeedit_camera_mode(tg, rt, &dd) && dd == -16.0f && rt[1] > 3.14f, "camera starts: distance -16, y turn pi");
        press(PSP_CTRL_START);
        check(okeedit_camera_mode(NULL, NULL, NULL), "START: the camera mode");
        DebugPad cp = {0, 0, 0, PSP_CTRL_UP, 0};
        debug_menu_step_pad(0.5f, &cp);
        okeedit_camera_mode(tg, rt, &dd);
        check(rt[0] > 0.49f && rt[0] < 0.51f, "up held: the x turn grows by the frame's time");
        DebugPad sq = {0, 0, 0, PSP_CTRL_SQUARE | PSP_CTRL_RIGHT, 0};
        debug_menu_step_pad(0.25f, &sq);
        okeedit_camera_mode(tg, NULL, NULL);
        check(tg[0] > 0.24f && tg[0] < 0.26f, "square + right: the target's x");
        DebugPad ci = {0, 0, 0, PSP_CTRL_CIRCLE | PSP_CTRL_UP, 0};
        debug_menu_step_pad(0.5f, &ci);
        okeedit_camera_mode(NULL, NULL, &dd);
        check(dd > -15.01f && dd < -14.99f, "circle + up: the distance, 2 a second");
        DebugPad ls = {0, PSP_CTRL_LEFT, 0, PSP_CTRL_LTRIGGER, 0};
        debug_menu_step_pad(0.0f, &ls);
        okeedit_camera_mode(NULL, rt, NULL);
        check(rt[1] > 2.35f && rt[1] < 2.36f, "L + left: the y turn snapped to pi/4 steps, minus pi/4 (3/4 pi)");
        DebugPad lc = {0, PSP_CTRL_DOWN, 0, PSP_CTRL_LTRIGGER | PSP_CTRL_CIRCLE, 0};
        debug_menu_step_pad(0.0f, &lc);
        okeedit_camera_mode(NULL, NULL, &dd);
        check(dd == -20.0f, "L + circle + down: the distance snapped to 5, minus 5");
        DebugPad big = {0, 0, 0, PSP_CTRL_UP, 0};
        debug_menu_step_pad(3.0f, &big);
        okeedit_camera_mode(NULL, rt, NULL);
        check(rt[0] > -3.1416f && rt[0] < 3.1416f && rt[0] < 0.0f, "turns kept in -pi..pi");
        press(PSP_CTRL_DOWN);
        check(okeedit_cursor() == 3, "the menu doesn't move in the camera mode");
        press(PSP_CTRL_START);
        /* COLOR (GLOBAL 5): the loaded paint, 0..100 per colour, 0..4 specular */
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        check(okeedit_mode() == 9, "COLOR opens (mode 9)");
        press(0); /* state 0 -> 1 */
        int cv[7], wv[5];
        okeedit_child_values(cv, NULL);
        check(cv[0] == 0x58 && cv[1] == 0x58 && cv[2] == 0x30 && cv[3] == 100 && cv[4] == 0 && cv[5] == 100 && cv[6] == 1,
              "COLOR starts from the paint: main 88 88 48, accent 100 0 100, specular 1");
        press(PSP_CTRL_RIGHT);
        okeedit_child_values(cv, NULL);
        check(cv[0] == 0x59, "right: MAIN R + 1");
        press(PSP_CTRL_UP);
        check(okeedit_child_cursor() == 6, "up from the first row wraps to SPECULAR");
        for (int i = 0; i < 4; i++)
            press(PSP_CTRL_RIGHT);
        okeedit_child_values(cv, NULL);
        check(cv[6] == 4, "SPECULAR stops at 4");
        press(PSP_CTRL_CROSS);
        mainc = okeedit_colors(&acc, &spec, NULL);
        check(okeedit_mode() == 1 && mainc == 0xFF305858u && spec == 1, "cross: COLOR ends, the paint unchanged");
        press(PSP_CTRL_CIRCLE);
        press(0);
        okeedit_child_values(cv, NULL);
        check(okeedit_child_cursor() == 0 && cv[0] == 0x58, "opened again: row 0, from the paint");
        press(PSP_CTRL_RIGHT);
        press(PSP_CTRL_CIRCLE);
        mainc = okeedit_colors(&acc, &spec, NULL);
        check(okeedit_mode() == 1 && mainc == 0xFF305859u && acc == 0xFF640064u, "circle: COLOR keeps the new main colour");
        /* EQUIPMENT (GLOBAL 6): circle doesn't keep, select / cross keeps */
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        check(okeedit_mode() == 10, "EQUIPMENT opens (mode 10)");
        press(0);
        press(PSP_CTRL_RIGHT);
        okeedit_child_values(NULL, wv);
        check(wv[0] == 5, "right: weapon 1 + 1");
        press(PSP_CTRL_CIRCLE);
        okeedit_colors(NULL, NULL, wpn);
        check(okeedit_mode() == 1 && wpn[0] == 4, "circle: EQUIPMENT ends, the OKE data keeps weapon 4");
        press(PSP_CTRL_CIRCLE);
        press(0);
        okeedit_child_values(NULL, wv);
        check(wv[0] == 4, "opened again: from the OKE data");
        press(PSP_CTRL_UP);
        press(PSP_CTRL_LEFT);
        okeedit_child_values(NULL, wv);
        check(okeedit_child_cursor() == 4 && wv[4] == 0x3B, "slot 5 (empty, 0x3C) minus 1: 0x3B");
        press(PSP_CTRL_RIGHT);
        okeedit_child_values(NULL, wv);
        check(wv[4] == 0x3B, "right stops at 0x3B");
        press(PSP_CTRL_CROSS);
        okeedit_colors(NULL, NULL, wpn);
        check(okeedit_mode() == 1 && wpn[4] == 0x3B && wpn[0] == 4, "cross: EQUIPMENT keeps the weapons");
        /* EXT (GLOBAL 7): steps of 10 and 1, no circle */
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        check(okeedit_mode() == 11, "EXT opens (mode 11)");
        press(0);
        int ev[4], grav = -1, alt = -1, form = -1;
        okeedit_ext(ev, &grav, &alt, &form);
        check(ev[0] == 100 && ev[1] == 0 && grav == 0 && alt == 0 && form == 0,
              "EXT starts: weight 100, A 0, gravity A, altitude 0, 2LEG");
        for (int i = 0; i < 7; i++)
            press(PSP_CTRL_LEFT);
        okeedit_ext(ev, NULL, NULL, NULL);
        check(ev[0] == 50, "WEIGHT: minus 10, stops at 50");
        press(PSP_CTRL_DOWN);
        for (int i = 0; i < 11; i++)
            press(PSP_CTRL_RIGHT);
        okeedit_ext(ev, NULL, NULL, NULL);
        check(ev[1] == 99, "A: plus 10, stops at 99");
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_DOWN);
        for (int i = 0; i < 3; i++)
            press(PSP_CTRL_RIGHT);
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_RIGHT);
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_RIGHT);
        okeedit_ext(NULL, &grav, &alt, &form);
        check(grav == 2 && alt == 1 && form == 1, "GRAVITY stops at C, ALTITUDE + 1, FORM 4LEG");
        press(PSP_CTRL_CIRCLE);
        check(okeedit_mode() == 11, "circle doesn't end EXT");
        press(PSP_CTRL_SELECT);
        check(okeedit_mode() == 1, "select ends EXT");
        press(PSP_CTRL_CIRCLE);
        press(0);
        okeedit_ext(ev, &grav, NULL, NULL);
        check(ev[0] == 50 && grav == 2 && okeedit_child_cursor() == 0, "opened again: the values kept, row 0");
        press(PSP_CTRL_CROSS);
        for (int i = 0; i < 4; i++)
            press(PSP_CTRL_UP); /* back to LOAD (3) */
        /* WRITE (GLOBAL 4): asks (on Yes), then writes the OKE data as okeedit/ot2.txt in
         * the port's folder (here the test's, by the test program) */
        char wdir[1024];
        snprintf(wdir, sizeof wdir, "%stest-okeedit-write", SDL_GetBasePath() ? SDL_GetBasePath() : "./");
        okeedit_set_write_dir(wdir);
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        check(okeedit_mode() == 12 && okeedit_asking(&qc) && qc == 0, "WRITE asks (starts on Yes)");
        press(PSP_CTRL_RIGHT);
        press(PSP_CTRL_CIRCLE);
        press(0);
        check(okeedit_mode() == 1 && !okeedit_written()[0], "No: back to GLOBAL, nothing written");
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_CIRCLE);
        press(0);
        const char *wp = okeedit_written();
        check(okeedit_mode() == 1 && strstr(wp, "okeedit/ot2.txt") != NULL, "Yes: okeedit/ot2.txt written, back to GLOBAL");
        {
            size_t wl = 0;
            char *wt = wp[0] ? SDL_LoadFile(wp, &wl) : NULL;
            static const char paint[] = "!PAINTCOLOR\nMAINCOLOR\nFF305859\nACCENTCOLOR\nFF640064\nSPECULAR\n1\nEND\n";
            check(wt && !strncmp(wt, paint, sizeof paint - 1),
                  "the file has the paint COLOR kept");
            check(wt && strstr(wt, "!EQUIPMENT\nWEAPON\n4\nWEAPON\n49\nWEAPON\n60\nWEAPON\n60\nWEAPON\n59\nEND\n!BODY\n"),
                  "and the weapons EQUIPMENT kept");
            long dl = 0;
            char *disc_text = have_disc ? oke_file_text(0, &dl) : NULL;
            const char *wb = wt ? strstr(wt, "!BODY\n") : NULL, *db = disc_text ? strstr(disc_text, "!BODY\n") : NULL;
            check(wb && db && !strcmp(wb, db), "from !BODY on, the same text as the disc's ot2.txt");
            SDL_free(disc_text);
            SDL_free(wt);
            if (wp[0])
                remove(wp);
        }
        okeedit_set_write_dir(NULL);
        press(PSP_CTRL_UP); /* back to LOAD (3) */
        /* ASSEMBLY (GLOBAL 0): bone picking, PART, LINK, POS, TURRET, BODY, ADD, DEL,
         * then leaving keeps the edits in the OKE data, which WRITE saves */
        for (int i = 0; i < 3; i++)
            press(PSP_CTRL_UP);
        press(PSP_CTRL_CIRCLE);
        int am = -1, ac = -1;
        const OkeData *od = okeedit_data();
        check(okeedit_mode() == 4 && okeedit_assembly(&am, &ac) == 0 && am == 1 && ac == 0 && od->b.n_parts == 18 &&
                  od->b.turret == 1 && od->b.body_bone == 1,
              "ASSEMBLY opens (mode 4) and its mode 0 -> the menu; bone 0; OT2: 18 bones, turret 1, body 1");
        press(0);
        padx(PSP_CTRL_UP, PSP_CTRL_UP, PSP_CTRL_RTRIGGER | PSP_CTRL_UP);
        check(okeedit_assembly(NULL, &ac) == 1 && ac == 0, "R + up: bone 1 (the menu doesn't move)");
        padx(PSP_CTRL_DOWN, PSP_CTRL_DOWN, PSP_CTRL_RTRIGGER | PSP_CTRL_DOWN);
        padx(PSP_CTRL_DOWN, PSP_CTRL_DOWN, PSP_CTRL_RTRIGGER | PSP_CTRL_DOWN);
        check(okeedit_assembly(NULL, NULL) == 17, "R + down past bone 0 wraps to the last (17)");
        padx(PSP_CTRL_UP, PSP_CTRL_UP, PSP_CTRL_RTRIGGER | PSP_CTRL_UP);
        check(okeedit_assembly(NULL, NULL) == 0, "R + up past the last wraps to 0");
        padx(PSP_CTRL_UP, PSP_CTRL_UP, PSP_CTRL_RTRIGGER | PSP_CTRL_UP);
        padx(PSP_CTRL_UP, PSP_CTRL_UP, PSP_CTRL_RTRIGGER | PSP_CTRL_UP);
        padx(PSP_CTRL_RIGHT, PSP_CTRL_RIGHT, PSP_CTRL_RTRIGGER | PSP_CTRL_RIGHT);
        check(okeedit_assembly(NULL, NULL) == 2 && okeedit_broken() == 1u << 2, "R + right: bone 2 drawn broken");
        hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        check(okeedit_assembly(&am, &ac) == 2 && ac == 1 && am == 2, "down, circle: PART (mode 2)");
        press(PSP_CTRL_RIGHT);
        check(od->b.parts[2].part == 5 && okeedit_broken() == 0, "right: part 4 -> 5, drawn whole again");
        press(PSP_CTRL_LEFT);
        press(PSP_CTRL_LEFT);
        padx(PSP_CTRL_LEFT, PSP_CTRL_LEFT, PSP_CTRL_RTRIGGER | PSP_CTRL_LEFT);
        check(od->b.parts[2].part == 3, "left twice: 3 (not with R held)");
        press(PSP_CTRL_CIRCLE);
        hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        okeedit_assembly(&am, &ac);
        check(am == 3 && ac == 2, "circle back, down, circle: LINK (mode 3)");
        press(PSP_CTRL_RIGHT);
        check(od->b.parts[2].parent == 1, "right: parent 0 -> 1");
        for (int i = 0; i < 3; i++)
            press(PSP_CTRL_LEFT);
        check(od->b.parts[2].parent == -1, "left: down to -1 (no parent), not past it");
        press(PSP_CTRL_RIGHT);
        press(PSP_CTRL_CIRCLE);
        hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        okeedit_assembly(&am, NULL);
        check(am == 4, "POS (mode 4)");
        padx(0, PSP_CTRL_UP, PSP_CTRL_UP);
        padx(0, PSP_CTRL_RIGHT, PSP_CTRL_LTRIGGER | PSP_CTRL_RIGHT);
        padx(0, PSP_CTRL_UP, PSP_CTRL_CROSS | PSP_CTRL_UP);
        padx(0, PSP_CTRL_UP, PSP_CTRL_RTRIGGER | PSP_CTRL_UP);
        const float *pv = od->b.parts[2].v;
        check(pv[0] == -0.7f + 0.1f && pv[1] == -0.7f + 0.01f && pv[2] == -0.25f + 0.01f,
              "up: y + 0.01; L + right: x + 0.1; cross + up: z + 0.01; nothing with R");
        press(PSP_CTRL_CIRCLE);
        for (int i = 0; i < 3; i++)
            hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        check(od->b.turret == 2 && od->b.body_bone == 2 && okeedit_assembly(&am, &ac) == 2 && am == 1 && ac == 7,
              "TURRET and BODY: bone 2, still in the menu");
        hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        okeedit_assembly(&am, NULL);
        check(am == 8, "WEAPON (mode 8)");
        press(PSP_CTRL_CROSS);
        okeedit_assembly(&am, NULL);
        check(am == 1, "cross: back to the menu");
        press(PSP_CTRL_START);
        hold(PSP_CTRL_DOWN);
        okeedit_assembly(NULL, &ac);
        check(ac == 8, "the camera mode: ASSEMBLY reads no buttons");
        press(PSP_CTRL_START);
        for (int i = 0; i < 8; i++)
            hold(PSP_CTRL_UP);
        press(PSP_CTRL_CIRCLE);
        check(od->b.n_parts == 19 && okeedit_assembly(&am, NULL) == 18 && am == 2 && od->b.parts[18].parent == -1 &&
                  od->b.parts[18].part == 0 && od->b.box[20].a == 18 && od->b.box[20].v[3] == 2.0f &&
                  okeedit_drawn_bones() == 19,
              "ADD: bone 18 (no parent, part 0), a box in the first free slot, PART, the skeleton follows");
        press(PSP_CTRL_CIRCLE);
        hold(PSP_CTRL_UP);
        press(PSP_CTRL_CIRCLE);
        check(okeedit_asking(&qc) && qc == 1, "DEL asks (starts on No)");
        press(PSP_CTRL_CIRCLE);
        press(0);
        check(okeedit_assembly(&am, NULL) == 18 && am == 1 && od->b.n_parts == 19, "No: nothing removed");
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_LEFT);
        press(PSP_CTRL_CIRCLE);
        press(0);
        check(od->b.n_parts == 18 && od->b.box[20].a == -1 && okeedit_assembly(&am, NULL) == 17 && am == 1 &&
                  okeedit_drawn_bones() == 18,
              "Yes: the last bone and its box removed, the bone moves to 17");
        /* BIND (mode 5) on bone 2: its turn limits */
        for (int i = 0; i < 3; i++)
            padx(PSP_CTRL_UP, PSP_CTRL_UP, PSP_CTRL_RTRIGGER | PSP_CTRL_UP);
        for (int i = 0; i < 5; i++)
            hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        const float *lim = od->b.parts[2].v + 3;
        check(okeedit_assembly(&am, &ac) == 2 && ac == 4 && am == 5 && lim[0] == -0.523598f,
              "BIND on bone 2 (mode 5): X MIN -30 degrees");
        press(PSP_CTRL_RIGHT);
        float want = -0.523598f + 0.017453292f;
        check(lim[0] == want, "right: X MIN + 1 degree");
        press(PSP_CTRL_LEFT);
        press(PSP_CTRL_LEFT);
        want = want - 0.017453292f;
        want = want - 0.017453292f;
        check(lim[0] == want, "left twice: - 2 degrees");
        {
            OkeSkel bk;
            float a[3] = {want, 0.0f, 0.0f}, q[4];
            oke_skel_angles(a, q);
            okeedit_skel(&bk);
            check(!memcmp(bk.q[2], q, sizeof q) && bk.q[1][3] == 1.0f && bk.q[3][3] == 1.0f,
                  "bone 2 stands turned to that limit, the others not turned");
        }
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_RIGHT);
        check(lim[1] == 0.0f && lim[4] == 0.0f, "Y MIN can't pass Y MAX (0)");
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_SQUARE);
        check(lim[4] == 3.1415927f, "square on Y MAX: 180 degrees");
        {
            OkeSkel bk;
            okeedit_skel(&bk);
            check(bk.q[2][3] == 1.0f, "at 180 degrees the bone isn't turned");
        }
        press(PSP_CTRL_TRIANGLE);
        check(lim[4] == 0.0f, "triangle: 0");
        for (int i = 0; i < 5; i++)
            press(PSP_CTRL_UP);
        padx(PSP_CTRL_CIRCLE | PSP_CTRL_RIGHT, PSP_CTRL_RIGHT, PSP_CTRL_CIRCLE | PSP_CTRL_RIGHT);
        okeedit_assembly(&am, NULL);
        check(am == 1 && lim[0] == want, "up to X MIN, then circle with right: the change is dropped, back to the menu");
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_CROSS);
        check(okeedit_asking(&qc) && qc == 1 && okeedit_assembly(&am, NULL) == 2 && am == 0x13,
              "BIND again, cross: asks for 45 degrees everywhere (mode 0x13, on No)");
        press(PSP_CTRL_LEFT);
        press(PSP_CTRL_CIRCLE);
        press(0);
        okeedit_assembly(&am, NULL);
        check(am == 5 && od->b.parts[0].v[3] == -0.7853982f && od->b.parts[17].v[8] == 0.7853982f && lim[0] == -0.7853982f,
              "Yes: every bone -45 .. 45 degrees, back in BIND");
        press(PSP_CTRL_CIRCLE);
        /* BBOX (mode 6) on bone 2, and its editor (mode 0xD) */
        int boxes = 0, first = -1;
        for (int i = 0; i < OKE_DATA_BOXES; i++)
            if (od->b.box[i].a == 2) {
                boxes++;
                if (first < 0)
                    first = i;
            }
        press(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        check(okeedit_assembly(&am, &ac) == 2 && ac == 5 && am == 6 && boxes == 1 && okeedit_box() == 0,
              "BBOX (mode 6): bone 2 has one box");
        press(PSP_CTRL_RIGHT);
        check(okeedit_box() == 0, "right: stays on the only box");
        press(PSP_CTRL_SQUARE);
        check(od->b.box[first].a == 2, "square: the only box isn't deleted");
        press(PSP_CTRL_TRIANGLE);
        check(od->b.box[20].a == 2 && od->b.box[20].b == 0 && od->b.box[20].v[0] == 0.0f && od->b.box[20].v[5] == 2.0f &&
                  okeedit_box() == 1,
              "triangle: a box of size 2 in the first free slot, index 1");
        padx(PSP_CTRL_LEFT, PSP_CTRL_LEFT, PSP_CTRL_LEFT | PSP_CTRL_RTRIGGER);
        check(okeedit_box() == 1, "left with R held: the index stays");
        press(PSP_CTRL_CIRCLE);
        okeedit_assembly(&am, NULL);
        check(am == 0xD, "circle: the box editor (mode 0xD)");
        const float *bv = od->b.box[20].v;
        hold(PSP_CTRL_RIGHT);
        hold(PSP_CTRL_UP);
        check(bv[0] == 0.05f && bv[1] == 0.05f, "right / up: x and y + 5 cm");
        padx(0, PSP_CTRL_UP, PSP_CTRL_UP | PSP_CTRL_CROSS);
        check(bv[2] == -0.05f && bv[1] == 0.05f, "cross + up: z - 5 cm");
        padx(0, PSP_CTRL_DOWN, PSP_CTRL_DOWN | PSP_CTRL_CROSS | PSP_CTRL_LTRIGGER);
        padx(0, PSP_CTRL_LEFT, PSP_CTRL_LEFT | PSP_CTRL_LTRIGGER);
        check(bv[5] == 2.0f + 0.05f && bv[3] == 2.0f - 0.05f && bv[0] == 0.05f, "with L: the size (z + 5, x - 5 cm)");
        for (int i = 0; i < 45; i++)
            padx(0, PSP_CTRL_DOWN, PSP_CTRL_DOWN | PSP_CTRL_LTRIGGER);
        check(bv[4] == 0.0f, "a size stops at 0");
        padx(0, PSP_CTRL_UP, PSP_CTRL_UP | PSP_CTRL_LTRIGGER);
        padx(0, PSP_CTRL_RIGHT, PSP_CTRL_RIGHT | PSP_CTRL_RTRIGGER);
        check(bv[4] == 0.05f && bv[0] == 0.05f, "with R: no change");
        press(PSP_CTRL_SQUARE);
        press(PSP_CTRL_SQUARE);
        check(od->b.box[20].b == 2, "square twice: HARD 2");
        press(PSP_CTRL_SQUARE);
        press(PSP_CTRL_SQUARE);
        check(od->b.box[20].b == 1, "and it wraps after 2");
        press(PSP_CTRL_CIRCLE);
        okeedit_assembly(&am, &ac);
        check(am == 1 && ac == 5, "circle: back to ASSEMBLY's menu");
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_LEFT);
        press(PSP_CTRL_SQUARE);
        press(0);
        check(od->b.box[first].a == -1 && od->b.box[20].a == 2 && okeedit_box() == 0,
              "BBOX again, left, square: the first box deleted, the new one is index 0");
        press(PSP_CTRL_CROSS);
        okeedit_assembly(&am, NULL);
        check(am == 1, "cross: back to ASSEMBLY's menu");
        /* WEAPON (mode 8, editor 0xF), still on bone 2 */
        int wl, tl, al;
        for (int i = 0; i < 3; i++)
            hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_LEFT);
        press(PSP_CTRL_RIGHT);
        okeedit_assembly(&am, &ac);
        check(am == 8 && ac == 8 && okeedit_list(NULL, NULL) == 1, "WEAPON: left at 1 stays, right: line 2");
        press(PSP_CTRL_TRIANGLE);
        check(od->b.weapon2[1].a == 17 && od->b.weapon2[1].b == 2, "triangle: bone 2 is line 2's move bone");
        press(PSP_CTRL_SQUARE);
        check(od->b.weapon2[1].a == -1 && od->b.weapon2[1].b == -1, "square: both bones cleared");
        for (int i = 0; i < 6; i++)
            press(PSP_CTRL_RIGHT);
        wl = okeedit_list(NULL, NULL);
        check(wl == 5, "right stops at line 6");
        press(PSP_CTRL_CIRCLE);
        press(0);
        okeedit_assembly(&am, NULL);
        check(am == 0xF && od->b.weapon2[5].a == 2 && od->b.weapon2[5].b == 2, "circle: the editor (0xF) puts line 6 on bone 2");
        const float *wpv = od->b.weapon2[5].v;
        float w0 = wpv[0], w3 = wpv[3];
        hold(PSP_CTRL_LEFT);
        padx(0, PSP_CTRL_RIGHT, PSP_CTRL_RIGHT | PSP_CTRL_LTRIGGER);
        check(wpv[0] == w0 - 0.05f && wpv[3] == w3 + 0.05f, "left: x - 5 cm; L + right: size x + 5 cm");
        padx(0, PSP_CTRL_LEFT, PSP_CTRL_LEFT | PSP_CTRL_LTRIGGER);
        padx(0, PSP_CTRL_LEFT, PSP_CTRL_LEFT | PSP_CTRL_LTRIGGER);
        check(wpv[3] == 0.0f, "a size stops at 0");
        press(PSP_CTRL_CIRCLE);
        okeedit_assembly(&am, NULL);
        check(am == 1, "circle: back to ASSEMBLY's menu");
        /* ATTACK (mode 9, editor 0x10) */
        hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        for (int i = 0; i < 4; i++)
            press(PSP_CTRL_RIGHT);
        okeedit_list(NULL, &al);
        check(al == 3 && od->b.attack[3].id == -1, "ATTACK: right stops at line 4 (no bone)");
        press(PSP_CTRL_CIRCLE);
        const float *tv = od->b.attack[3].v;
        hold(PSP_CTRL_UP);
        padx(0, PSP_CTRL_UP, PSP_CTRL_UP | PSP_CTRL_CROSS | PSP_CTRL_LTRIGGER);
        okeedit_assembly(&am, NULL);
        check(am == 0x10 && od->b.attack[3].id == 2 && tv[1] == 0.05f && tv[5] == -0.05f,
              "circle: the editor (0x10) puts it on bone 2; up: start y + 5 cm; L + cross + up: end z - 5 cm");
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_CIRCLE);
        for (int i = 0; i < 3; i++)
            press(PSP_CTRL_LEFT);
        press(PSP_CTRL_SQUARE);
        check(od->b.attack[0].id == -1 && od->b.attack[3].id == 2, "back in the list, square on line 1: cleared");
        press(PSP_CTRL_CROSS);
        /* TIPTOE (mode 7, editor 0xE) */
        hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        okeedit_assembly(&am, &ac);
        check(am == 7 && ac == 10 && od->b.earth[0].id == 5 && od->b.earth[1].id == 9, "TIPTOE (mode 7): bones 5 and 9");
        press(PSP_CTRL_SQUARE);
        press(PSP_CTRL_RIGHT);
        press(PSP_CTRL_CIRCLE);
        const float *tpv = od->b.earth[1].v;
        float e2 = tpv[2];
        padx(0, PSP_CTRL_DOWN, PSP_CTRL_DOWN | PSP_CTRL_CROSS | PSP_CTRL_LTRIGGER);
        okeedit_list(&tl, NULL);
        okeedit_assembly(&am, NULL);
        check(tl == 1 && am == 0xE && od->b.earth[0].id == -1 && od->b.earth[1].id == 2 && tpv[2] == e2 + 0.05f,
              "square clears line 1; line 2's editor (0xE): on bone 2, cross + down: z + 5 cm, with L too");
        press(PSP_CTRL_CIRCLE);
        okeedit_assembly(&am, NULL);
        check(am == 1, "circle: back to ASSEMBLY's menu");
        /* CENTER (mode 10), SYMMETRY (0xB, 0xC), SCALE (0x12) */
        hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        for (int i = 0; i < 30; i++)
            hold(PSP_CTRL_RIGHT);
        press(PSP_CTRL_CIRCLE);
        okeedit_assembly(&am, &ac);
        check(am == 1 && ac == 11 && od->b.center[23] == 2, "CENTER: right stops at 24, circle: bone 2, back to the menu");
        press(PSP_CTRL_CIRCLE);
        hold(PSP_CTRL_LEFT);
        int c22 = od->b.center[22];
        press(PSP_CTRL_CROSS);
        press(PSP_CTRL_CIRCLE);
        hold(PSP_CTRL_RIGHT);
        press(PSP_CTRL_SQUARE);
        okeedit_assembly(&am, NULL);
        check(am == 10 && od->b.center[23] == -1 && od->b.center[22] == c22, "square: 24 cleared, 23 as it was");
        press(PSP_CTRL_CROSS);
        hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        for (int i = 0; i < 9; i++)
            hold(PSP_CTRL_RIGHT);
        press(PSP_CTRL_CIRCLE);
        okeedit_assembly(&am, NULL);
        check(am == 0xC && od->b.symmetry[7][0] == 2, "SYMMETRY: right stops at 8, circle: bone 2 is its left (0xC)");
        padx(PSP_CTRL_UP, PSP_CTRL_UP, PSP_CTRL_RTRIGGER | PSP_CTRL_UP);
        press(PSP_CTRL_CROSS);
        okeedit_assembly(&am, NULL);
        check(am == 0xB && od->b.symmetry[7][0] == 2, "cross: back to 0xB, the left kept");
        padx(PSP_CTRL_DOWN, PSP_CTRL_DOWN, PSP_CTRL_RTRIGGER | PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        padx(PSP_CTRL_UP, PSP_CTRL_UP, PSP_CTRL_RTRIGGER | PSP_CTRL_UP);
        press(PSP_CTRL_CIRCLE);
        okeedit_assembly(&am, NULL);
        check(am == 1 && od->b.symmetry[7][0] == 2 && od->b.symmetry[7][1] == 3, "again, then bone 3 as its right: 2 and 3");
        padx(PSP_CTRL_DOWN, PSP_CTRL_DOWN, PSP_CTRL_RTRIGGER | PSP_CTRL_DOWN);
        hold(PSP_CTRL_DOWN);
        hold(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        float p2x = od->b.parts[2].v[0], bx = od->b.box[20].v[3], ty = od->pose[0].translate[1];
        for (int i = 0; i < 10; i++)
            hold(PSP_CTRL_RIGHT);
        press(PSP_CTRL_CIRCLE);
        float by = 1.0f;
        for (int i = 0; i < 10; i++)
            by += 0.01f;
        okeedit_assembly(&am, NULL);
        printf("      x %f -> %f, box %f -> %f, pose y %f -> %f\n", p2x, od->b.parts[2].v[0], bx, od->b.box[20].v[3], ty,
               od->pose[0].translate[1]);
        check(am == 0x12 && fabsf(od->b.parts[2].v[0] - -0.66f) < 1e-5f && fabsf(od->b.box[20].v[3] - 2.15f) < 1e-5f &&
                  od->pose[0].translate[1] == ty * by,
              "SCALE 1.1: bone 2's x and the box to a whole cm, pose 0's place times 1.1; still in SCALE");
        press(PSP_CTRL_CIRCLE);
        check(fabsf(od->b.parts[2].v[0] - -0.66f) < 1e-5f && od->pose[0].translate[1] == ty * by, "again: the factor is back at 1");
        press(PSP_CTRL_CROSS);
        okeedit_assembly(&am, NULL);
        check(am == 1, "cross: back to ASSEMBLY's menu");
        press(PSP_CTRL_CROSS);
        check(okeedit_mode() == 1 && okeedit_cursor() == 0, "cross: ASSEMBLY ends, back to GLOBAL");
        okeedit_set_write_dir(wdir);
        for (int i = 0; i < 4; i++)
            press(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_CIRCLE);
        press(0);
        wp = okeedit_written();
        {
            size_t wl = 0;
            char *wt = wp[0] ? SDL_LoadFile(wp, &wl) : NULL;
            check(wt && strstr(wt, "!BODY\nTURRET\n2\nBODYBONE\n2\n"), "WRITE saves ASSEMBLY's turret and body");
            const char *p2 = wt ? strstr(wt, "PARTS2\n0 3 ") : NULL;
            if (p2)
                printf("      %.80s\n", p2 + 7);
            static const char want2[] = "PARTS2\n0 3 -0.660000 -0.760000 -0.260000 -0.785398";
            check(p2 && !strncmp(p2, want2, sizeof want2 - 1),
                  "and bone 2's part, parent and offset");
            int n = 0;
            for (const char *c = wt; c && (c = strstr(c, "PARTS2\n")); c++)
                n++;
            check(n == 18, "and 18 bones");
            check(wt && strstr(wt, "BBOX2\n2 1 0.060000 0.060000 -0.060000 2.150000 0.060000 2.250000\n"),
                  "and the edited box");
            check(wt && strstr(wt, "EARTH\n-1 ") && strstr(wt, "EARTH\n2 ") &&
                      strstr(wt, "WEAPON2\n-1 -1 ") && strstr(wt, "WEAPON2\n2 2 ") &&
                      strstr(wt, "ATTACK\n2 0.000000 0.060000 0.000000 0.000000 0.000000 -0.060000\n"),
                  "and the edited TIPTOE, WEAPON and ATTACK lines");
            check(wt && strstr(wt, "SYMMETRY\n2 3\n"), "and the SYMMETRY pair");
            SDL_free(wt);
            if (wp[0])
                remove(wp);
        }
        okeedit_set_write_dir(NULL);
        motion_tests();
        press(PSP_CTRL_UP); /* back to LOAD (3) */
        /* END */
        for (int i = 0; i < 6; i++)
            press(PSP_CTRL_DOWN);
        press(PSP_CTRL_CIRCLE);
        check(okeedit_mode() == 3 && okeedit_asking(&qc) && qc == 1, "END asks Finish Editor?, on No");
        press(PSP_CTRL_CIRCLE);
        press(0);
        check(okeedit_mode() == 1, "No: back to the menu");
        press(PSP_CTRL_CIRCLE);
        press(PSP_CTRL_LEFT);
        press(PSP_CTRL_CIRCLE);
        press(0);
        check(okeedit_mode() == 2, "Yes: the end");
        press(0);
        check(!okeedit_is_open() && debug_menu_depth() == 1 && debug_menu_cursor() == 6, "back on the debug menu on OKE EDIT");
        press(PSP_CTRL_CIRCLE);
        press(0);
        check(okeedit_body(NULL) == -1 && okeedit_mode() == 8, "opened again: nothing loaded, in LOAD");
        play_tests();
    mtest_tests();
        debug_menu_start();
    }

    /* 'F': a top bar of five pixels, read with the lowest bit on the left */
    check(debug_font_row('F', 0) != 0, "the font has an F");
    unsigned r0 = debug_font_row('F', 0), r3 = debug_font_row('F', 3);
    check(__builtin_popcount(r0) >= 4 && __builtin_popcount(r3) < __builtin_popcount(r0),
          "F: a full top bar, a shorter middle");
    if (verbose)
        for (int r = 0; r < 8; r++) {
            printf("      ");
            for (int x = 0; x < 8; x++)
                putchar(debug_font_row('F', r) >> x & 1 ? '#' : '.');
            putchar('\n');
        }

    printf("%s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
