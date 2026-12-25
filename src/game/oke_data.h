/* A body file kept whole, as the game holds it while OKE EDIT works on it: the OKE data
 * object at COkeEdit +0x74B50 (ctor FUN_0885b4f4 / FUN_0885b590). It is read from the
 * body text file (FUN_0885bd14) and written back out by OKE EDIT's WRITE (FUN_0885baa4).
 * See oke_data.c. */
#ifndef GAME_OKE_DATA_H
#define GAME_OKE_DATA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OKE_DATA_CENTERS 0x18
#define OKE_DATA_SYMMETRY 8
#define OKE_DATA_ATTACKS 4
#define OKE_DATA_EARTHS 4
#define OKE_DATA_PARTS 0x20
#define OKE_DATA_WEAPON2 6
#define OKE_DATA_BOXES 0x20
#define OKE_DATA_POSES 0x200
#define OKE_DATA_POSE_BONES 0x20
#define OKE_DATA_SCRIPTS 0x100
#define OKE_DATA_COMMANDS 0x30

/* !BODY (+0x40, ctor FUN_0885a1c8) */
typedef struct OkeDataBody {
    int n_parts;                     /* +0 */
    int turret;                      /* +4, -1 */
    int body_bone;                   /* +8, 0 */
    int center[OKE_DATA_CENTERS];    /* +0xC, -1 */
    int symmetry[OKE_DATA_SYMMETRY][2]; /* +0x6C, -1 */
    struct { int id; float v[6]; } attack[OKE_DATA_ATTACKS];          /* +0xB0, 0x30 each */
    struct { int id; float v[3]; } earth[OKE_DATA_EARTHS];            /* +0x170, 0x20 each */
    struct { int parent, part; float v[9]; } parts[OKE_DATA_PARTS];   /* +0x1F0, 0x30 each */
    struct { int a, b; float v[6]; } weapon2[OKE_DATA_WEAPON2];       /* +0x7F0, 0x30 each */
    struct { int a, b; float v[6]; } box[OKE_DATA_BOXES];             /* +0x910, 0x30 each */
} OkeDataBody;

/* !POSE (+0xF60, 0x240 each, ctor FUN_0885ab9c) */
typedef struct OkeDataPose {
    int n_bones;                       /* +0: the number of ROTATE lines read */
    float translate[3];                /* +0x10 */
    float rotate[OKE_DATA_POSE_BONES][3]; /* +0x20, 0x10 each */
    bool flag[OKE_DATA_POSE_BONES];    /* +0x220 */
} OkeDataPose;

/* !SCRIPT (+0x48F60, 0x184 each): COMMAND's four shorts */
typedef struct OkeDataScript {
    int n;
    int16_t cmd[OKE_DATA_COMMANDS][4];
} OkeDataScript;

typedef struct OkeData {
    int body, pattern;           /* +4, +8 */
    uint32_t main, accent;       /* +0xC, +0x10 */
    int specular;                /* +0x14 */
    int weapons[5];              /* +0x2C */
    OkeDataBody b;
    OkeDataPose pose[OKE_DATA_POSES];
    OkeDataScript script[OKE_DATA_SCRIPTS];
} OkeData;

/* FUN_0885b590: the paint and weapons given, everything else at the ctors' values. */
void oke_data_reset(OkeData *d, int body, int pattern, uint32_t main, uint32_t accent, int specular,
                    const int weapons[5]);
/* FUN_0885bd14 on a NUL-ended text (its lines end in "\n"; the text is changed). */
void oke_data_parse(OkeData *d, char *text);
/* FUN_0885baa4's text: returns a buffer to SDL_free and its length in *len. */
char *oke_data_write(const OkeData *d, size_t *len);

#endif
