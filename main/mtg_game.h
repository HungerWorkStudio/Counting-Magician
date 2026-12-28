/* Magic: The Gathering game state. Plain C with no ESP-IDF in it, so it can be tested on a computer. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MTG_PLAYERS   8
#define MTG_COUNTERS  32               /* counter types */
#define MTG_SLOTS     32               /* counters one player can have, poison included */
#define MTG_LABELS    32               /* names typed for counters */
#define MTG_LABEL     12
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
    "Creature", "Instant", "Sorcery", "Artifact", "Enchantment", "Planeswalker", "Activated ability", "Triggered ability",
    "Declare attackers", "Declare blockers", "Combat damage" };
#define MTG_KINDS  ((int)(sizeof(mtg_kind_names) / sizeof(mtg_kind_names[0])))
#define MTG_SPELLS 8                    /* the kinds before the three combat ones */
enum { MTG_ATTACK = MTG_SPELLS, MTG_BLOCK, MTG_DAMAGE };
#define MTG_NOBODY 0xFF

typedef struct { uint8_t type, label; uint16_t value; } mtg_slot_t;   /* label: 0 = the type's name, else labels[label - 1] */
typedef struct {
    char name[MTG_NAME + 1];
    int16_t life;
    uint8_t out, partner, colors, ns;   /* colors: bits W U B R G colorless; ns: slots in use */
    mtg_slot_t slot[MTG_SLOTS];         /* slot[0] is always poison */
    uint16_t cmdr[MTG_PLAYERS][2];      /* damage taken from each player's commander, and from their partner */
} mtg_player_t;
typedef struct { uint8_t who, kind, target; char name[MTG_SPELL + 1]; } mtg_spell_t;
typedef struct {
    uint8_t n, active, phase, depth, use_phases, use_stack, dark, commander;
    uint8_t rev, init_low, low_flash, full_every;   /* rev: turns go down the seats */
    int16_t start_life;
    uint16_t turn;
    mtg_player_t p[MTG_PLAYERS];
    mtg_spell_t stack[MTG_STACK];       /* [depth - 1] is the top */
    char labels[MTG_LABELS][MTG_LABEL + 1];
} mtg_t;

static int mtg_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void mtg_new(mtg_t *g, int players, int life, bool commander)
{
    const bool was = g->n != 0;                       /* keep names, colors and options between games */
    const uint8_t ph = was ? g->use_phases : 1, st = was ? g->use_stack : 1, dark = g->dark;
    const uint8_t low = g->init_low, flash = g->low_flash, every = was ? g->full_every : 10;
    char names[MTG_PLAYERS][MTG_NAME + 1];
    uint8_t colors[MTG_PLAYERS];
    for (int i = 0; i < MTG_PLAYERS; i++) {
        if (was) memcpy(names[i], g->p[i].name, sizeof(names[i]));
        else snprintf(names[i], sizeof(names[i]), "Player %c", (char)('1' + i));
        colors[i] = was ? g->p[i].colors : 0;
    }
    memset(g, 0, sizeof(*g));
    g->n = (uint8_t)mtg_clamp(players, 2, MTG_PLAYERS);
    g->start_life = (int16_t)life; g->turn = 1; g->use_phases = ph; g->use_stack = st; g->dark = dark; g->commander = commander;
    g->init_low = low; g->low_flash = flash; g->full_every = every;
    for (int i = 0; i < MTG_PLAYERS; i++) {
        memcpy(g->p[i].name, names[i], sizeof(names[i]));
        g->p[i].life = (int16_t)life; g->p[i].colors = colors[i]; g->p[i].ns = 1;
    }
}
/* the number to store in a slot for this name; 0 (the type's own name) if empty or there's no room */
static int mtg_label(mtg_t *g, const char *name)
{
    if (!name || !name[0]) return 0;
    bool used[MTG_LABELS] = { false };
    for (int i = 0; i < MTG_PLAYERS; i++) for (int k = 0; k < g->p[i].ns; k++) if (g->p[i].slot[k].label) used[g->p[i].slot[k].label - 1] = true;
    for (int i = 0; i < MTG_LABELS; i++) if (used[i] && !strncmp(g->labels[i], name, MTG_LABEL)) return i + 1;
    for (int i = 0; i < MTG_LABELS; i++) if (!used[i]) { snprintf(g->labels[i], sizeof(g->labels[i]), "%.12s", name); return i + 1; }
    return 0;
}
static bool mtg_add(mtg_t *g, int who, int type, const char *name)
{
    mtg_player_t *p = &g->p[who];
    if (p->ns >= MTG_SLOTS) return false;
    const int label = mtg_label(g, name);
    p->slot[p->ns++] = (mtg_slot_t){ (uint8_t)type, (uint8_t)label, 0 };
    return true;
}
static void mtg_drop(mtg_t *g, int who, int k)         /* poison stays */
{
    mtg_player_t *p = &g->p[who];
    if (k < 1 || k >= p->ns) return;
    memmove(&p->slot[k], &p->slot[k + 1], (size_t)(p->ns - k - 1) * sizeof(p->slot[0]));
    p->ns--;
}
static void mtg_life(mtg_t *g, int who, int d) { g->p[who].life = (int16_t)mtg_clamp(g->p[who].life + d, -999, 999); }
static void mtg_counter(mtg_t *g, int who, int k, int d) { g->p[who].slot[k].value = (uint16_t)mtg_clamp(g->p[who].slot[k].value + d, 0, 999); }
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
    return g->p[who].life <= 0 || g->p[who].slot[0].value >= 10 || mtg_cmdr_max(g, who) >= MTG_CMDR_LOSS;
}

/* Initiative: of the players in mask, those holding the best roll. One bit left: that player won. */
static int mtg_best(const uint8_t *roll, int mask, bool low)
{
    int best = 0, out = 0;
    for (int i = 0; i < MTG_PLAYERS; i++) {
        if (!(mask >> i & 1)) continue;
        if (!out || (low ? roll[i] < best : roll[i] > best)) { best = roll[i]; out = 1 << i; }
        else if (roll[i] == best) out |= 1 << i;
    }
    return out;
}
static void mtg_start(mtg_t *g, int who, bool rev) { g->active = (uint8_t)who; g->rev = rev; g->phase = 0; }

/* seat order (or the reverse), skipping players who are out */
static void mtg_next_turn(mtg_t *g)
{
    for (int k = 1; k <= g->n; k++) {
        const int i = (g->active + k * (g->rev ? g->n - 1 : 1)) % g->n;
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
/* one step back, into the previous player's turn if need be */
static void mtg_back(mtg_t *g)
{
    if (g->use_phases && g->phase) { g->phase--; return; }
    if (g->turn <= 1) return;
    for (int k = 1; k <= g->n; k++) {
        const int i = (g->active + k * (g->rev ? 1 : g->n - 1)) % g->n;
        if (!g->p[i].out) { g->active = (uint8_t)i; break; }
    }
    g->turn--;
    g->phase = g->use_phases ? MTG_PHASES - 1 : 0;
}
static bool mtg_push(mtg_t *g, int who, int kind)
{
    if (g->depth >= MTG_STACK) return false;
    mtg_spell_t *s = &g->stack[g->depth++];
    memset(s, 0, sizeof(*s));
    s->who = (uint8_t)who; s->kind = (uint8_t)kind; s->target = MTG_NOBODY;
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
    if (g->n < 2 || g->n > MTG_PLAYERS || g->active >= g->n || g->phase >= MTG_PHASES || g->depth > MTG_STACK || g->commander > 1) return false;
    if (g->rev > 1 || g->init_low > 1 || g->low_flash > 1 || g->full_every < 1 || g->full_every > 40) return false;
    for (int i = 0; i < MTG_PLAYERS; i++) {
        mtg_player_t *p = &g->p[i];
        p->name[MTG_NAME] = 0;
        if (p->ns < 1 || p->ns > MTG_SLOTS || p->partner > 1) return false;
        for (int k = 0; k < p->ns; k++) if (p->slot[k].type >= MTG_COUNTERS || p->slot[k].label > MTG_LABELS) return false;
    }
    for (int i = 0; i < MTG_LABELS; i++) g->labels[i][MTG_LABEL] = 0;
    for (int i = 0; i < g->depth; i++) {
        if (g->stack[i].who >= g->n || g->stack[i].kind >= MTG_KINDS ||
            (g->stack[i].target != MTG_NOBODY && g->stack[i].target >= g->n)) return false;
        g->stack[i].name[MTG_SPELL] = 0;
    }
    return true;
}
