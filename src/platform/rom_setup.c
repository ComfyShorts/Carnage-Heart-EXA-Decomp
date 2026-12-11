/* First-run setup of the game files from the player's own ISO. See rom_setup.h and
 * docs/mod-features/rom-setup.md. Not part of the original game. */
#include "rom_setup.h"

#include "portable.h"

#include <stdio.h>
#include <string.h>

#include <SDL3/SDL.h>

#ifdef _WIN32
#define SEP "\\"
#else
#define SEP "/"
#endif

#define SECTOR 2048u

/* The decrypted NPUH-10188 EBOOT (the file PPSSPP dumps, 6288741 bytes). */
/* 2029fc486d6ecb6014efb8e88f8c7cfcf53683223f82d6aa3375daaf00953cf1 */
const uint8_t rom_eboot_sha256[32] = {
    0x20, 0x29, 0xfc, 0x48, 0x6d, 0x6e, 0xcb, 0x60, 0x14, 0xef, 0xb8, 0xe8, 0x8f, 0x8c, 0x7c, 0xfc,
    0xf5, 0x36, 0x83, 0x22, 0x3f, 0x82, 0xd6, 0xaa, 0x33, 0x75, 0xda, 0xaf, 0x00, 0x95, 0x3c, 0xf1,
};

/* ================= SHA-256 ================= */

static const uint32_t k_sha[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

static uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static void sha_block(RomSha256 *s, const uint8_t *p)
{
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
        w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3];
    uint32_t e = s->h[4], f = s->h[5], g = s->h[6], h = s->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = h + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + k_sha[i] + w[i];
        uint32_t t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }
    s->h[0] += a;
    s->h[1] += b;
    s->h[2] += c;
    s->h[3] += d;
    s->h[4] += e;
    s->h[5] += f;
    s->h[6] += g;
    s->h[7] += h;
}

void rom_sha256_init(RomSha256 *s)
{
    static const uint32_t h0[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                   0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(s->h, h0, sizeof h0);
    s->len = 0;
    s->n = 0;
}

void rom_sha256_update(RomSha256 *s, const void *data, size_t n)
{
    const uint8_t *p = data;
    s->len += n;
    while (n) {
        size_t take = 64 - s->n < n ? 64 - s->n : n;
        memcpy(s->buf + s->n, p, take);
        s->n += take;
        p += take;
        n -= take;
        if (s->n == 64) {
            sha_block(s, s->buf);
            s->n = 0;
        }
    }
}

void rom_sha256_final(RomSha256 *s, uint8_t out[32])
{
    uint64_t bits = s->len * 8;
    uint8_t pad = 0x80;
    rom_sha256_update(s, &pad, 1);
    pad = 0;
    while (s->n != 56)
        rom_sha256_update(s, &pad, 1);
    uint8_t len[8];
    for (int i = 0; i < 8; i++)
        len[i] = (uint8_t)(bits >> (56 - 8 * i));
    rom_sha256_update(s, len, 8);
    for (int i = 0; i < 8; i++) {
        out[4 * i] = (uint8_t)(s->h[i] >> 24);
        out[4 * i + 1] = (uint8_t)(s->h[i] >> 16);
        out[4 * i + 2] = (uint8_t)(s->h[i] >> 8);
        out[4 * i + 3] = (uint8_t)s->h[i];
    }
}

/* ================= ISO 9660 ================= */

struct RomIso {
    SDL_IOStream *io;
    uint32_t root_lba, root_size;
};

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static bool read_at(RomIso *iso, uint64_t off, void *buf, size_t n)
{
    if (SDL_SeekIO(iso->io, (Sint64)off, SDL_IO_SEEK_SET) < 0)
        return false;
    return SDL_ReadIO(iso->io, buf, n) == n;
}

RomIso *rom_iso_open(const char *path, RomResult *res, char *msg, size_t msgsize)
{
    SDL_IOStream *io = SDL_IOFromFile(path, "rb");
    if (!io) {
        *res = ROM_ERR_OPEN;
        snprintf(msg, msgsize, "Can't open %s (%s).", path, SDL_GetError());
        return NULL;
    }
    RomIso *iso = SDL_calloc(1, sizeof *iso);
    iso->io = io;
    uint8_t head[4], pvd[SECTOR];
    if (read_at(iso, 0, head, 4) && !memcmp(head, "CISO", 4)) {
        *res = ROM_ERR_NOT_ISO;
        snprintf(msg, msgsize, "This is a compressed CSO file. The port reads plain .iso files: "
                               "dump your UMD as an ISO, or convert the CSO to ISO first.");
        rom_iso_close(iso);
        return NULL;
    }
    if (!read_at(iso, 16 * SECTOR, pvd, SECTOR) || pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5)) {
        *res = ROM_ERR_NOT_ISO;
        snprintf(msg, msgsize, "This file isn't a disc image (ISO 9660). Pick the .iso you dumped from "
                               "your Carnage Heart EXA UMD.");
        rom_iso_close(iso);
        return NULL;
    }
    if (pvd[128] | pvd[129] << 8) {
        uint32_t block = pvd[128] | pvd[129] << 8;
        if (block != SECTOR) {
            *res = ROM_ERR_NOT_ISO;
            snprintf(msg, msgsize, "This disc image uses %u-byte blocks; a PSP ISO uses 2048.", (unsigned)block);
            rom_iso_close(iso);
            return NULL;
        }
    }
    iso->root_lba = le32(pvd + 156 + 2);
    iso->root_size = le32(pvd + 156 + 10);
    *res = ROM_OK;
    return iso;
}

void rom_iso_close(RomIso *iso)
{
    if (!iso)
        return;
    SDL_CloseIO(iso->io);
    SDL_free(iso);
}

typedef bool (*DirVisit)(const char *name, uint32_t lba, uint32_t size, bool is_dir, void *ud);

/* Calls `visit` for each entry of the folder at lba/size (not "." and ".."); stops when
 * it returns false. False if the folder can't be read. */
static bool iso_list(RomIso *iso, uint32_t lba, uint32_t size, DirVisit visit, void *ud)
{
    if (size > 16u * 1024 * 1024)
        return false;
    uint8_t *dir = SDL_malloc(size ? size : 1);
    if (!dir || !read_at(iso, (uint64_t)lba * SECTOR, dir, size)) {
        SDL_free(dir);
        return false;
    }
    uint32_t off = 0;
    while (off < size) {
        uint8_t len = dir[off];
        if (len == 0) { /* records don't cross sectors: on to the next one */
            off = (off / SECTOR + 1) * SECTOR;
            continue;
        }
        if (len < 34 || off + len > size)
            break;
        const uint8_t *r = dir + off;
        uint8_t nlen = r[32];
        if (33u + nlen > len)
            break;
        bool special = nlen == 1 && (r[33] == 0 || r[33] == 1);
        if (!special) {
            char name[256];
            memcpy(name, r + 33, nlen);
            name[nlen] = 0;
            char *semi = strchr(name, ';'); /* "FILE.BIN;1" */
            if (semi)
                *semi = 0;
            size_t n = strlen(name);
            if (n && name[n - 1] == '.') /* "NAME." for a name without an extension */
                name[n - 1] = 0;
            if (!visit(name, le32(r + 2), le32(r + 10), (r[25] & 2) != 0, ud))
                break;
        }
        off += len;
    }
    SDL_free(dir);
    return true;
}

typedef struct {
    const char *want;
    size_t want_len;
    bool found, is_dir;
    uint32_t lba, size;
} FindCtx;

static bool find_visit(const char *name, uint32_t lba, uint32_t size, bool is_dir, void *ud)
{
    FindCtx *f = ud;
    if (strlen(name) == f->want_len && !SDL_strncasecmp(name, f->want, f->want_len)) {
        f->found = true;
        f->lba = lba;
        f->size = size;
        f->is_dir = is_dir;
        return false;
    }
    return true;
}

bool rom_iso_stat(RomIso *iso, const char *path, uint32_t *lba, uint32_t *size, bool *is_dir)
{
    uint32_t cur_lba = iso->root_lba, cur_size = iso->root_size;
    bool cur_dir = true;
    const char *p = path;
    while (*p) {
        while (*p == '/' || *p == '\\')
            p++;
        if (!*p)
            break;
        const char *end = p;
        while (*end && *end != '/' && *end != '\\')
            end++;
        if (!cur_dir)
            return false;
        FindCtx f = {p, (size_t)(end - p), false, false, 0, 0};
        if (!iso_list(iso, cur_lba, cur_size, find_visit, &f) || !f.found)
            return false;
        cur_lba = f.lba;
        cur_size = f.size;
        cur_dir = f.is_dir;
        p = end;
    }
    if (lba)
        *lba = cur_lba;
    if (size)
        *size = cur_size;
    if (is_dir)
        *is_dir = cur_dir;
    return true;
}

void *rom_iso_load(RomIso *iso, const char *path, size_t max, size_t *size)
{
    uint32_t lba, n;
    bool dir;
    if (!rom_iso_stat(iso, path, &lba, &n, &dir) || dir || n > max)
        return NULL;
    uint8_t *buf = SDL_malloc(n ? n : 1);
    if (buf && !read_at(iso, (uint64_t)lba * SECTOR, buf, n)) {
        SDL_free(buf);
        return NULL;
    }
    if (size)
        *size = n;
    return buf;
}

/* ================= PARAM.SFO ================= */

bool rom_sfo_string(const void *sfo, size_t size, const char *key, char *out, size_t outsize)
{
    const uint8_t *p = sfo;
    if (size < 20 || memcmp(p, "\0PSF", 4))
        return false;
    uint32_t keys = le32(p + 8), data = le32(p + 12), count = le32(p + 16);
    if (keys > size || data > size || 20 + (uint64_t)count * 16 > size)
        return false;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *e = p + 20 + i * 16;
        uint32_t koff = keys + (e[0] | e[1] << 8);
        uint16_t fmt = (uint16_t)(e[2] | e[3] << 8);
        uint32_t len = le32(e + 4), doff = data + le32(e + 12);
        if (koff >= size)
            continue;
        const char *k = (const char *)p + koff;
        if (strncmp(k, key, size - koff) || fmt != 0x0204)
            continue;
        if (doff > size || len > size - doff)
            return false;
        size_t n = strnlen((const char *)p + doff, len);
        if (n >= outsize)
            n = outsize - 1;
        memcpy(out, p + doff, n);
        out[n] = 0;
        return true;
    }
    return false;
}

/* ================= checks and copying ================= */

RomResult rom_check_iso(RomIso *iso, char *msg, size_t msgsize)
{
    size_t n;
    void *sfo = rom_iso_load(iso, "PSP_GAME/PARAM.SFO", 64 * 1024, &n);
    if (!sfo) {
        snprintf(msg, msgsize, "This disc image has no PSP_GAME/PARAM.SFO: it isn't a PSP game disc.");
        return ROM_ERR_NOT_PSP;
    }
    char id[32] = "", title[128] = "";
    rom_sfo_string(sfo, n, "DISC_ID", id, sizeof id);
    rom_sfo_string(sfo, n, "TITLE", title, sizeof title);
    SDL_free(sfo);
    if (strcmp(id, ROM_DISC_ID)) {
        snprintf(msg, msgsize,
                 "This ISO is \"%s\" (%s). The port needs Carnage Heart EXA, the North American UMD (" ROM_DISC_NAME
                 ").",
                 title[0] ? title : "an unnamed game", id[0] ? id : "no disc ID");
        return ROM_ERR_WRONG_GAME;
    }
    static const char *const need[] = {"PSP_GAME/USRDIR/chexa.idx", "PSP_GAME/USRDIR/common.dat",
                                       "PSP_GAME/USRDIR/voice.dat"};
    for (size_t i = 0; i < SDL_arraysize(need); i++) {
        bool dir;
        if (!rom_iso_stat(iso, need[i], NULL, NULL, &dir) || dir) {
            snprintf(msg, msgsize, "This is Carnage Heart EXA, but %s is missing from the ISO. Dump the UMD again.",
                     need[i]);
            return ROM_ERR_MISSING_FILES;
        }
    }
    snprintf(msg, msgsize, "Carnage Heart EXA (" ROM_DISC_NAME ")");
    return ROM_OK;
}

typedef struct {
    RomIso *iso;
    char path[1200]; /* destination folder, ending in a separator */
    uint64_t total, done;
    RomProgress progress;
    void *ud;
    RomResult res;
    char *msg;
    size_t msgsize;
    uint8_t *buf;
    bool top; /* the PSP_GAME folder itself: SYSDIR is left out */
} CopyCtx;

static bool size_visit(const char *name, uint32_t lba, uint32_t size, bool is_dir, void *ud)
{
    CopyCtx *c = ud;
    if (c->top && !SDL_strcasecmp(name, "SYSDIR"))
        return true;
    if (is_dir) {
        bool top = c->top;
        c->top = false;
        iso_list(c->iso, lba, size, size_visit, c);
        c->top = top;
    } else {
        c->total += size;
    }
    return true;
}

static bool copy_visit(const char *name, uint32_t lba, uint32_t size, bool is_dir, void *ud)
{
    CopyCtx *c = ud;
    if (c->top && !SDL_strcasecmp(name, "SYSDIR"))
        return true;
    if (strchr(name, '/') || strchr(name, '\\') || !strcmp(name, ".") || !strcmp(name, "..")) {
        c->res = ROM_ERR_NOT_ISO;
        snprintf(c->msg, c->msgsize, "The ISO has a file name the port won't write (%s).", name);
        return false;
    }
    size_t base = strlen(c->path);
    if (base + strlen(name) + 2 >= sizeof c->path) {
        c->res = ROM_ERR_WRITE;
        snprintf(c->msg, c->msgsize, "The data folder's path is too long.");
        return false;
    }
    strcat(c->path, name);
    if (is_dir) {
        strcat(c->path, SEP);
        if (!SDL_CreateDirectory(c->path)) {
            c->res = ROM_ERR_WRITE;
            snprintf(c->msg, c->msgsize, "Can't make the folder %s (%s).", c->path, SDL_GetError());
        } else {
            bool top = c->top;
            c->top = false;
            if (!iso_list(c->iso, lba, size, copy_visit, c) && c->res == ROM_OK) {
                c->res = ROM_ERR_OPEN;
                snprintf(c->msg, c->msgsize, "Can't read a folder of the ISO (%s).", name);
            }
            c->top = top;
        }
    } else {
        SDL_IOStream *out = SDL_IOFromFile(c->path, "wb");
        if (!out) {
            c->res = ROM_ERR_WRITE;
            snprintf(c->msg, c->msgsize, "Can't write %s (%s).", c->path, SDL_GetError());
        } else {
            uint64_t off = (uint64_t)lba * SECTOR;
            uint32_t left = size;
            while (left && c->res == ROM_OK) {
                size_t n = left < 1024 * 1024 ? left : 1024 * 1024;
                if (!read_at(c->iso, off, c->buf, n)) {
                    c->res = ROM_ERR_OPEN;
                    snprintf(c->msg, c->msgsize, "The ISO ends early (in %s): the file may be cut short.", name);
                } else if (SDL_WriteIO(out, c->buf, n) != n) {
                    c->res = ROM_ERR_WRITE;
                    snprintf(c->msg, c->msgsize, "Can't write %s: is the disk full? (%s)", c->path, SDL_GetError());
                } else {
                    off += n;
                    left -= (uint32_t)n;
                    c->done += n;
                    if (c->progress && !c->progress(c->done, c->total, c->ud)) {
                        c->res = ROM_ERR_CANCELLED;
                        snprintf(c->msg, c->msgsize, "Cancelled.");
                    }
                }
            }
            if (!SDL_CloseIO(out) && c->res == ROM_OK) {
                c->res = ROM_ERR_WRITE;
                snprintf(c->msg, c->msgsize, "Can't write %s: is the disk full? (%s)", c->path, SDL_GetError());
            }
        }
    }
    c->path[base] = 0;
    return c->res == ROM_OK;
}

RomResult rom_extract(RomIso *iso, const char *dest, RomProgress progress, void *userdata, char *msg,
                      size_t msgsize)
{
    uint32_t lba, size;
    bool dir;
    if (!rom_iso_stat(iso, "PSP_GAME", &lba, &size, &dir) || !dir) {
        snprintf(msg, msgsize, "This disc image has no PSP_GAME folder.");
        return ROM_ERR_NOT_PSP;
    }
    CopyCtx c;
    memset(&c, 0, sizeof c);
    c.iso = iso;
    c.progress = progress;
    c.ud = userdata;
    c.res = ROM_OK;
    c.msg = msg;
    c.msgsize = msgsize;
    c.top = true;
    iso_list(iso, lba, size, size_visit, &c);
    c.top = false;
    snprintf(c.path, sizeof c.path, "%s", dest);
    SDL_CreateDirectory(c.path);
    /* PSP_GAME itself goes through copy_visit with top set for its children. */
    strcat(c.path, "PSP_GAME" SEP);
    if (!SDL_CreateDirectory(c.path)) {
        snprintf(msg, msgsize, "Can't make the folder %s (%s).", c.path, SDL_GetError());
        return ROM_ERR_WRITE;
    }
    c.buf = SDL_malloc(1024 * 1024);
    c.top = true;
    if (!iso_list(iso, lba, size, copy_visit, &c) && c.res == ROM_OK) {
        c.res = ROM_ERR_OPEN;
        snprintf(msg, msgsize, "Can't read the ISO's PSP_GAME folder.");
    }
    SDL_free(c.buf);
    if (c.res == ROM_OK) {
        if (progress)
            progress(c.total, c.total, userdata);
        snprintf(msg, msgsize, "Copied %llu MB.", (unsigned long long)(c.total >> 20));
    }
    return c.res;
}

RomResult rom_check_eboot_data(const void *data, size_t n, char *msg, size_t msgsize)
{
    const uint8_t *p = data;
    if (n >= 4 && !memcmp(p, "~PSP", 4)) {
        snprintf(msg, msgsize, "This is the disc's encrypted EBOOT.BIN. The port needs the decrypted copy "
                               "PPSSPP writes with \"Dump decrypted EBOOT.BIN on game boot\".");
        return ROM_ERR_ENCRYPTED;
    }
    if (n < 4 || memcmp(p, "\x7f" "ELF", 4)) {
        snprintf(msg, msgsize, "This file isn't a decrypted EBOOT (an ELF program). Pick the file PPSSPP dumped.");
        return ROM_ERR_NOT_ELF;
    }
    uint8_t sum[32];
    RomSha256 s;
    rom_sha256_init(&s);
    rom_sha256_update(&s, data, n);
    rom_sha256_final(&s, sum);
    if (n != ROM_EBOOT_SIZE || memcmp(sum, rom_eboot_sha256, 32)) {
        snprintf(msg, msgsize,
                 "This is a decrypted EBOOT, but not Carnage Heart EXA " ROM_DISC_NAME "'s (%u bytes, the port's "
                 "is %u and its SHA-256 differs). The port only runs that exact version.",
                 (unsigned)n, ROM_EBOOT_SIZE);
        return ROM_ERR_WRONG_EBOOT;
    }
    snprintf(msg, msgsize, "Carnage Heart EXA " ROM_DISC_NAME " EBOOT, SHA-256 matches.");
    return ROM_OK;
}

static void *load_file(const char *path, size_t max, size_t *n)
{
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(path, &info) || info.type != SDL_PATHTYPE_FILE || info.size > max)
        return NULL;
    return SDL_LoadFile(path, n);
}

RomResult rom_check_eboot_file(const char *path, char *msg, size_t msgsize)
{
    size_t n;
    void *data = load_file(path, 64u * 1024 * 1024, &n);
    if (!data) {
        snprintf(msg, msgsize, "Can't read %s, or it is far too big for the EBOOT.", path);
        return ROM_ERR_OPEN;
    }
    RomResult r = rom_check_eboot_data(data, n, msg, msgsize);
    SDL_free(data);
    return r;
}

static RomResult save_eboot(const void *data, size_t n, const char *dest_dir, char *msg, size_t msgsize)
{
    char out[1200];
    snprintf(out, sizeof out, "%sEBOOT.elf", dest_dir);
    SDL_CreateDirectory(dest_dir);
    if (!SDL_SaveFile(out, data, n)) {
        snprintf(msg, msgsize, "Can't write %s (%s).", out, SDL_GetError());
        return ROM_ERR_WRITE;
    }
    return ROM_OK;
}

RomResult rom_install_eboot(const char *src, const char *dest_dir, char *msg, size_t msgsize)
{
    size_t n;
    void *data = load_file(src, 64u * 1024 * 1024, &n);
    if (!data) {
        snprintf(msg, msgsize, "Can't read %s, or it is far too big for the EBOOT.", src);
        return ROM_ERR_OPEN;
    }
    RomResult r = rom_check_eboot_data(data, n, msg, msgsize);
    if (r == ROM_OK)
        r = save_eboot(data, n, dest_dir, msg, msgsize);
    SDL_free(data);
    return r;
}

bool rom_install_iso_eboot(RomIso *iso, const char *dest_dir)
{
    size_t n;
    void *data = rom_iso_load(iso, "PSP_GAME/SYSDIR/EBOOT.BIN", 64u * 1024 * 1024, &n);
    if (!data)
        return false;
    char msg[256];
    bool ok = rom_check_eboot_data(data, n, msg, sizeof msg) == ROM_OK &&
              save_eboot(data, n, dest_dir, msg, sizeof msg) == ROM_OK;
    SDL_free(data);
    if (ok)
        SDL_Log("[setup] the ISO's EBOOT.BIN is already the decrypted one: used it");
    return ok;
}

/* ================= folders ================= */

const char *rom_game_dir(void)
{
    static char dir[1100];
    if (!dir[0])
        portable_data_path("game" SEP, dir, sizeof dir);
    return dir;
}

static bool file_exists(const char *path)
{
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}

bool rom_dir_has_disc(const char *dir)
{
    char p[1200];
    snprintf(p, sizeof p, "%sPSP_GAME" SEP "USRDIR" SEP "chexa.idx", dir);
    return file_exists(p);
}

bool rom_dir_has_eboot(const char *dir)
{
    char p[1200];
    snprintf(p, sizeof p, "%sEBOOT.elf", dir);
    return file_exists(p);
}

typedef struct {
    char **names;
    int count, cap;
} NameList;

static SDL_EnumerationResult SDLCALL collect_name(void *ud, const char *dirname, const char *fname)
{
    (void)dirname;
    NameList *l = ud;
    if (!strcmp(fname, ".") || !strcmp(fname, ".."))
        return SDL_ENUM_CONTINUE;
    if (l->count == l->cap) {
        int cap = l->cap ? l->cap * 2 : 16;
        char **n = SDL_realloc(l->names, (size_t)cap * sizeof *n);
        if (!n)
            return SDL_ENUM_FAILURE;
        l->names = n;
        l->cap = cap;
    }
    l->names[l->count++] = SDL_strdup(fname);
    return SDL_ENUM_CONTINUE;
}

static bool remove_tree_rec(const char *dir)
{
    NameList l = {NULL, 0, 0};
    SDL_EnumerateDirectory(dir, collect_name, &l); /* names first: then delete */
    bool ok = true;
    for (int i = 0; i < l.count; i++) {
        char p[1200];
        snprintf(p, sizeof p, "%s" SEP "%s", dir, l.names[i]);
        SDL_PathInfo info;
        if (SDL_GetPathInfo(p, &info) && info.type == SDL_PATHTYPE_DIRECTORY)
            ok &= remove_tree_rec(p);
        else
            ok &= SDL_RemovePath(p);
        SDL_free(l.names[i]);
    }
    SDL_free(l.names);
    return SDL_RemovePath(dir) && ok;
}

bool rom_remove_tree(const char *dir)
{
    /* Only ever inside the port's own data folder. */
    const char *data = portable_data_dir();
    size_t n = strlen(data);
    if (SDL_strncasecmp(dir, data, n) || strlen(dir) <= n || strstr(dir + n, ".."))
        return false;
    char d[1100];
    size_t len = strlen(dir);
    if (len >= sizeof d)
        return false;
    memcpy(d, dir, len + 1);
    while (len && (d[len - 1] == '/' || d[len - 1] == '\\'))
        d[--len] = 0;
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(d, &info))
        return true;
    return remove_tree_rec(d);
}

static char *redo_marker(char *buf, size_t size) { return portable_data_path("setup-game-files-again", buf, size); }

bool rom_setup_request_redo(void)
{
    char p[1100];
    return SDL_SaveFile(redo_marker(p, sizeof p), "1\n", 2);
}

bool rom_setup_redo_requested(void)
{
    char p[1100];
    return file_exists(redo_marker(p, sizeof p));
}

void rom_setup_clear_redo(void)
{
    char p[1100];
    SDL_RemovePath(redo_marker(p, sizeof p));
}

/* ================= interactive ================= */

enum { ST_ASK_ISO, ST_ASK_EBOOT, ST_DONE, ST_QUIT };

typedef struct {
    const RomSetupArgs *args;
    SDL_Window *win;
    SDL_Renderer *ren;
    int state;
    char target[1100]; /* where the files go: data/game.new/ or data/game/ */
    char error[512];
    char info[700];
    bool working;
    uint64_t done, total;
    Uint64 last_draw;
    /* the file dialog's answer (its callback may run on another thread) */
    SDL_Mutex *lock;
    char picked[1100];
    bool picked_ready, dialog_open;
} Ui;

#define UI_W 960
#define UI_H 600
#define UI_SCALE 2
#define COLS ((UI_W / UI_SCALE - 16) / 8)

static SDL_FRect g_btn_pick = {8, 300 - 8 - 22, 200, 20};
static SDL_FRect g_btn_quit = {480 - 8 - 80, 300 - 8 - 22, 80, 20};

/* Text wrapped at COLS characters; returns the next line's y. */
static float draw_text(SDL_Renderer *r, float x, float y, const char *text)
{
    char line[COLS + 1];
    const char *p = text;
    while (*p) {
        const char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        if (n > COLS) {
            size_t cut = COLS;
            while (cut > 0 && p[cut] != ' ')
                cut--;
            n = cut ? cut : COLS;
        }
        memcpy(line, p, n);
        line[n] = 0;
        SDL_RenderDebugText(r, x, y, line);
        y += 10;
        p += n;
        if (*p == ' ' || *p == '\n')
            p++;
    }
    return y;
}

static void draw_button(SDL_Renderer *r, const SDL_FRect *b, const char *label)
{
    SDL_SetRenderDrawColor(r, 40, 70, 130, 255);
    SDL_RenderFillRect(r, b);
    SDL_SetRenderDrawColor(r, 140, 170, 230, 255);
    SDL_RenderRect(r, b);
    SDL_SetRenderDrawColor(r, 255, 255, 255, 255);
    SDL_RenderDebugText(r, b->x + (b->w - 8 * (float)strlen(label)) / 2, b->y + 6, label);
}

static void ui_draw(Ui *u)
{
    if (!u->ren)
        return;
    SDL_Renderer *r = u->ren;
    SDL_SetRenderDrawColor(r, 16, 20, 28, 255);
    SDL_RenderClear(r);
    SDL_SetRenderDrawColor(r, 255, 220, 120, 255);
    float y = draw_text(r, 8, 8, "Carnage Heart EXA PC port: game files setup");
    y += 6;
    SDL_SetRenderDrawColor(r, 230, 230, 230, 255);
    const char *pick = NULL;
    if (u->working) {
        y = draw_text(r, 8, y, "Copying the game files out of your ISO...");
        y += 8;
        SDL_FRect bar = {8, y, 480 - 16, 14};
        SDL_SetRenderDrawColor(r, 60, 60, 70, 255);
        SDL_RenderFillRect(r, &bar);
        if (u->total) {
            bar.w = (float)((double)bar.w * (double)u->done / (double)u->total);
            SDL_SetRenderDrawColor(r, 90, 170, 90, 255);
            SDL_RenderFillRect(r, &bar);
        }
        y += 20;
        char t[96];
        snprintf(t, sizeof t, "%llu of %llu MB. Closing the window cancels.", (unsigned long long)(u->done >> 20),
                 (unsigned long long)(u->total >> 20));
        SDL_SetRenderDrawColor(r, 230, 230, 230, 255);
        y = draw_text(r, 8, y, t);
    } else if (u->state == ST_ASK_ISO) {
        y = draw_text(r, 8, y,
                      "The port needs your own copy of the game: an ISO you dumped from your Carnage Heart EXA "
                      "UMD (North America, " ROM_DISC_NAME "). Nothing from the game comes with the port.\n\n"
                      "Step 1 of 2: your ISO\n"
                      " - Click \"Choose ISO...\" below (or press Enter), or\n"
                      " - drag the .iso file onto this window.\n\n"
                      "About 500 MB is copied into the port's data folder:");
        y = draw_text(r, 16, y, rom_game_dir());
        pick = "Choose ISO...";
    } else if (u->state == ST_ASK_EBOOT) {
        y = draw_text(r, 8, y,
                      "Step 2 of 2: the decrypted EBOOT\n"
                      "The game's program on the disc is encrypted, and the port doesn't decrypt it. PPSSPP "
                      "makes the decrypted copy for you:\n"
                      " 1. PPSSPP: Settings > Tools > Developer tools: turn on \"Dump decrypted EBOOT.BIN on "
                      "game boot\".\n"
                      " 2. Start Carnage Heart EXA in PPSSPP once (the title screen is enough).\n"
                      " 3. The file is in PPSSPP's memstick folder, PSP\\SYSTEM\\DUMP, named like "
                      "NPUH10188_EBOOT.BIN.\n"
                      "Click \"Choose EBOOT...\" (or press Enter), or drag that file onto this window.");
        pick = "Choose EBOOT...";
    }
    if (u->info[0]) {
        y += 6;
        SDL_SetRenderDrawColor(r, 140, 220, 140, 255);
        y = draw_text(r, 8, y, u->info);
    }
    if (u->error[0]) {
        y += 6;
        SDL_SetRenderDrawColor(r, 255, 110, 110, 255);
        y = draw_text(r, 8, y, u->error);
    }
    if (pick && !u->working) {
        draw_button(r, &g_btn_pick, u->dialog_open ? "(picking...)" : pick);
        draw_button(r, &g_btn_quit, "Quit");
    }
    SDL_RenderPresent(r);
    u->last_draw = SDL_GetTicks();
}

static void SDLCALL dialog_done(void *userdata, const char *const *files, int filter)
{
    (void)filter;
    Ui *u = userdata;
    SDL_LockMutex(u->lock);
    if (files && files[0]) {
        snprintf(u->picked, sizeof u->picked, "%s", files[0]);
        u->picked_ready = true;
    }
    u->dialog_open = false;
    SDL_UnlockMutex(u->lock);
}

static const char *ppsspp_dump_dir(char *buf, size_t size)
{
#ifdef _WIN32
    const char *docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    if (!docs)
        return NULL;
    snprintf(buf, size, "%sPPSSPP\\PSP\\SYSTEM\\DUMP\\", docs);
#else
    const char *home = SDL_getenv("HOME");
    if (!home)
        return NULL;
    snprintf(buf, size, "%s/.config/ppsspp/PSP/SYSTEM/DUMP/", home);
#endif
    SDL_PathInfo info;
    return SDL_GetPathInfo(buf, &info) && info.type == SDL_PATHTYPE_DIRECTORY ? buf : NULL;
}

static void open_dialog(Ui *u)
{
    if (!u->win || u->dialog_open)
        return;
    u->dialog_open = true;
    if (u->state == ST_ASK_ISO) {
        static const SDL_DialogFileFilter f[] = {{"PSP disc image (*.iso)", "iso"}, {"All files", "*"}};
        SDL_ShowOpenFileDialog(dialog_done, u, u->win, f, 2, NULL, false);
    } else {
        static const SDL_DialogFileFilter f[] = {{"Decrypted EBOOT (*.BIN, *.elf)", "BIN;bin;elf"},
                                                 {"All files", "*"}};
        char dump[1100];
        SDL_ShowOpenFileDialog(dialog_done, u, u->win, f, 2, ppsspp_dump_dir(dump, sizeof dump), false);
    }
}

static bool pump(Ui *u, bool cancel_only);

static bool extract_progress(uint64_t done, uint64_t total, void *ud)
{
    Ui *u = ud;
    u->done = done;
    u->total = total;
    if (!u->ren) {
        static int last = -1;
        int pct = total ? (int)(done * 10 / total) : 10;
        if (pct != last)
            SDL_Log("[setup] copying the game files: %d%%", pct * 10);
        last = pct;
        return true;
    }
    if (SDL_GetTicks() - u->last_draw >= 50)
        ui_draw(u);
    return pump(u, true);
}

static bool stage_extracted(const char *dir)
{
    char p[1200];
    snprintf(p, sizeof p, "%s.extracted", dir);
    return file_exists(p) && rom_dir_has_disc(dir);
}

static void try_iso(Ui *u, const char *path)
{
    RomResult r;
    char msg[512];
    u->error[0] = u->info[0] = 0;
    SDL_Log("[setup] ISO: %s", path);
    RomIso *iso = rom_iso_open(path, &r, msg, sizeof msg);
    if (iso)
        r = rom_check_iso(iso, msg, sizeof msg);
    if (r != ROM_OK) {
        snprintf(u->error, sizeof u->error, "%s", msg);
        SDL_Log("[setup] %s", msg);
        rom_iso_close(iso);
        return;
    }
    rom_remove_tree(u->target); /* a half-finished copy from before */
    SDL_CreateDirectory(u->target);
    u->working = true;
    u->done = u->total = 0;
    r = rom_extract(iso, u->target, extract_progress, u, msg, sizeof msg);
    u->working = false;
    if (r == ROM_OK) {
        char mark[1200];
        snprintf(mark, sizeof mark, "%s.extracted", u->target);
        SDL_SaveFile(mark, "1\n", 2);
        rom_install_iso_eboot(iso, u->target);
        snprintf(u->info, sizeof u->info, "Your ISO is Carnage Heart EXA (" ROM_DISC_NAME "): %s", msg);
        SDL_Log("[setup] %s", u->info);
        u->state = rom_dir_has_eboot(u->target) ? ST_DONE : ST_ASK_EBOOT;
    } else {
        if (r == ROM_ERR_CANCELLED)
            u->state = ST_QUIT;
        snprintf(u->error, sizeof u->error, "%s", msg);
        SDL_Log("[setup] %s", msg);
        rom_remove_tree(u->target);
    }
    rom_iso_close(iso);
}

static void try_eboot(Ui *u, const char *path)
{
    char msg[512];
    u->error[0] = 0;
    SDL_Log("[setup] EBOOT: %s", path);
    RomResult r = rom_install_eboot(path, u->target, msg, sizeof msg);
    SDL_Log("[setup] %s", msg);
    if (r == ROM_OK)
        u->state = ST_DONE;
    else
        snprintf(u->error, sizeof u->error, "%s", msg);
}

/* PPSSPP's dump, or the EBOOT of the data/game being replaced, if either checks out. */
static void find_known_eboot(Ui *u)
{
    char p[1200], dir[1100], msg[512];
    if (u->target[0] && strcmp(u->target, rom_game_dir()) && rom_dir_has_eboot(rom_game_dir())) {
        snprintf(p, sizeof p, "%sEBOOT.elf", rom_game_dir());
        if (rom_install_eboot(p, u->target, msg, sizeof msg) == ROM_OK) {
            SDL_Log("[setup] kept the EBOOT.elf already set up");
            u->state = ST_DONE;
            return;
        }
    }
    if (!ppsspp_dump_dir(dir, sizeof dir))
        return;
    static const char *const names[] = {ROM_DISC_ID "_EBOOT.BIN", ROM_DISC_ID ".BIN", "EBOOT.BIN"};
    for (size_t i = 0; i < SDL_arraysize(names); i++) {
        snprintf(p, sizeof p, "%s%s", dir, names[i]);
        if (file_exists(p) && rom_install_eboot(p, u->target, msg, sizeof msg) == ROM_OK) {
            SDL_Log("[setup] found PPSSPP's dump: %s", p);
            u->state = ST_DONE;
            return;
        }
    }
}

static void take_path(Ui *u, const char *path)
{
    if (u->state == ST_ASK_ISO)
        try_iso(u, path);
    else if (u->state == ST_ASK_EBOOT)
        try_eboot(u, path);
}

/* Handles window events. cancel_only: during the copy, only closing counts.
 * False when the player closed the window. */
static bool pump(Ui *u, bool cancel_only)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
            return false;
        if (cancel_only)
            continue;
        if (e.type == SDL_EVENT_KEY_DOWN) {
            if (e.key.key == SDLK_ESCAPE)
                return false;
            if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER)
                open_dialog(u);
        } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
            SDL_ConvertEventToRenderCoordinates(u->ren, &e);
            SDL_FPoint pt = {e.button.x, e.button.y};
            if (SDL_PointInRectFloat(&pt, &g_btn_pick))
                open_dialog(u);
            else if (SDL_PointInRectFloat(&pt, &g_btn_quit))
                return false;
        } else if (e.type == SDL_EVENT_DROP_FILE && e.drop.data) {
            char path[1100];
            snprintf(path, sizeof path, "%s", e.drop.data);
            take_path(u, path);
        }
    }
    return true;
}

/* data/game.new -> data/game, the old one deleted only once the new one is in place. */
static bool swap_in(Ui *u)
{
    const char *game = rom_game_dir();
    char old[1100], g[1100], t[1100];
    snprintf(g, sizeof g, "%s", game);
    g[strlen(g) - 1] = 0; /* without the separator: rename wants the folder's own name */
    snprintf(t, sizeof t, "%s", u->target);
    t[strlen(t) - 1] = 0;
    portable_data_path("game.old", old, sizeof old);
    rom_remove_tree(old);
    SDL_PathInfo info;
    bool had_old = SDL_GetPathInfo(g, &info);
    if (had_old && !SDL_RenamePath(g, old)) {
        snprintf(u->error, sizeof u->error, "Can't replace %s (%s). Close anything using it and try again.", g,
                 SDL_GetError());
        return false;
    }
    if (!SDL_RenamePath(t, g)) {
        snprintf(u->error, sizeof u->error, "Can't rename %s to %s (%s).", t, g, SDL_GetError());
        if (had_old)
            SDL_RenamePath(old, g);
        return false;
    }
    char mark[1200];
    snprintf(mark, sizeof mark, "%s.extracted", game);
    SDL_RemovePath(mark);
    if (had_old)
        rom_remove_tree(old);
    return true;
}

bool rom_setup_run(const RomSetupArgs *args)
{
    /* Static: a file dialog's answer can come after the window has gone. */
    static Ui u;
    memset(&u, 0, sizeof u);
    u.args = args;
    if (args->need_disc) {
        portable_data_path("game.new" SEP, u.target, sizeof u.target);
        if (args->redo || args->iso || !stage_extracted(u.target))
            rom_remove_tree(u.target);
        u.state = stage_extracted(u.target) ? ST_ASK_EBOOT : ST_ASK_ISO;
        if (u.state == ST_ASK_EBOOT)
            SDL_Log("[setup] the game files were copied last time: on to the EBOOT");
    } else {
        snprintf(u.target, sizeof u.target, "%s", rom_game_dir());
        SDL_CreateDirectory(u.target);
        u.state = ST_ASK_EBOOT;
    }

    if (!args->headless) {
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS) ||
            !SDL_CreateWindowAndRenderer("Carnage Heart EXA PC port: game files setup", UI_W, UI_H, 0, &u.win,
                                         &u.ren)) {
            SDL_Log("[setup] no window (%s): use --iso FILE and --eboot FILE", SDL_GetError());
            u.win = NULL;
            u.ren = NULL;
        } else {
            SDL_SetRenderScale(u.ren, UI_SCALE, UI_SCALE);
            SDL_SetRenderVSync(u.ren, 1);
        }
    }
    static SDL_Mutex *lock; /* kept: a late dialog answer still locks it */
    if (!lock)
        lock = SDL_CreateMutex();
    u.lock = lock;

    if (u.state == ST_ASK_ISO && args->iso)
        try_iso(&u, args->iso);
    bool eboot_tried = false;
    while (u.state != ST_DONE && u.state != ST_QUIT) {
        if (u.state == ST_ASK_EBOOT && !eboot_tried) {
            eboot_tried = true;
            if (args->eboot)
                try_eboot(&u, args->eboot);
            if (u.state == ST_ASK_EBOOT)
                find_known_eboot(&u);
            if (u.state != ST_ASK_EBOOT)
                continue;
        }
        if (!u.ren) { /* nothing more can be asked */
            SDL_Log("[setup] %s", u.state == ST_ASK_ISO ? "needs your ISO: CarnageHeartEXA-PC --iso FILE"
                                                         : "needs the decrypted EBOOT: CarnageHeartEXA-PC --eboot FILE");
            u.state = ST_QUIT;
            break;
        }
        ui_draw(&u);
        const char *shot = SDL_getenv("CHEXA_SETUP_SHOT"); /* a picture of the window, then quit (docs) */
        if (shot && *shot) {
            ui_draw(&u); /* the picture read back is the frame just drawn */
            SDL_Surface *pic = SDL_RenderReadPixels(u.ren, NULL);
            if (pic) {
                SDL_SavePNG(pic, shot);
                SDL_DestroySurface(pic);
            }
            SDL_Log("[setup] CHEXA_SETUP_SHOT: saved %s", shot);
            u.state = ST_QUIT;
            break;
        }
        if (!pump(&u, false)) {
            u.state = ST_QUIT;
            break;
        }
        SDL_LockMutex(u.lock);
        bool ready = u.picked_ready;
        char path[1100];
        snprintf(path, sizeof path, "%s", u.picked);
        u.picked_ready = false;
        SDL_UnlockMutex(u.lock);
        if (ready)
            take_path(&u, path);
        SDL_Delay(16);
    }

    bool ok = u.state == ST_DONE;
    if (ok && args->need_disc) {
        ok = swap_in(&u);
        if (!ok)
            SDL_Log("[setup] %s", u.error);
    }
    if (ok) {
        rom_setup_clear_redo();
        SDL_Log("[setup] game files ready in %s", rom_game_dir());
    }
    if (u.ren && !ok && u.error[0] && u.state != ST_QUIT)
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Game files setup", u.error, u.win);
    if (u.ren)
        SDL_DestroyRenderer(u.ren);
    if (u.win)
        SDL_DestroyWindow(u.win);
    return ok;
}
