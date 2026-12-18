/* The battle camera's modes (battle_camera.c) on a made-up field; needs no disc.
 *   - Tracking: behind the watched OKE at its table distance, looking at it; zoom and
 *     height stay in their limits (10-150, -100-100); the settings carry over to the
 *     next battle (DAT_08c79368).
 *   - Manual: stays inside +-270 across and 0-200 high, flies where it faces.
 *   - Active: a cut every 3 s, never the same shot type twice in a row, the overview
 *     (type 5) during the countdown, the side views (3, 4) only with a target, and the
 *     camera never under the ground.
 *   - RC (an OKE the player drives): behind it at its body's distance, following it;
 *     the Change Camera View chip turns the orbit and sets the zoom distance.
 *   - Every view is pulled back by the near distance (5) along its line of sight.
 *
 *   chexa-battle-camera-test [-v] */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "battle_camera.h"
#include "gu.h"

static int failures, verbose;

#define CHECK(cond, ...)                                     \
    do {                                                     \
        if (!(cond))                                         \
            failures++;                                      \
        if (!(cond) || verbose) {                            \
            printf((cond) ? "ok    " : "FAIL  ");            \
            printf(__VA_ARGS__);                             \
            printf("\n");                                    \
        }                                                    \
    } while (0)

#define DT (1.0f / 30.0f)

static float flat(void *u, float x, float z)
{
    (void)u, (void)x, (void)z;
    return 0.0f;
}

static float hills(void *u, float x, float z)
{
    (void)u;
    return 15.0f * sinf(x / 25.0f) * cosf(z / 25.0f) + 15.0f;
}

static void put(BattleCamWorld *w, int i, int team, float x, float z, float heading_deg)
{
    BattleCamOke *o = &w->oke[i];
    o->present = o->alive = true;
    o->team = team;
    o->target = -1;
    o->lock = -1;
    o->pos[0] = x;
    o->pos[1] = (w->ground ? w->ground(NULL, x, z) : 0.0f) + 4.0f;
    o->pos[2] = z;
    o->updated = true;
    o->place[0] = x; /* the place is on the ground; bone 0 is 4 above it */
    o->place[1] = o->pos[1] - 4.0f;
    o->place[2] = z;
    float h = heading_deg * 0.017453292f;
    o->fwd[0] = sinf(h);
    o->fwd[2] = -cosf(h);
    o->look = 2.0f;
    o->pitch = 0.0f;
    o->dist = 12.0f;
}

static void run(BattleCamera *c, BattleCamWorld *w, int mode, int n)
{
    for (int i = 0; i < n; i++)
        battle_camera_update(c, w, mode, DT);
}

static float dist3(const float a[3], const float b[3])
{
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

static void test_tracking(void)
{
    battle_camera_forget();
    BattleCamWorld w = {0};
    w.ground = flat;
    w.pad_on = true;
    put(&w, 0, 0, 0, 0, 0); /* facing -z */
    put(&w, 1, 1, 0, -200, 180);
    BattleCamera c;
    battle_camera_reset(&c, 7);
    run(&c, &w, BCAM_TRACKING, 60);
    float eye[3], at[3], up[3];
    battle_camera_view(&c, eye, at, up);
    float look[3] = {0, 6, 0};
    /* behind = +z, at the body's distance, level (its pitch is 0) */
    CHECK(fabsf(eye[0]) < 0.01f && fabsf(eye[1] - 6.0f) < 0.01f && fabsf(eye[2] - 12.0f) < 0.01f,
          "Tracking: behind the OKE at its distance (eye %.2f %.2f %.2f)", eye[0], eye[1], eye[2]);
    float f[3] = {at[0] - eye[0], at[1] - eye[1], at[2] - eye[2]}, g[3] = {look[0] - eye[0], look[1] - eye[1], look[2] - eye[2]};
    float cosang = (f[0] * g[0] + f[1] * g[1] + f[2] * g[2]) / (dist3(at, eye) * dist3(look, eye));
    CHECK(cosang > 0.9999f, "Tracking: looks at the OKE's look point (cos %.5f)", cosang);
    CHECK(fabsf(up[1] - 1.0f) < 1e-4f, "Tracking: the view is upright");

    w.held = 0x2000; /* circle: out */
    run(&c, &w, BCAM_TRACKING, 300);
    CHECK(fabsf(c.goal_dist - 150.0f) < 1e-3f, "Tracking: circle zooms out to 150 (%.2f)", c.goal_dist);
    w.held = 0x1000; /* triangle: in */
    run(&c, &w, BCAM_TRACKING, 300);
    CHECK(fabsf(c.goal_dist - 10.0f) < 1e-3f, "Tracking: triangle zooms in to 10 (%.2f)", c.goal_dist);
    w.held = 0x8000; /* square: up */
    run(&c, &w, BCAM_TRACKING, 300);
    CHECK(fabsf(c.height - 100.0f) < 1e-3f, "Tracking: square raises the look point to 100 (%.2f)", c.height);
    w.held = 0x4000;
    run(&c, &w, BCAM_TRACKING, 300);
    CHECK(c.height >= -100.0f - 1e-3f, "Tracking: cross lowers it, not past -100 (%.2f)", c.height);
    /* d-pad up tilts the camera down into the ground: it must stay out */
    w.held = 0x10;
    float lowest = 1e9f;
    for (int i = 0; i < 300; i++) {
        battle_camera_update(&c, &w, BCAM_TRACKING, DT);
        lowest = fminf(lowest, c.eye[1]);
    }
    CHECK(lowest > -0.6f, "Tracking: tilting down keeps the eye out of the ground (lowest %.2f)", lowest);
    w.held = 0;
    run(&c, &w, BCAM_TRACKING, 30);

    /* the settings carry over: a new battle starts at this battle's zoom */
    float kept = c.goal_dist;
    battle_camera_reset(&c, 8);
    run(&c, &w, BCAM_TRACKING, 2);
    CHECK(fabsf(c.goal_dist - kept) < 1e-3f, "Tracking: the next battle keeps the zoom (%.2f, was %.2f)", c.goal_dist,
          kept);
    battle_camera_forget();
    battle_camera_reset(&c, 9);
    run(&c, &w, BCAM_TRACKING, 2);
    CHECK(fabsf(c.goal_dist - 12.0f) < 1e-3f, "Tracking: forgotten, the body's distance again (%.2f)", c.goal_dist);

    /* the next OKE: the view snaps behind it */
    w.watch = 1;
    run(&c, &w, BCAM_TRACKING, 1);
    CHECK(fabsf(c.at[2] - (-200.0f)) < 0.5f && c.eye[2] < -200.0f, "Tracking: switches to the next OKE (eye z %.1f)",
          c.eye[2]);

    /* on hills, the look point and the eye stay above the ground */
    w.ground = hills;
    w.watch = 0;
    put(&w, 0, 0, 40, 10, 90);
    float worst = 1e9f;
    w.held = 0x10;
    for (int i = 0; i < 400; i++) {
        if (i == 200)
            w.held = 0x20;
        battle_camera_update(&c, &w, BCAM_TRACKING, DT);
        worst = fminf(worst, c.eye[1] - hills(NULL, c.eye[0], c.eye[2]));
    }
    CHECK(worst > -0.6f, "Tracking on hills: the eye stays out of the ground (worst %.2f)", worst);
}

static void test_manual(void)
{
    battle_camera_forget();
    BattleCamWorld w = {0};
    w.ground = flat;
    w.pad_on = true;
    put(&w, 0, 0, 0, 0, 0);
    put(&w, 1, 1, 50, 50, 0);
    BattleCamera c;
    battle_camera_reset(&c, 3);
    run(&c, &w, BCAM_MANUAL, 1);
    /* it starts where the view was: (0, 40, 50) looking down -z, 12 degrees down */
    CHECK(fabsf(c.eye[0]) < 0.01f && fabsf(c.eye[1] - 40.0f) < 0.01f && fabsf(c.eye[2] - 50.0f) < 0.01f,
          "Manual: starts at the opening view (eye %.2f %.2f %.2f)", c.eye[0], c.eye[1], c.eye[2]);
    float z0 = c.eye[2];
    w.held = 0x1000; /* triangle: forward (-z here) */
    run(&c, &w, BCAM_MANUAL, 30);
    CHECK(c.eye[2] < z0 - 5.0f, "Manual: triangle flies forward (z %.1f -> %.1f)", z0, c.eye[2]);
    run(&c, &w, BCAM_MANUAL, 2000);
    CHECK(c.at[2] >= -270.0f - 1e-3f && c.at[1] >= -1e-3f, "Manual: stays in the box going forward (%.1f %.1f %.1f)",
          c.at[0], c.at[1], c.at[2]);
    w.held = 0x200; /* R: slide right */
    run(&c, &w, BCAM_MANUAL, 2000);
    CHECK(fabsf(c.at[0]) <= 270.0f + 1e-3f, "Manual: stays in the box sliding (x %.1f)", c.at[0]);
    w.held = 0x8000; /* square: up */
    run(&c, &w, BCAM_MANUAL, 2000);
    CHECK(c.at[1] <= 200.0f + 1e-3f && c.at[1] > 150.0f, "Manual: square climbs to 200 at most (y %.1f)", c.at[1]);
    w.held = 0x80; /* left: turn */
    float yaw0 = c.rot[1];
    run(&c, &w, BCAM_MANUAL, 10);
    CHECK(c.rot[1] > yaw0, "Manual: left turns left (yaw %.3f -> %.3f)", yaw0, c.rot[1]);
    /* the pad off: it holds still */
    w.held = 0x1000;
    w.pad_on = false;
    float e0[3];
    memcpy(e0, c.eye, sizeof e0);
    run(&c, &w, BCAM_MANUAL, 10);
    CHECK(dist3(e0, c.eye) < 1e-6f, "Manual: the pad off, it holds still");
    /* the next battle starts where this one left it */
    w.pad_on = true;
    w.held = 0;
    run(&c, &w, BCAM_MANUAL, 1);
    float keep[3];
    memcpy(keep, c.at, sizeof keep);
    battle_camera_reset(&c, 4);
    run(&c, &w, BCAM_MANUAL, 1);
    CHECK(dist3(keep, c.at) < 0.01f, "Manual: the next battle starts where it was left");
}

static void test_active(void)
{
    battle_camera_forget();
    BattleCamWorld w = {0};
    w.ground = flat;
    w.pad_on = true;
    put(&w, 0, 0, 0, 0, 0);
    put(&w, 1, 0, 30, 10, 0);
    put(&w, 2, 1, 0, -60, 180);
    put(&w, 3, 1, 40, -80, 180);
    BattleCamera c;
    battle_camera_reset(&c, 11);
    /* the countdown: the overview */
    w.countdown = true;
    run(&c, &w, BCAM_ACTIVE, 20);
    CHECK(c.shot == 5, "Active: the overview during the countdown (shot %d)", c.shot);
    w.countdown = false;
    run(&c, &w, BCAM_ACTIVE, 90);
    int cuts = 0, repeats = 0, side = 0, last = c.shot, under = 0;
    float prev_left = c.shot_left;
    for (int i = 0; i < 30 * 60; i++) {
        battle_camera_update(&c, &w, BCAM_ACTIVE, DT);
        if (c.shot_left > prev_left + 0.5f) { /* a new cut */
            cuts++;
            repeats += c.shot == last;
        }
        last = c.shot;
        prev_left = c.shot_left;
        side += c.shot == 3 || c.shot == 4;
        under += c.eye[1] < -0.6f;
    }
    CHECK(cuts >= 18 && cuts <= 20, "Active: a cut every 3 s (%d in 60 s)", cuts);
    CHECK(repeats == 0, "Active: never the same shot twice in a row (%d)", repeats);
    CHECK(side == 0, "Active: no side views without targets");
    CHECK(under == 0, "Active: never under the ground (%d frames)", under);

    /* targets, close together: the side views come in */
    for (int i = 0; i < 4; i++)
        w.oke[i].target = i < 2 ? 2 : 0;
    int seen[6] = {0};
    for (int i = 0; i < 30 * 120; i++) {
        battle_camera_update(&c, &w, BCAM_ACTIVE, DT);
        seen[c.shot]++;
        under += c.eye[1] < -0.6f;
    }
    CHECK(seen[0] && seen[1] && seen[2] && seen[3] && seen[4] && !seen[5],
          "Active: with targets every shot 0-4 shows (%d %d %d %d %d, %d)", seen[0], seen[1], seen[2], seen[3],
          seen[4], seen[5]);
    CHECK(under == 0, "Active: still never under the ground");

    /* circle cuts at once; the d-pad turns the view up to 60 degrees */
    int before = c.shot;
    w.pressed = 0x2000;
    battle_camera_update(&c, &w, BCAM_ACTIVE, DT);
    w.pressed = 0;
    CHECK(c.shot != before && c.shot_left > 2.9f, "Active: circle cuts at once (%d -> %d)", before, c.shot);
    w.held = 0x80;
    run(&c, &w, BCAM_ACTIVE, 60);
    CHECK(fabsf(c.view_off[1] - 60.0f * 0.017453292f) < 1e-4f, "Active: left turns the view, 60 degrees at most (%.3f)",
          c.view_off[1]);
    w.held = 0;
    /* START's pause: no cuts */
    w.paused = true;
    float left = c.shot_left;
    int shot = c.shot;
    run(&c, &w, BCAM_ACTIVE, 200);
    CHECK(c.shot == shot && c.shot_left == left, "Active: START's pause holds the cut");
    w.paused = false;
    /* an OKE in a shot goes down: cut within a second */
    run(&c, &w, BCAM_ACTIVE, 1);
    int s = c.subject;
    if (s >= 0) {
        w.oke[s].alive = false;
        run(&c, &w, BCAM_ACTIVE, 2);
        CHECK(c.shot_left <= 1.0f, "Active: the OKE in the shot went down, cut in a second (%.2f)", c.shot_left);
        w.oke[s].alive = true;
    }
}

/* CBattleScene's cameras: CCameraPerspective's own 30 degree field of view
 * (0x3f05f92d radians, FUN_08b08708), near 5 and far 10000 (FUN_08b086dc / ec). */
static void test_lens(void)
{
    CHECK(BCAM_FOV_DEG == 30.0f, "field of view %g, the game's is 30", (double)BCAM_FOV_DEG);
    CHECK(BCAM_NEAR == 5.0f && BCAM_FAR == 10000.0f, "near %g far %g, the game's are 5 and 10000",
          (double)BCAM_NEAR, (double)BCAM_FAR);
}

static void test_rc(void)
{
    battle_camera_forget();
    BattleCamWorld w = {0};
    w.ground = flat;
    put(&w, 0, 0, 0, 0, 0); /* facing -z */
    put(&w, 1, 1, 0, -200, 180);
    w.rc_dist[0] = 100.0f;
    w.rc_dist[1] = 50.0f;
    w.rc_dist[2] = 15.0f;
    w.rc_turn[0] = 180.0f;
    w.rc_turn[2] = 90.0f;
    w.rc_turn[3] = 270.0f;
    BattleCamera c;
    battle_camera_reset(&c, 7);
    battle_camera_rc_update(&c, &w, DT);
    float look[3] = {0, 6, 0};
    float d = dist3(c.eye, look);
    CHECK(fabsf(d - 12.0f) < 0.01f && c.eye[2] > 11.0f,
          "RC: starts behind the OKE at its body's distance (eye %.2f %.2f %.2f, %.2f away)", c.eye[0], c.eye[1],
          c.eye[2], d);
    for (int i = 0; i < 90; i++) {
        w.oke[0].pos[0] += 0.5f; /* walks across */
        battle_camera_rc_update(&c, &w, DT);
    }
    CHECK(fabsf(c.at[0] - w.oke[0].pos[0]) < 1.0f, "RC: follows the OKE (at x %.2f, OKE x %.2f)", c.at[0],
          w.oke[0].pos[0]);
    battle_camera_rc_chip(&c, &w, 0, 1); /* from the front, zoom 1 */
    for (int i = 0; i < 120; i++)
        battle_camera_rc_update(&c, &w, DT);
    CHECK(fabsf(c.goal_dist - 50.0f) < 1e-3f && c.eye[2] < -40.0f,
          "RC: Change Camera View 0 zoom 1 orbits to the front at 50 (dist %.2f, eye z %.2f)", c.goal_dist,
          c.eye[2]);
    battle_camera_rc_chip(&c, &w, 1, 2); /* back to the plain chase */
    CHECK(c.rc_view == -1 && fabsf(c.goal_dist - 12.0f) < 1e-3f,
          "RC: view 1 zoom 2 is the plain chase again (view %d, dist %.2f)", c.rc_view, c.goal_dist);

    /* The view turns to the lock (+0x9f74), not to the enemy Attack picked (+0x9f78):
     * a far attack at a close enemy with no lock keeps the view at the body's pitch
     * (the owner's Story mission 1 report: it tipped down to the floor). */
    battle_camera_forget();
    put(&w, 1, 1, 0, -4, 180); /* an enemy right in front, low */
    w.oke[1].pos[1] = 0.5f;
    w.oke[0].pitch = -0.15f;
    w.oke[0].target = 1; /* a far attack picked it */
    battle_camera_reset(&c, 7);
    for (int i = 0; i < 90; i++)
        battle_camera_rc_update(&c, &w, DT);
    CHECK(fabsf(c.rot[0] - -0.15f) < 1e-3f && c.partner == -1,
          "RC: no lock, the view keeps the body's pitch after an attack (pitch %.3f, partner %d)", c.rot[0],
          c.partner);
    w.oke[0].lock = 1; /* a Lock On chip locks it */
    for (int i = 0; i < 300; i++)
        battle_camera_rc_update(&c, &w, DT);
    CHECK(c.partner == 1 && c.rot[0] < -0.3f && c.rot[0] > -0.15f - 1.0472f - 1e-3f,
          "RC: with a lock the view pitches down to it, at most 60 degrees more (pitch %.3f)", c.rot[0]);
    w.oke[0].lock = -1;
    for (int i = 0; i < 300; i++)
        battle_camera_rc_update(&c, &w, DT);
    CHECK(fabsf(c.rot[0] - -0.15f) < 0.01f, "RC: the lock gone, the view eases back (pitch %.3f)", c.rot[0]);

    /* Change Camera View 6 (FUN_0886bf94 / FUN_0886c178): the OKE and its lock both in
     * the picture, the eye across the line between them, looking at the middle. */
    battle_camera_forget();
    put(&w, 0, 0, 0, 0, 0);
    put(&w, 1, 1, 0, -100, 180);
    w.oke[0].lock = 1;
    w.rc_fit[0] = 2.0f;
    w.rc_fit[1] = 1.6f;
    w.rc_fit[2] = 1.2f;
    battle_camera_reset(&c, 7);
    battle_camera_rc_update(&c, &w, DT);
    battle_camera_rc_chip(&c, &w, 6, 1);
    for (int i = 0; i < 120; i++)
        battle_camera_rc_update(&c, &w, DT);
    {
        /* 100 apart x 1.6 / 2 / (tan 15 x 480 / 272) */
        float want = 100.0f * 1.6f * 0.5f / (tanf(15.0f * 0.017453292f) * (480.0f / 272.0f));
        float e[3], at6[3], up[3];
        battle_camera_view(&c, e, at6, up);
        float sx0, sy0, sx1, sy1;
        bool in0 = bcam_project(e, at6, up, w.oke[0].pos, &sx0, &sy0);
        bool in1 = bcam_project(e, at6, up, w.oke[1].pos, &sx1, &sy1);
        CHECK(c.rc_view == 6 && c.look_at && fabsf(c.dist - want) < 0.5f && fabsf(c.at[2] - -50.0f) < 0.5f &&
                  fabsf(c.at[1] - (0.0f + 2.0f)) < 0.5f && fabsf(e[2] - c.at[2]) < 1.0f && fabsf(e[0]) > want * 0.9f,
              "RC: view 6 frames the OKE and its lock from the side (dist %.2f, want %.2f, at %.2f %.2f %.2f, "
              "eye %.2f %.2f %.2f)", c.dist, want, c.at[0], c.at[1], c.at[2], e[0], e[1], e[2]);
        CHECK(in0 && in1 && sx0 > 0 && sx0 < 480 && sx1 > 0 && sx1 < 480,
              "RC: view 6 has both OKEs on screen (x %.0f and %.0f)", sx0, sx1);
    }
    w.oke[0].lock = -1; /* no lock: a point 100 ahead; far 300 apart would be 40+ */
    for (int i = 0; i < 120; i++)
        battle_camera_rc_update(&c, &w, DT);
    CHECK(fabsf(c.at[2] - -50.0f) < 0.5f, "RC: view 6 without a lock frames 100 ahead (at z %.2f)", c.at[2]);

    /* View 5 (FUN_0886ffe8 with FUN_0883fb3c): with the gun sight on, the view looks at
     * the sight's aim point from behind bone 0, on the far side from the point. */
    battle_camera_rc_chip(&c, &w, 5, 1);
    w.oke[0].sight = true;
    w.oke[0].sight_pt[0] = 30.0f;
    w.oke[0].sight_pt[1] = 4.0f;
    w.oke[0].sight_pt[2] = -40.0f;
    for (int i = 0; i < 120; i++)
        battle_camera_rc_update(&c, &w, DT);
    {
        float e[3], at5[3], up[3];
        battle_camera_view(&c, e, at5, up);
        float to_pt[3] = {30.0f - e[0], 0.0f, -40.0f - e[2]}, to_oke[3] = {-e[0], 0.0f, -e[2]};
        float cosang = (to_pt[0] * to_oke[0] + to_pt[2] * to_oke[2]) /
                       (sqrtf(to_pt[0] * to_pt[0] + to_pt[2] * to_pt[2]) * sqrtf(to_oke[0] * to_oke[0] + to_oke[2] * to_oke[2]));
        CHECK(c.rc_view == 5 && c.look_at && dist3(at5, w.oke[0].sight_pt) < 0.5f && e[0] < 0.0f && e[2] > 0.0f &&
                  cosang > 0.95f,
              "RC: view 5 looks at the sight's point past the OKE (eye %.2f %.2f %.2f, at %.2f %.2f %.2f)", e[0], e[1],
              e[2], at5[0], at5[1], at5[2]);
    }
    w.oke[0].updated = false; /* blown up: the chase even with the sight on */
    for (int i = 0; i < 120; i++)
        battle_camera_rc_update(&c, &w, DT);
    CHECK(!c.look_at, "RC: view 5 needs the OKE still updated (+0xb6a8)");
    w.oke[0].updated = true;
    w.oke[0].sight = false; /* no sight: the chase */
    for (int i = 0; i < 120; i++)
        battle_camera_rc_update(&c, &w, DT);
    CHECK(!c.look_at && fabsf(c.at[1] - 6.0f) < 0.5f, "RC: view 5 without a sight is the chase (at y %.2f)", c.at[1]);

    float eye[3] = {0, 10, 10}, at[3] = {0, 10, 0};
    battle_camera_pull_back(eye, at, BCAM_NEAR);
    CHECK(fabsf(eye[2] - 15.0f) < 1e-4f && fabsf(at[2] - 5.0f) < 1e-4f && fabsf(eye[1] - 10.0f) < 1e-4f,
          "pull back: the eye moves 5 back along the line of sight (eye z %.2f)", eye[2]);
}


/* The replay camera (CReplayCamera): each frame type films its OKE from where its
 * code puts the eye; the frame's end and circle hand over to Active's cuts. */
static uint32_t frame_word(int type, int p0, int p1, int p2, int len, int row)
{
    return 0x80000000u | ((uint32_t)row << 25) | ((uint32_t)len << 16) | (uint32_t)type | ((uint32_t)p0 << 4) |
           ((uint32_t)p1 << 8) | ((uint32_t)p2 << 12);
}

static void test_replay(void)
{
    BattleCamWorld w;
    memset(&w, 0, sizeof w);
    w.ground = flat;
    put(&w, 0, 0, 0.0f, 0.0f, 0.0f);
    put(&w, 1, 1, 0.0f, -80.0f, 180.0f);
    for (int i = 0; i < 2; i++)
        memcpy(w.oke[i].aim, w.oke[i].fwd, sizeof w.oke[i].aim);
    w.replay = true;
    w.second = 1;
    for (int type = 0; type < 5; type++) {
        BattleCamera c;
        battle_camera_reset(&c, 7);
        w.frame = frame_word(type, 0, 0, 0, 5, 0);
        w.frame_start = 1;
        run(&c, &w, BCAM_ACTIVE, 30);
        float eye[3], at[3], up[3];
        battle_camera_view(&c, eye, at, up);
        bool finite = isfinite(eye[0]) && isfinite(eye[1]) && isfinite(eye[2]);
        CHECK(finite && c.rp.word == w.frame && !c.rp.active, "replay type %d: plays the frame", type);
        CHECK(eye[1] > -0.5f, "replay type %d: the eye stays over the ground (%.2f)", type, eye[1]);
        float d = dist3(eye, w.oke[0].pos);
        CHECK(d > 5.0f && d < 400.0f, "replay type %d: the OKE in range (%.1f)", type, d);
        if (verbose)
            printf("type %d: eye %.1f %.1f %.1f\n", type, eye[0], eye[1], eye[2]);
    }
    /* Circle OKE, distance 0: closes in from 100 at 20 a second, not under the body's 12 */
    BattleCamera c;
    battle_camera_reset(&c, 7);
    w.frame = frame_word(0, 2, 0, 2, 10, 0);
    run(&c, &w, BCAM_ACTIVE, 31);
    CHECK(fabsf(c.rp.dist - 80.0f) < 0.5f, "replay Circle OKE: 20 closer after a second (%.2f)", c.rp.dist);
    run(&c, &w, BCAM_ACTIVE, 150);
    CHECK(fabsf(c.rp.dist - 12.0f) < 0.01f, "replay Circle OKE: held at the body's distance (%.2f)", c.rp.dist);
    /* no frame: an Active cut of 3 s */
    w.frame = 0;
    w.second = 20;
    run(&c, &w, BCAM_ACTIVE, 1);
    CHECK(c.rp.active && c.shot_left > 2.5f, "replay: a second without a frame runs a cut (%.2f s)", c.shot_left);
    /* past the record's end the view holds */
    w.past_end = true;
    float e0[3];
    memcpy(e0, c.eye, sizeof e0);
    run(&c, &w, BCAM_ACTIVE, 10);
    CHECK(dist3(e0, c.eye) < 1e-6f, "replay: past the end the view holds");
}

/* bcam_project (the HUD marks: badges, lock-on, gun sight) lands where the 3D view
 * draw_scene3d sets up (sceGumLookAt + sceGumPerspective) puts the same point, for a
 * tilted camera too. It used a 55 degree lens and a world-up camera before, so the
 * marks sat between the OKE and the screen's centre. */
static void apply(const ScePspFMatrix4 *m, const float in[4], float out[4])
{
    for (int r = 0; r < 4; r++)
        out[r] = m->m[r] * in[0] + m->m[4 + r] * in[1] + m->m[8 + r] * in[2] + m->m[12 + r] * in[3];
}

static void test_project(void)
{
    static ScePspFMatrix4 stack[4];
    sceGumSetMatrixStack(stack, 1, 1, 1, 1);
    const float eyes[3][3] = {{0, 20, 50}, {30, 12, -40}, {-15, 40, 10}};
    const float ats[3][3] = {{0, 5, 0}, {0, 8, 0}, {5, 0, -30}};
    const float ups[3][3] = {{0, 1, 0}, {0.17f, 0.98f, 0}, {0, 0.94f, 0.34f}};
    const float pts[4][3] = {{0, 5, 0}, {12, 9, -6}, {-20, 0, 8}, {6, 15, 20}};
    float worst = 0.0f;
    int n = 0;
    for (int c = 0; c < 3; c++) {
        sceGumMatrixMode(GU_PROJECTION);
        sceGumLoadIdentity();
        sceGumPerspective(BCAM_FOV_DEG, BCAM_ASPECT, BCAM_NEAR, BCAM_FAR);
        sceGumMatrixMode(GU_VIEW);
        sceGumLoadIdentity();
        ScePspFVector3 e = {eyes[c][0], eyes[c][1], eyes[c][2]}, a = {ats[c][0], ats[c][1], ats[c][2]},
                       u = {ups[c][0], ups[c][1], ups[c][2]};
        sceGumLookAt(&e, &a, &u);
        for (int k = 0; k < 4; k++) {
            float w[4] = {pts[k][0], pts[k][1], pts[k][2], 1.0f}, v[4], clip[4];
            apply(&stack[1], w, v);
            apply(&stack[0], v, clip);
            float sx, sy;
            bool ok = bcam_project(eyes[c], ats[c], ups[c], pts[k], &sx, &sy);
            if (!ok || clip[3] <= 0.0f) {
                CHECK(!ok && clip[3] <= 1.0f, "project: camera %d point %d is behind in both", c, k);
                continue;
            }
            float gx = 240.0f + clip[0] / clip[3] * 240.0f, gy = 136.0f - clip[1] / clip[3] * 136.0f;
            float d = fmaxf(fabsf(gx - sx), fabsf(gy - sy));
            worst = fmaxf(worst, d);
            n++;
        }
    }
    CHECK(n >= 8 && worst < 0.05f, "project: %d points match the 3D view within %.4f pixels", n, worst);
}

int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-v"))
            verbose = 1;
    test_lens();
    test_tracking();
    test_manual();
    test_active();
    test_rc();
    test_replay();
    test_project();
    printf(failures ? "FAILED\n" : "OK\n");
    return failures ? 1 : 0;
}
