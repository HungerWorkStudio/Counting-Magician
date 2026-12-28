/* Magic: The Gathering game state. Plain C with no ESP-IDF in it, so it can be tested on a computer. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MTG_PLAYERS   8
#define MTG_COUNTERS  32
#define MTG_STACK     32
#define MTG_NAME      12
#define MTG_SPELL     24
#define MTG_PHASES    12
#define MTG_POISON    0                 /* counter 0 is poison: 10 of them flags the player */
#define MTG_CMDR_LOSS 21                /* combat damage from any one commander */

static const char *const mtg_phase_names[MTG_PHASES] = {
    "Untap", "Upkeep", "Draw", "Main phase 1", "Begin combat", "Declare attackers",
    "Declare blockers", "Combat damage", "End of combat", "Main phase 2", "End step", "Cleanup" };
static const char *const mtg_kind_names[] = {
    "Creature", "Instant", "Sorcery", "Artifact", "Enchantment", "Planeswalker", "Activated ability", "Triggered ability" };
#define MTG_KINDS ((int)(sizeof(mtg_kind_names) / sizeof(mtg_kind_names[0])))

typedef struct {
    char name[MTG_NAME + 1];
    int16_t life;
    uint8_t out;
    uint16_t counter[MTG_COUNTERS];
    uint16_t cmdr[MTG_PLAYERS][2];      /* damage taken from each player's commander, and from their partner */
    uint8_t partner;                    /* this player has two commanders */
} mtg_player_t;
typedef struct { uint8_t who, kind; char name[MTG_SPELL + 1]; } mtg_spell_t;
typedef struct {
    uint8_t n, active, phase, depth, use_phases, use_stack;
    int16_t start_life;
    uint16_t turn;
    mtg_player_t p[MTG_PLAYERS];
    mtg_spell_t stack[MTG_STACK];       /* [depth - 1] is the top */
} mtg_t;

static int mtg_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void mtg_new(mtg_t *g, int players, int life)
{
    const bool was = g->n != 0;                       /* keep names and options between games */
    const uint8_t ph = was ? g->use_phases : 1, st = was ? g->use_stack : 1;
    char names[MTG_PLAYERS][MTG_NAME + 1];
    for (int i = 0; i < MTG_PLAYERS; i++) {
        if (was) memcpy(names[i], g->p[i].name, sizeof(names[i]));
        else snprintf(names[i], sizeof(names[i]), "Player %c", (char)('1' + i));
    }
    memset(g, 0, sizeof(*g));
    g->n = (uint8_t)mtg_clamp(players, 2, MTG_PLAYERS);
    g->start_life = (int16_t)life; g->turn = 1; g->use_phases = ph; g->use_stack = st;
    for (int i = 0; i < MTG_PLAYERS; i++) { memcpy(g->p[i].name, names[i], sizeof(names[i])); g->p[i].life = (int16_t)life; }
}
static void mtg_life(mtg_t *g, int who, int d) { g->p[who].life = (int16_t)mtg_clamp(g->p[who].life + d, -999, 999); }
static void mtg_counter(mtg_t *g, int who, int c, int d) { g->p[who].counter[c] = (uint16_t)mtg_clamp(g->p[who].counter[c] + d, 0, 999); }
/* commander damage is damage, so life moves with it */
static void mtg_cmdr(mtg_t *g, int who, int from, int which, int d)
{
    const int was = g->p[who].cmdr[from][which], now = mtg_clamp(was + d, 0, 999);
    g->p[who].cmdr[from][which] = (uint16_t)now;
    mtg_life(g, who, was - now);
}
static int mtg_cmdr_max(const mtg_t *g, int who)
{
    int m = 0;
    for (int i = 0; i < g->n; i++) for (int k = 0; k < 2; k++) if (g->p[who].cmdr[i][k] > m) m = g->p[who].cmdr[i][k];
    return m;
}
static bool mtg_losing(const mtg_t *g, int who)
{
    return g->p[who].life <= 0 || g->p[who].counter[MTG_POISON] >= 10 || mtg_cmdr_max(g, who) >= MTG_CMDR_LOSS;
}

/* seat order, skipping players who are out */
static void mtg_next_turn(mtg_t *g)
{
    for (int k = 1; k <= g->n; k++) {
        const int i = (g->active + k) % g->n;
        if (!g->p[i].out) { g->active = (uint8_t)i; break; }
    }
    if (g->turn < 9999) g->turn++;
    g->phase = 0;
}
/* false: the stack has to be emptied first */
static bool mtg_advance(mtg_t *g)
{
    if (g->use_stack && g->depth) return false;
    if (g->use_phases && g->phase + 1 < MTG_PHASES) g->phase++;
    else mtg_next_turn(g);
    return true;
}
static void mtg_back(mtg_t *g) { if (g->phase) g->phase--; }
static bool mtg_push(mtg_t *g, int who, int kind)
{
    if (g->depth >= MTG_STACK) return false;
    mtg_spell_t *s = &g->stack[g->depth++];
    memset(s, 0, sizeof(*s));
    s->who = (uint8_t)who; s->kind = (uint8_t)kind;
    return true;
}
static void mtg_remove(mtg_t *g, int i)                /* resolved or countered */
{
    if (i < 0 || i >= g->depth) return;
    memmove(&g->stack[i], &g->stack[i + 1], (size_t)(g->depth - i - 1) * sizeof(g->stack[0]));
    g->depth--;
}
/* a saved game from the card is only used if every index in it is in range */
static bool mtg_valid(mtg_t *g)
{
    if (g->n < 2 || g->n > MTG_PLAYERS || g->active >= g->n || g->phase >= MTG_PHASES || g->depth > MTG_STACK) return false;
    for (int i = 0; i < MTG_PLAYERS; i++) g->p[i].name[MTG_NAME] = 0;
    for (int i = 0; i < g->depth; i++) {
        if (g->stack[i].who >= g->n || g->stack[i].kind >= MTG_KINDS) return false;
        g->stack[i].name[MTG_SPELL] = 0;
    }
    return true;
}
