/* See match_export.h. Hand-written from CExportMatchData (header ctor FUN_088ececc,
 * build FUN_088ed05c, check FUN_088ecf68), CExportMatchDataInfo (ctor FUN_088ed400,
 * Export FUN_088ed74c, IsValid FUN_088ed4f0, card count FUN_088edaf4, Import
 * FUN_088ee494), CExportMatchData::Import (FUN_088edd74, decrypt FUN_088ee3d0) and
 * CExportRatingData (FUN_088eeadc .. FUN_088ef14c). */
#include "match_export.h"

#include <string.h>

#include <SDL3/SDL.h>

#include "blowfish.h"
#include "gamedata.h"
#include "savedata.h"

/* ---- the Match Card (CMatchMakeDataBase, 0x394 bytes) ---- */
#define C_STATUS 0x000
#define C_NAME 0x004       /* 12 characters + NUL */
#define C_ENTRIES 0x020
#define C_ENTRY 0x024      /* 16 x 0x1C: +0 team, +4 a 16-byte id, +0x14 rating, +0x18 flag (-1 none) */
#define ENTRY_SIZE 0x1C
#define C_ORDER 0x1E4      /* 16 words: the battle order (entry numbers) */
#define C_STYLE 0x224
#define C_REG 0x228        /* CRegulationDataBase, 0xE8 bytes */
#define REG_SIZE 0xE8
#define C_STAGES 0x310     /* 25 words */
#define STAGES 25
#define C_FIXED 0x374
#define C_SEED 0x378
#define C_ID 0x37C         /* 16 bytes */
#define C_RATED 0x38C      /* FUN_08946600 / FUN_08946608 */
#define C_RESULTS 0x390
#define ID_SIZE 0x10

/* ---- CExportMatchData's header (0x148 bytes) ---- */
#define EMD_MAGIC 0x444D4543u /* "CEMD" */
#define H_SIZE 0x148
#define H_VERSION 0x08
#define H_TYPE 0x10        /* 0 plain, 1 encrypted */
#define H_14 0x14
#define H_NAME 0x18        /* 0x1C bytes */
#define H_TEAMS 0x34
#define H_OKES 0x38
#define H_STYLE 0x3C
#define H_REG 0x40
/* ---- CExportMatchDataInfo (0x40EB0 bytes, after the header) ---- */
#define I_MARK 0x00000     /* 0x20, then 0x1C zero bytes */
#define I_NAME 0x00020
#define I_TEAMS 0x0003C
#define I_OKES 0x00040
#define I_IDS 0x00044      /* 16 x 16 bytes */
#define I_TEAM 0x00144     /* 16 team cards */
#define I_OKE 0x03544      /* 32 OKE cards */
#define I_STYLE 0x40D44
#define I_REG 0x40D48
#define I_STAGES 0x40E30
#define I_FIXED 0x40E94
#define I_SEED 0x40E98
#define I_ID 0x40E9C
#define I_RATED 0x40EAC
#define INFO_SIZE 0x40EB0
_Static_assert(H_SIZE + INFO_SIZE == MATCH_FILE_SIZE, "CExportMatchData layout");
_Static_assert(I_OKE + SAVE_CARDS * sizeof(OkeDataBase) == I_STYLE, "CExportMatchDataInfo layout");

/* ---- CExportRatingData (header 0x28 + body 0x1B8) ---- */
#define ERD_MAGIC 0x44524543u /* "CERD" */
#define R_HEADER 0x28
#define R_BODY_SIZE 0x1B8
#define B_ID 0x20
#define B_COUNT 0x30
#define B_ENTRY 0x34       /* 16 x 0x18: id, +0x10 the entry's rating, +0x14 the team's */
#define B_ENTRY_SIZE 0x18
_Static_assert(R_HEADER + R_BODY_SIZE == RATE_FILE_SIZE, "CExportRatingData layout");

/* ---- the team card ---- */
#define T_MEMBER 0x290     /* 3 x 0x30, +0x20 the OKE card */
#define T_RATING 0x338     /* FUN_08ad34b4 */
#define INSTALLED 3        /* FUN_089eea20(.., 3) */

#define OKE_WEIGHTS 0x004181D0u /* 0x08c1c1d0: a signed byte per body type, 0x25 (FUN_089f3e90) */
#define BODY_TYPES 0x25

static int32_t rd(const uint8_t *p)
{
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}

static void wr(uint8_t *p, int32_t v)
{
    memcpy(p, &v, 4);
}

static bool id_zero(const uint8_t *id)
{
    static const uint8_t zero[ID_SIZE];
    return !memcmp(id, zero, ID_SIZE);
}

uint8_t *match_card(int i)
{
    return g_save.battle + MATCH_CARD_BASE + MATCH_CARD_SIZE * i;
}

int match_cards_used(void)
{
    int n = 0;
    for (int i = 0; i < MATCH_CARDS; i++)
        n += rd(match_card(i) + C_STATUS) != 0;
    return n;
}

static int teams_used(void)
{
    int n = 0;
    for (int t = 0; t < SAVE_TEAMS; t++)
        n += savedata_team_status(t) != 0;
    return n;
}

static int cards_used(void)
{
    int n = 0;
    for (int c = 0; c < SAVE_CARDS; c++)
        n += rd(g_save.db.card[c].header) != 0;
    return n;
}

static int member(const uint8_t *team, int m)
{
    return rd(team + T_MEMBER + 0x30 * m + 0x20);
}

static void set_member(uint8_t *team, int m, int card)
{
    wr(team + T_MEMBER + 0x30 * m + 0x20, card);
}

/* The version the save manager gives types 7 and 8 (FUN_08ab9428): "0.0.44", 8 bytes. */
static void put_version(uint8_t *p)
{
    memset(p, 0, 8);
    memcpy(p, SAVE_VERSION, strlen(SAVE_VERSION));
}

static bool version_ok(const uint8_t *p)
{
    char v[8] = {0};
    memcpy(v, SAVE_VERSION, strlen(SAVE_VERSION));
    return !strncmp((const char *)p, v, 8);
}

/* FUN_089f3e90 on a card's body type (hardware +0x240, FUN_089ed210). */
static int oke_weight(const OkeDataBase *c)
{
    int32_t body;
    memcpy(&body, c->hardware + 0x240, 4);
    if (body < 0 || body >= BODY_TYPES)
        return 0;
    uint32_t a = OKE_WEIGHTS + (uint32_t)body;
    uint32_t w = gamedata_word(a & ~3u, 0x01010101u);
    return (int)(int8_t)(w >> (8 * (a & 3)));
}

/* CMatchMakeDataBase's ctor (FUN_08945aac): the card a slot holds before it is made. */
void match_card_defaults(uint8_t *c)
{
    memset(c, 0, MATCH_CARD_SIZE);
    for (int e = 0; e < 16; e++) {
        wr(c + C_ENTRY + ENTRY_SIZE * e, -1);
        wr(c + C_ENTRY + ENTRY_SIZE * e + 0x18, -1);
        wr(c + C_ORDER + 4 * e, -1);
    }
    uint8_t *r = c + C_REG;
    float f;
    f = 540.0f, memcpy(r + 0x04, &f, 4);
    f = 30.0f, memcpy(r + 0x08, &f, 4);
    f = 1.0f, memcpy(r + 0x0C, &f, 4);
    wr(r + 0x10, 1);
    for (int d = 0; d < 4; d++)
        wr(r + 0x18 + 4 * d, 1);
    memset(r + 0x34, 1, 0x25);
    memset(r + 0x59, 1, 0x3C);
    memset(r + 0x95, 1, 0xB);
    memset(r + 0xA0, 1, 8);
    memset(r + 0xA8, 1, 0x36);
    memset(r + 0xDE, 1, 2);
    wr(r + 0xE0, 3);
    wr(r + 0xE4, 0x19);
    wr(c + C_RATED, -1);
}

static int entries(const uint8_t *c)
{
    return SDL_clamp(rd(c + C_ENTRIES), 0, 16);
}

/* FUN_08945a44 on entry e: its team card, NULL when the index is out of range. */
static uint8_t *entry_team(const uint8_t *c, int e)
{
    int t = rd(c + C_ENTRY + ENTRY_SIZE * e);
    return t >= 0 && t < SAVE_TEAMS ? g_save.db.team[t] : NULL;
}

/* ---- export ---- */

/* FUN_088edaf4: the different OKE cards in use the info's teams point at. */
static int info_distinct(const uint8_t *info)
{
    bool seen[SAVE_CARDS] = {false};
    int n = 0, teams = rd(info + I_TEAMS);
    for (int t = 0; t < teams && t < 16; t++) {
        const uint8_t *team = info + I_TEAM + TEAM_CARD_SIZE * t;
        if (!rd(team))
            continue;
        for (int m = 0; m < TEAM_MEMBERS; m++) {
            int k = member(team, m);
            if (k >= 0 && k < SAVE_CARDS && !seen[k]) {
                seen[k] = true;
                n += rd(info + I_OKE + (uint32_t)k * sizeof(OkeDataBase)) != 0;
            }
        }
    }
    return n;
}

/* CExportMatchDataInfo::IsValid (FUN_088ed4f0). Logs the check that fails. */
#define REFUSE(...)                                  \
    do {                                             \
        SDL_Log("[match] refused: " __VA_ARGS__);    \
        return false;                                \
    } while (0)
static bool info_valid(const uint8_t *info)
{
    uint32_t teams = (uint32_t)rd(info + I_TEAMS), okes = (uint32_t)rd(info + I_OKES);
    int style = rd(info + I_STYLE), rated = rd(info + I_RATED);
    if (rd(info + I_MARK) != 0x20 || teams < 2 || teams > 16 || okes == 0 || okes > 32)
        REFUSE("%u teams, %u OKE cards (2-16 teams, 1-32 cards)", teams, okes);
    if ((int)okes != info_distinct(info))
        REFUSE("%u OKE cards but the teams use %d in-use cards", okes, info_distinct(info));
    if (style < 0 || style > 2)
        REFUSE("match style %d", style);
    if ((rated == 1 && id_zero(info + I_ID)) || (rated != 0 && rated != 1))
        REFUSE("rated flag %d / card id", rated);
    for (uint32_t t = 0; t < teams; t++) {
        const uint8_t *team = info + I_TEAM + TEAM_CARD_SIZE * t;
        if (!rd(team))
            REFUSE("team %u (\"%.24s\") is unused", t + 1, (const char *)team + 0x250);
        if (rated == 1 && id_zero(info + I_IDS + ID_SIZE * t))
            REFUSE("team %u has no id", t + 1);
        int members = 0, weight = 0;
        for (int m = 0; m < TEAM_MEMBERS; m++) {
            int k = member(team, m);
            if (k < 0 || k >= SAVE_CARDS)
                continue;
            const OkeDataBase *oke = (const OkeDataBase *)(info + I_OKE + (uint32_t)k * sizeof(OkeDataBase));
            members++;
            if (!rd(oke->header))
                REFUSE("team %u (\"%.24s\") member %d is on an empty OKE card", t + 1,
                       (const char *)team + 0x250, m + 1);
            weight += oke_weight(oke);
        }
        if (members < 1 || weight < 1 || weight > 3)
            REFUSE("team %u (\"%.24s\"): %d members, OKE weight %d (needs 1-3)", t + 1,
                   (const char *)team + 0x250, members, weight);
    }
    return true;
}

/* FUN_088ed268: the different OKE cards in use the card's teams point at. */
static int card_distinct(const uint8_t *c)
{
    bool seen[SAVE_CARDS] = {false};
    int n = 0;
    for (int e = 0; e < entries(c); e++) {
        const uint8_t *team = entry_team(c, e);
        if (!team || !rd(team))
            continue;
        for (int m = 0; m < TEAM_MEMBERS; m++) {
            int k = member(team, m);
            if (k >= 0 && k < SAVE_CARDS && !seen[k]) {
                seen[k] = true;
                n += rd(g_save.db.card[k].header) != 0;
            }
        }
    }
    return n;
}

bool match_export_header_ok(const uint8_t *file, size_t size, int *teams, int *okes)
{
    if (!file || size < H_SIZE)
        return false;
    uint32_t nt = (uint32_t)rd(file + H_TEAMS), no = (uint32_t)rd(file + H_OKES);
    int type = rd(file + H_TYPE), x14 = rd(file + H_14), style = rd(file + H_STYLE);
    bool ok = (uint32_t)rd(file) == EMD_MAGIC && rd(file + 4) == H_SIZE && version_ok(file + H_VERSION) &&
              type >= 0 && type < 2 && (x14 == 0 || x14 == 1) && nt > 1 && nt < 17 && no != 0 && no < 33 &&
              style >= 0 && style < 3;
    if (ok && teams)
        *teams = (int)nt;
    if (ok && okes)
        *okes = (int)no;
    return ok;
}

/* CExportMatchData::IsValid (FUN_088edc68): the header, and a plain file's info. */
static bool file_valid(const uint8_t *file, size_t size)
{
    if (size != MATCH_FILE_SIZE || !match_export_header_ok(file, size, NULL, NULL)) {
        SDL_Log("[match] refused: header (%u bytes; %d teams, %d OKE cards, style %d)", (unsigned)size,
                size >= H_SIZE ? rd(file + H_TEAMS) : -1, size >= H_SIZE ? rd(file + H_OKES) : -1,
                size >= H_SIZE ? rd(file + H_STYLE) : -1);
        return false;
    }
    return rd(file + H_TYPE) == 1 || info_valid(file + H_SIZE);
}

bool match_export_build(int card, uint8_t out[MATCH_FILE_SIZE])
{
    if (card < 0 || card >= MATCH_CARDS)
        return false;
    const uint8_t *c = match_card(card);
    memset(out, 0, MATCH_FILE_SIZE);
    /* the header (FUN_088ececc, FUN_088ed05c) */
    wr(out, (int32_t)EMD_MAGIC);
    wr(out + 4, H_SIZE);
    put_version(out + H_VERSION);
    wr(out + H_TYPE, 0);
    wr(out + H_14, 0);
    memcpy(out + H_NAME, c + C_NAME, 13);
    out[H_NAME + 12] = 0;
    int teams = entries(c);
    wr(out + H_TEAMS, teams);
    wr(out + H_OKES, card_distinct(c));
    wr(out + H_STYLE, rd(c + C_STYLE));
    memcpy(out + H_REG, c + C_REG, REG_SIZE);
    /* the info (FUN_088ed400, FUN_088ed74c): teams in battle order, each OKE card once */
    uint8_t *info = out + H_SIZE;
    wr(info + I_MARK, 0x20);
    memcpy(info + I_NAME, c + C_NAME, 13);
    info[I_NAME + 12] = 0;
    wr(info + I_TEAMS, teams);
    int map[SAVE_CARDS], okes = 0;
    for (int k = 0; k < teams; k++) {
        int e = rd(c + C_ORDER + 4 * k);
        const uint8_t *src = e >= 0 && e < 16 ? entry_team(c, e) : NULL;
        if (!src)
            return false; /* the game asserts here */
        uint8_t *team = info + I_TEAM + TEAM_CARD_SIZE * k;
        memcpy(team, src, TEAM_CARD_SIZE);
        for (int m = 0; m < TEAM_MEMBERS; m++) {
            int from = member(src, m);
            if (from < 0 || from >= SAVE_CARDS)
                continue; /* kept as it is */
            int slot = okes;
            for (int j = 0; j < okes; j++)
                if (map[j] == from)
                    slot = j;
            if (slot == okes) {
                memcpy(info + I_OKE + (uint32_t)okes * sizeof(OkeDataBase), &g_save.db.card[from], sizeof(OkeDataBase));
                map[okes++] = from;
            }
            set_member(team, m, slot);
        }
    }
    wr(info + I_OKES, okes);
    wr(info + I_STYLE, rd(c + C_STYLE));
    memcpy(info + I_REG, c + C_REG, REG_SIZE);
    for (int s = 0; s < STAGES; s++)
        wr(info + I_STAGES + 4 * s, rd(c + C_STAGES + 4 * s));
    wr(info + I_FIXED, rd(c + C_FIXED));
    wr(info + I_SEED, rd(c + C_SEED));
    /* +0x40E9C: FUN_088ecdcc swaps in a zero id; +0x40EAC 0 (not rated) */
    wr(info + I_RATED, 0);
    bool ok = file_valid(out, MATCH_FILE_SIZE);
    SDL_Log("[match] card %d exported: %d teams, %d OKE cards, %s", card + 1, teams, okes, ok ? "valid" : "refused");
    return ok;
}

int match_export_room(const uint8_t *file)
{
    if (!file_valid(file, MATCH_FILE_SIZE))
        return -1; /* FUN_0895bbd8 only checks a valid file */
    if (match_cards_used() + 1 > MATCH_CARDS)
        return 0x22;
    if (teams_used() + rd(file + H_TEAMS) > SAVE_TEAMS)
        return 0x23;
    if (cards_used() + rd(file + H_OKES) > SAVE_CARDS)
        return 0x24;
    return -1;
}

/* SetEntry (FUN_08946860) adding team `t` at the end. */
static void add_entry(uint8_t *c, int t)
{
    int n = entries(c);
    if (n >= 16)
        return;
    wr(c + C_ENTRY + ENTRY_SIZE * n, t);
    wr(c + C_ENTRY + ENTRY_SIZE * n + 0x18, -1);
    wr(c + C_ORDER + 4 * n, n);
    wr(c + C_ENTRIES, n + 1);
}

/* CExportMatchDataInfo::Import (FUN_088ee494) onto card c. */
static bool install(const uint8_t *info, uint8_t *c)
{
    int teams = rd(info + I_TEAMS), okes = rd(info + I_OKES);
    if (!info_valid(info) || teams_used() + teams > SAVE_TEAMS || cards_used() + okes > SAVE_CARDS)
        return false;
    int map[SAVE_CARDS];
    for (int k = 0; k < SAVE_CARDS; k++)
        map[k] = -1;
    int k = 0;
    for (int slot = 0; slot < SAVE_CARDS && k < okes; slot++) {
        if (rd(g_save.db.card[slot].header) != 0)
            continue;
        memcpy(&g_save.db.card[slot], info + I_OKE + (uint32_t)k * sizeof(OkeDataBase), sizeof(OkeDataBase));
        wr(g_save.db.card[slot].header, INSTALLED);
        map[k++] = slot;
    }
    int rated = rd(info + I_RATED), n = 0;
    for (int t = 0; t < SAVE_TEAMS && n < teams; t++) {
        if (savedata_team_status(t) != 0)
            continue;
        uint8_t *team = g_save.db.team[t];
        const uint8_t *src = info + I_TEAM + TEAM_CARD_SIZE * n;
        memcpy(team, src, TEAM_CARD_SIZE);
        wr(team, INSTALLED);
        for (int m = 0; m < TEAM_MEMBERS; m++) {
            int from = member(src, m);
            if (from >= 0 && from < okes)
                set_member(team, m, map[from]);
        }
        add_entry(c, t);
        uint8_t *e = c + C_ENTRY + ENTRY_SIZE * n;
        memcpy(e + 4, info + I_IDS + ID_SIZE * n, ID_SIZE);
        wr(e + 0x14, rd(src + T_RATING));
        wr(e + 0x18, rated);
        n++;
    }
    memcpy(c + C_NAME, info + I_NAME, 13);
    c[C_NAME + 12] = 0;
    wr(c + C_STYLE, rd(info + I_STYLE));
    memcpy(c + C_REG, info + I_REG, REG_SIZE);
    for (int s = 0; s < STAGES; s++)
        wr(c + C_STAGES + 4 * s, rd(info + I_STAGES + 4 * s));
    wr(c + C_FIXED, rd(info + I_FIXED));
    wr(c + C_SEED, rd(info + I_SEED));
    memcpy(c + C_ID, info + I_ID, ID_SIZE);
    wr(c + C_RATED, rated);
    wr(c + C_STATUS, INSTALLED);
    wr(c + C_RESULTS, 0);
    return true;
}

static bool key_of(const char *path, Blowfish *bf)
{
    uint8_t key[BLOWFISH_KEY_MAX];
    int n = blowfish_pack_key(path, key);
    return n > 0 && blowfish_init(bf, key, (size_t)n);
}

int match_export_import(const uint8_t *file, size_t size)
{
    if (!file_valid(file, size)) {
        SDL_Log("[match] import: not a valid match file (%u bytes)", (unsigned)size);
        return -1;
    }
    int card = -1;
    for (int i = 0; i < MATCH_CARDS && card < 0; i++)
        if (rd(match_card(i) + C_STATUS) == 0)
            card = i;
    if (card < 0)
        return -1;
    uint8_t *c = match_card(card);
    match_card_defaults(c);
    bool ok;
    if (rd(file + H_TYPE) == 0) {
        ok = install(file + H_SIZE, c);
    } else { /* FUN_088ee3d0: the info encrypted with key/match.dat */
        static uint8_t info[INFO_SIZE];
        static Blowfish bf;
        ok = key_of("key/match.dat", &bf);
        if (ok) {
            blowfish_decrypt(&bf, file + H_SIZE, info, INFO_SIZE);
            ok = install(info, c);
        }
    }
    if (!ok) {
        memset(c, 0, MATCH_CARD_SIZE);
        SDL_Log("[match] import refused (type %d)", rd(file + H_TYPE));
        return -1;
    }
    SDL_Log("[match] imported as card %d: %d teams, %d OKE cards", card + 1, entries(c), rd(file + H_OKES));
    return card;
}

/* ---- Export Results ---- */

bool match_export_rating(int card, uint8_t out[RATE_FILE_SIZE])
{
    if (card < 0 || card >= MATCH_CARDS)
        return false;
    const uint8_t *c = match_card(card);
    memset(out, 0, RATE_FILE_SIZE);
    wr(out, (int32_t)ERD_MAGIC);
    wr(out + 4, R_HEADER);
    put_version(out + 8);
    wr(out + 0x10, 0);
    /* the body (FUN_088eec88, FUN_088eed88) */
    uint8_t body[R_BODY_SIZE] = {0};
    wr(body, 0x20);
    memcpy(body + B_ID, c + C_ID, ID_SIZE);
    int count = 0;
    for (int e = 0; e < entries(c); e++) {
        const uint8_t *en = c + C_ENTRY + ENTRY_SIZE * e;
        if (rd(en + 0x18) == -1)
            continue;
        const uint8_t *team = entry_team(c, e);
        if (!team || rd(team) != INSTALLED || id_zero(en + 4) || count >= 16)
            return false;
        uint8_t *b = body + B_ENTRY + B_ENTRY_SIZE * count++;
        memcpy(b, en + 4, ID_SIZE);
        wr(b + 0x10, rd(en + 0x14));
        wr(b + 0x14, rd(team + T_RATING));
    }
    wr(body + B_COUNT, count);
    /* FUN_088eecd4 */
    if (id_zero(body + B_ID) || count < 2 || count > 16) {
        SDL_Log("[match] results of card %d refused: %d rated teams, %s id", card + 1, count,
                id_zero(body + B_ID) ? "no" : "an");
        return false;
    }
    Blowfish *bf = SDL_malloc(sizeof *bf);
    bool ok = bf && key_of("key/rating.dat", bf);
    if (ok)
        ok = blowfish_encrypt(bf, body, out + R_HEADER, R_BODY_SIZE) == R_BODY_SIZE;
    SDL_free(bf);
    if (ok)
        wr(out + 0x10, 1);
    return ok;
}

/* ---- delete ---- */

void match_export_delete(int card)
{
    if (card < 0 || card >= MATCH_CARDS)
        return;
    uint8_t *c = match_card(card);
    if (rd(c + C_STATUS) == INSTALLED) {
        for (int e = 0; e < entries(c); e++) {
            int t = rd(c + C_ENTRY + ENTRY_SIZE * e);
            if (t < 0 || t >= SAVE_TEAMS || savedata_team_status(t) != INSTALLED)
                continue;
            for (int m = 0; m < TEAM_MEMBERS; m++) {
                int k = member(g_save.db.team[t], m);
                if (k >= 0 && k < SAVE_CARDS && rd(g_save.db.card[k].header) == INSTALLED)
                    savedata_card_clear(k);
            }
            savedata_team_delete(t);
            SDL_Log("[match] installed team %d deleted with card %d", t + 1, card + 1);
        }
    }
    memset(c, 0, MATCH_CARD_SIZE);
}
