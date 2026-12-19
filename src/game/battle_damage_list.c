/* CIndicatorDamageConsole: see battle_damage_list.h. */
#include "battle_damage_list.h"

#include <string.h>

#define MERGE_TIME 0.33333334f

void damage_list_reset(DamageList *d) { memset(d, 0, sizeof *d); }

/* CIndicatorList::PushBack (FUN_08b7ee4c) */
static void push(DamageList *d, int i)
{
    int end = ++d->end[i];
    if (end - d->begin[i] > DLIST_LINES) {
        d->begin[i] = end - DLIST_LINES;
        if (d->begin[i] >= DLIST_LINES) {
            d->end[i] = d->begin[i];
            d->begin[i] -= DLIST_LINES;
        }
    }
}

static DamageLine *back(DamageList *d, int i)
{
    return &d->line[i][(d->end[i] - 1) % DLIST_LINES];
}

void damage_list_update(DamageList *d, const BattleDamage *log, int n, float dt)
{
    int sum[DLIST_OKES][2] = {{0}};
    for (int i = 0; i < DLIST_OKES; i++)
        if (d->t[i] <= MERGE_TIME)
            d->t[i] += dt;
    for (int k = 0; k < n; k++) {
        if (log[k].attacker >= 0 && log[k].attacker < DLIST_OKES)
            sum[log[k].attacker][0] += log[k].amount;
        if (log[k].victim >= 0 && log[k].victim < DLIST_OKES)
            sum[log[k].victim][1] += log[k].amount;
    }
    /* FUN_08902cb0: add to the last line while it's fresh and of the same category */
    for (int i = 0; i < DLIST_OKES; i++) {
        if (d->t[i] > MERGE_TIME || d->end[i] - d->begin[i] <= 0)
            continue;
        DamageLine *l = back(d, i);
        for (int c = 0; c < 2; c++) {
            if (sum[i][c] <= 0 || !l->used || l->category != c)
                continue;
            l->value += sum[i][c];
            sum[i][c] = 0;
            if (l->value > DLIST_MAX) {
                sum[i][c] = l->value - DLIST_MAX;
                l->value = DLIST_MAX;
            }
            d->t[i] = 0.0f;
        }
    }
    /* FUN_08902b70: what's left makes new lines, HIT first */
    for (int i = 0; i < DLIST_OKES; i++)
        for (int c = 0; c < 2; c++) {
            if (sum[i][c] <= 0)
                continue;
            push(d, i);
            DamageLine *l = back(d, i);
            l->used = true;
            l->category = c;
            l->value = sum[i][c] > DLIST_MAX ? DLIST_MAX : sum[i][c];
            d->t[i] = 0.0f;
        }
}
