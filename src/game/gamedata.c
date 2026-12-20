/* See gamedata.h. Only the program headers are used: each PT_LOAD segment maps file
 * bytes to an address range, and pointers inside the data are plain addresses in
 * that same space (the module is relocatable, loaded at 0x08804000 on the PSP). */
#include "gamedata.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>

typedef struct Segment {
    uint32_t vaddr, size, offset;
} Segment;

static uint8_t *g_elf;
static size_t g_elf_size;
static Segment g_segs[4];
static int g_seg_count;

/* CDesignString's table: 0x13B pointers at Ghidra 0x08c7a868. */
#define DESIGN_STRING_TABLE 0x00476868u
#define DESIGN_STRING_COUNT 0x13B

/* The text segment ends at the data segment's start; a known string checks the file. */
#define CHECK_ADDR 0x00444098u /* "font/gothic.tbl" */

static void run_initializers(void);

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static const uint8_t *map(uint32_t addr, uint32_t len)
{
    for (int i = 0; i < g_seg_count; i++) {
        const Segment *s = &g_segs[i];
        if (addr >= s->vaddr && addr - s->vaddr + len <= s->size && s->offset + (addr - s->vaddr) + len <= g_elf_size)
            return g_elf + s->offset + (addr - s->vaddr);
    }
    return NULL;
}

bool gamedata_open(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        SDL_Log("[gamedata] %s not found: interface text won't be drawn (pass --elf FILE)", path);
        return false;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = size > 0x40 ? malloc((size_t)size) : NULL;
    if (!buf || fread(buf, 1, (size_t)size, f) != (size_t)size) {
        fclose(f);
        free(buf);
        SDL_Log("[gamedata] can't read %s", path);
        return false;
    }
    fclose(f);
    if (memcmp(buf, "\x7f" "ELF\x01\x01", 6) != 0) {
        free(buf);
        SDL_Log("[gamedata] %s is not a decrypted 32-bit ELF", path);
        return false;
    }
    uint32_t phoff = rd32(buf + 0x1C);
    unsigned phnum = buf[0x2C] | buf[0x2D] << 8;
    g_seg_count = 0;
    for (unsigned i = 0; i < phnum && g_seg_count < 4; i++) {
        const uint8_t *ph = buf + phoff + 32 * i;
        if (phoff + 32 * (i + 1) > (uint32_t)size)
            break;
        if (rd32(ph) != 1) /* PT_LOAD */
            continue;
        g_segs[g_seg_count++] = (Segment){rd32(ph + 8), rd32(ph + 16), rd32(ph + 4)};
    }
    g_elf = buf;
    g_elf_size = (size_t)size;
    const uint8_t *check = map(CHECK_ADDR, 16);
    if (!check || memcmp(check, "font/gothic.tbl", 16) != 0) {
        SDL_Log("[gamedata] %s doesn't look like this game's executable", path);
        free(g_elf);
        g_elf = NULL;
        g_seg_count = 0;
        return false;
    }
    SDL_Log("[gamedata] using %s for interface text", path);
    run_initializers();
    return true;
}

bool gamedata_available(void)
{
    return g_elf != NULL;
}

uint32_t gamedata_word(uint32_t addr, uint32_t fallback)
{
    const uint8_t *p = g_elf ? map(addr, 4) : NULL;
    return p ? rd32(p) : fallback;
}

const char *gamedata_string(uint32_t addr)
{
    const uint8_t *p = g_elf ? map(addr, 1) : NULL;
    if (!p)
        return NULL;
    /* Must end inside the segment. */
    for (uint32_t n = 0; map(addr + n, 1); n++)
        if (!p[n])
            return (const char *)p;
    return NULL;
}

const char *design_string(int id, int allow_fallback)
{
    if (id < 0 || id >= DESIGN_STRING_COUNT) {
        if (!allow_fallback)
            return NULL;
        id = 1;
    }
    uint32_t ptr = gamedata_word(DESIGN_STRING_TABLE + 4u * (uint32_t)id, 0);
    return ptr ? gamedata_string(ptr) : NULL;
}

/* ---- static initializers ----
 * Some of the game's tables are only finished when the module starts: a C++ static
 * constructor (listed in the module's constructor table) stores values the compiler
 * didn't fold into the data, so the file holds placeholders (often 0) there. The
 * port reads those tables straight from the file, so it runs the few constructors it
 * needs once, here, on its copy. They are straight-line stores of constants
 * (lui / ori / addiu / mtc1 then sw / swc1 up to jr ra); anything else stops the run
 * and nothing is changed. Addresses need no relocation: the file's code and data
 * use the same unrelocated addresses as the splat offsets. */
enum { MAX_STORES = 1024 };
static uint32_t g_store_at[MAX_STORES], g_store_val[MAX_STORES];

/* Decodes such a constructor into g_store_at / g_store_val (store address as the
 * code computes it, before any relocation); the count, or -1 for unexpected code. */
static int decode_constant_stores(uint32_t func)
{
    uint32_t *at = g_store_at, *val = g_store_val;
    uint32_t gpr[32] = {0}, fpr[32] = {0};
    int n = 0;
    bool last = false;
    for (uint32_t pc = func; pc < func + 0x4000; pc += 4) {
        const uint8_t *ip = map(pc, 4);
        if (!ip)
            return -1;
        uint32_t w = rd32(ip), op = w >> 26, rs = w >> 21 & 31, rt = w >> 16 & 31;
        uint32_t imm = w & 0xFFFF, simm = (uint32_t)(int32_t)(int16_t)imm;
        if (op == 0 && (w & 0x3F) == 8 && rs == 31) { /* jr ra: its delay slot, then done */
            if (last)
                return -1;
            last = true;
            continue;
        }
        if (w == 0) { /* nop */
            if (last)
                break;
            continue;
        }
        switch (op) {
        case 0x0F: gpr[rt] = imm << 16; break;                       /* lui */
        case 0x0D: gpr[rt] = gpr[rs] | imm; break;                   /* ori */
        case 0x09: gpr[rt] = gpr[rs] + simm; break;                  /* addiu */
        case 0x11:                                                   /* mtc1 */
            if (rs != 4)
                return -1;
            fpr[w >> 11 & 31] = gpr[rt];
            break;
        case 0x2B: case 0x39:                                        /* sw, swc1 */
            if (n == MAX_STORES)
                return -1;
            at[n] = gpr[rs] + simm;
            val[n++] = op == 0x2B ? gpr[rt] : fpr[rt];
            break;
        default:
            return -1;
        }
        gpr[0] = 0;
        if (last)
            break;
    }
    return last ? n : -1;
}

static bool run_constant_stores(uint32_t func)
{
    int n = decode_constant_stores(func);
    const uint32_t *at = g_store_at, *val = g_store_val;
    if (n < 0)
        return false;
    for (int i = 0; i < n; i++)
        if (!map(at[i], 4))
            return false;
    for (int i = 0; i < n; i++) {
        uint8_t *p = (uint8_t *)map(at[i], 4);
        p[0] = (uint8_t)val[i];
        p[1] = (uint8_t)(val[i] >> 8);
        p[2] = (uint8_t)(val[i] >> 16);
        p[3] = (uint8_t)(val[i] >> 24);
    }
    return true;
}

/* A constructor that fills a table the file has no bytes for (the module's .bss):
 * its stores address it relative to segment 1 (the HI16 / LO16 relocations of a
 * `lui 3; addiu -0x1b20` pair carry segment 1's base, so the splat address is that
 * base + the code's value). Every store must land in the table. */
#define SEGMENT1_BASE 0x0049BDF8u
bool gamedata_ctor_words(uint32_t func, uint32_t table, uint32_t count, uint32_t *out)
{
    if (!g_elf)
        return false;
    int n = decode_constant_stores(func);
    if (n < 0)
        return false;
    for (int i = 0; i < n; i++) {
        uint32_t a = g_store_at[i] + SEGMENT1_BASE;
        if (a < table || a - table >= 4u * count || (a - table) % 4u)
            return false;
    }
    for (int i = 0; i < n; i++)
        out[(g_store_at[i] + SEGMENT1_BASE - table) / 4u] = g_store_val[i];
    return true;
}

static void run_initializers(void)
{
    /* FUN_08814920: the bullet table at 0x08c69c74 (0x34 a row): each row's spread
     * cone (+0, +4, radians), turn rate (+0x20, radians a second), +0x24, and the
     * fall (+0x30: 9.8 for every bullet but the launcher shells). */
    static const uint32_t ctors[] = {0x00010920u};
    for (size_t i = 0; i < sizeof ctors / sizeof ctors[0]; i++)
        if (!run_constant_stores(ctors[i]))
            SDL_Log("[gamedata] static initializer 0x%08X not run (unexpected code)", ctors[i] + 0x08804000u);
}
