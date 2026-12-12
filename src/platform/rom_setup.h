/* First-run setup of the game files from the player's own ISO
 * (docs/mod-features/rom-setup.md). Not part of the original game.
 *
 * The port needs two things from the player's copy of Carnage Heart EXA (North
 * America, NPUH-10188):
 *
 *   1. the disc's files (PSP_GAME/USRDIR: chexa.idx, common.dat, voice.dat, the music
 *      and the movies). These are copied out of the ISO here, with a small ISO 9660
 *      reader, into the data folder: data/game/PSP_GAME/...
 *   2. the decrypted EBOOT (an ELF): the menus' text and the game's tables. The disc's
 *      EBOOT.BIN is encrypted and its BOOT.BIN is blank, so the ISO can't give it. The
 *      port has no decryption code (owner's decision, 2026-12-11): the player makes the
 *      file with PPSSPP's "Dump decrypted EBOOT.BIN on game boot" and picks it here. It
 *      is checked against the known SHA-256 and copied to data/game/EBOOT.elf.
 *
 * Both are only ever copied into the player's own data folder.
 *
 * The parts below the "interactive" line open a small window of their own (SDL_Renderer)
 * before the game's window exists: a file picker, drag and drop onto the window, a
 * progress bar and plain error messages. The rest is pure and tested without a window
 * (tests/rom_setup_test.c). */
#ifndef PLATFORM_ROM_SETUP_H
#define PLATFORM_ROM_SETUP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ROM_DISC_ID "NPUH10188"          /* PARAM.SFO's DISC_ID */
#define ROM_DISC_NAME "NPUH-10188"       /* as printed on the UMD */
#define ROM_EBOOT_SIZE 6288741u          /* the decrypted EBOOT, bytes */
extern const uint8_t rom_eboot_sha256[32];

typedef enum {
    ROM_OK = 0,
    ROM_ERR_OPEN,          /* can't open or read the file */
    ROM_ERR_NOT_ISO,       /* no ISO 9660 volume descriptor */
    ROM_ERR_NOT_PSP,       /* an ISO, but no PSP_GAME/PARAM.SFO */
    ROM_ERR_WRONG_GAME,    /* another game, or another region */
    ROM_ERR_MISSING_FILES, /* Carnage Heart EXA, but files the port needs are missing */
    ROM_ERR_WRITE,         /* can't write to the data folder (full disk?) */
    ROM_ERR_CANCELLED,     /* the player closed the window */
    ROM_ERR_NOT_ELF,       /* the EBOOT picked isn't an ELF */
    ROM_ERR_ENCRYPTED,     /* it is the disc's encrypted EBOOT.BIN */
    ROM_ERR_WRONG_EBOOT,   /* an ELF, but not this game's EBOOT */
} RomResult;

/* ---- SHA-256 (hand-written, FIPS 180-4) ---- */
typedef struct {
    uint32_t h[8];
    uint64_t len;
    uint8_t buf[64];
    size_t n;
} RomSha256;
void rom_sha256_init(RomSha256 *s);
void rom_sha256_update(RomSha256 *s, const void *data, size_t n);
void rom_sha256_final(RomSha256 *s, uint8_t out[32]);

/* ---- ISO 9660 ---- */
typedef struct RomIso RomIso;
/* Opens an ISO image (2048-byte sectors). NULL with a message on failure. */
RomIso *rom_iso_open(const char *path, RomResult *res, char *msg, size_t msgsize);
void rom_iso_close(RomIso *iso);
/* A file or folder by its path ("PSP_GAME/PARAM.SFO"); names compare without case
 * and without the ";1" version. */
bool rom_iso_stat(RomIso *iso, const char *path, uint32_t *lba, uint32_t *size, bool *is_dir);
/* A whole file of at most `max` bytes, in a new buffer (SDL_free it). */
void *rom_iso_load(RomIso *iso, const char *path, size_t max, size_t *size);

/* PARAM.SFO: the string value of `key`. */
bool rom_sfo_string(const void *sfo, size_t size, const char *key, char *out, size_t outsize);

/* ---- checks and copying ---- */
/* Is it Carnage Heart EXA NPUH-10188 with the files the port reads? */
RomResult rom_check_iso(RomIso *iso, char *msg, size_t msgsize);
/* Called while copying; false cancels. */
typedef bool (*RomProgress)(uint64_t done, uint64_t total, void *userdata);
/* Copies PSP_GAME (without SYSDIR: the encrypted program and a firmware update) into
 * `dest`/PSP_GAME. `dest` ends in a separator. */
RomResult rom_extract(RomIso *iso, const char *dest, RomProgress progress, void *userdata, char *msg,
                      size_t msgsize);
/* The decrypted EBOOT? (size + SHA-256; the encrypted one is told apart.) */
RomResult rom_check_eboot_data(const void *data, size_t n, char *msg, size_t msgsize);
RomResult rom_check_eboot_file(const char *path, char *msg, size_t msgsize);
/* Checks `src` and copies it to `dest_dir`EBOOT.elf. */
RomResult rom_install_eboot(const char *src, const char *dest_dir, char *msg, size_t msgsize);
/* If the ISO's own PSP_GAME/SYSDIR/EBOOT.BIN is already the decrypted one (a patched
 * ISO), copies it to `dest_dir`EBOOT.elf. */
bool rom_install_iso_eboot(RomIso *iso, const char *dest_dir);

/* ---- folders ---- */
/* data/game/ in the data folder (portable.h), ending in a separator. */
const char *rom_game_dir(void);
bool rom_dir_has_disc(const char *dir);  /* dir/PSP_GAME/USRDIR/chexa.idx */
bool rom_dir_has_eboot(const char *dir); /* dir/EBOOT.elf */
/* Deletes a folder and everything in it (only used on the port's own data/game*). */
bool rom_remove_tree(const char *dir);
/* The F1 menu's "Set up again from an ISO": a marker file in the data folder that the
 * next start sees. */
bool rom_setup_request_redo(void);
bool rom_setup_redo_requested(void);
void rom_setup_clear_redo(void);

/* ---- interactive ---- */
typedef struct {
    const char *iso;   /* --iso PATH or a path dropped onto the exe, or NULL */
    const char *eboot; /* --eboot PATH, or NULL */
    bool need_disc;    /* copy the disc's files (else only the EBOOT is missing) */
    bool redo;         /* --reset-iso / the F1 button: replace data/game */
    bool headless;     /* no window: everything must come from the arguments */
} RomSetupArgs;
/* Runs the setup until rom_game_dir() holds what was asked for, or the player quits.
 * The old data/game is kept until the new one is complete. */
bool rom_setup_run(const RomSetupArgs *args);

#endif
