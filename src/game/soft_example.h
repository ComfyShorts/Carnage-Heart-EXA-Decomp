/* Software Setup's Example Solution (CLectureSampleAnswers, FUN_089326ac .. FUN_08933668):
 * the lessons' sample programs. CSoftDesignMngr's setup (FUN_08a82b8c) reads the list
 * from the pack's preset/lecture/answers.conf ([COMMON] path, then an [ANSWER] per
 * sample: lecture = the lesson's number, file, copy_type, comment); a sample's file is a
 * whole OKE card (0x1EC0 bytes) read from that path (FUN_08932f30). The list shows
 * the samples whose lesson card is done or being taken (FUN_08933538), named by the
 * card's title, each with its comment as the help line (FUN_08a83778). */
#ifndef GAME_SOFT_EXAMPLE_H
#define GAME_SOFT_EXAMPLE_H

#include <stdbool.h>

#include "okedb.h"

/* copy_type (CSoftDesignMngr modes 0x28 / 0x29 / 0x2A): the program only, cut to the
 * CPU being edited; the program and the hardware; those and the notes too. */
enum { EXAMPLE_PROGRAM, EXAMPLE_HARDWARE, EXAMPLE_NOTES };

#define EXAMPLE_MAX 48

typedef struct SoftExample {
    int lecture;   /* the lesson's number (lesson_card_of gives its card) */
    int copy_type; /* EXAMPLE_* */
    char file[0x40];
    char comment[0x100]; /* "\n" in the file is a line break */
} SoftExample;

/* The answers read from the pack (once; later calls return the same). */
int soft_example_count(void);
const SoftExample *soft_example_get(int i);
/* The sample's card from the pack; false when it can't be read. */
bool soft_example_card(const SoftExample *e, OkeDataBase *out);

/* For tests: parse a .conf's text into the list (replacing it). */
int soft_example_parse(const char *text, long len);

#endif
