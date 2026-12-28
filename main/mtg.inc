/*
 * Magic: life totals, commander damage, counters, deck colors, turns, phases and the stack (rules in mtg_game.h).
 * Table: tap the left or right of a player for -1 / +1 (hold: 5), the middle or the name for their screen.
 * Printed keys: back / forward a phase, HOME to the table (from the table: leave, after asking). VOL+ undoes, VOL- is forward,
 * POWER is the menu. The game is saved after every change.
 */
#include "mtg_game.h"
#include "mtg_font.h"
#define MTG_SAVE    CUSTOM_DIR "/mtg.sav"
#define MTG_TMP     CUSTOM_DIR "/mtg.tmp"
#define MTG_NAMES   CUSTOM_DIR "/counters.txt"
#define MTG_MAGIC   0x3447544Du           /* "MTG4" */
#define MTG_UNDO    12
#define MT_BAR_Y    1074
#define MT_BAR_H    92
#define MT_GRID_Y   214
#define MT_GRID_H   852
#define MT_C_Y      344
#define MT_C_H      88
#define MT_PER_PAGE 16
static bool s_mt_home;                     /* HOME was pressed: back out to the table */

static mtg_t s_mt;
static mtg_t *s_mt_undo;                  /* a ring, held only while the app is open */
static int s_mt_uhead, s_mt_un;
static char s_mt_cname[MTG_COUNTERS][20], s_mt_cshort[MTG_COUNTERS][6];

static const char *const s_mt_defaults[MTG_COUNTERS] = {
    "Poison|Psn", "Energy|En", "Experience|XP", "Rad|Rad", "Ticket|Tkt", "Cmdr tax|Tax", "Monarch|Mon", "Initiative|Init",
    "Blessing|City", "Storm count|Strm", "White mana|W", "Blue mana|U", "Black mana|B", "Red mana|R", "Green mana|G", "Colorless|C",
    "Cards in hand|Hand", "Lands played|Land", "Creatures died|Died", "Treasure|Trs", "Clue|Clue", "Food|Food", "Blood|Bld", "+1/+1|+1",
    "-1/-1|-1", "Loyalty|Loy", "Charge|Chg", "Speed|Spd", "Ring tempts|Ring", "Dungeon room|Dgn", "Devotion|Dev", "Custom|Cst" };

static void mt_name(int i, const char *line)          /* "Name" or "Name|Short" */
{
    const char *bar = strchr(line, '|');
    const int n = bar ? (int)(bar - line) : (int)strlen(line);
    snprintf(s_mt_cname[i], sizeof(s_mt_cname[i]), "%.*s", n, line);
    snprintf(s_mt_cshort[i], sizeof(s_mt_cshort[i]), "%.4s", bar ? bar + 1 : line);
}
/* custom/counters.txt, one counter a line, replaces the names; it is written on first use so it can be edited */
static void mt_names(void)
{
    for (int i = 0; i < MTG_COUNTERS; i++) mt_name(i, s_mt_defaults[i]);
    FILE *f = fopen(MTG_NAMES, "r");
    if (!f) {
        if ((f = fopen(MTG_NAMES, "w"))) { for (int i = 0; i < MTG_COUNTERS; i++) fprintf(f, "%s\n", s_mt_defaults[i]); fclose(f); }
        return;
    }
    char line[64];
    for (int i = 0; i < MTG_COUNTERS && fgets(line, sizeof(line), f); i++) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0]) mt_name(i, line);
    }
    fclose(f);
}
static void mt_save(void)
{
    FILE *f = fopen(MTG_TMP, "wb");
    if (!f) return;
    const uint32_t head[2] = { MTG_MAGIC, sizeof(s_mt) };
    bool ok = fwrite(head, sizeof(head), 1, f) == 1 && fwrite(&s_mt, sizeof(s_mt), 1, f) == 1;
    ok = fclose(f) == 0 && ok;
    if (!ok) return;
    remove(MTG_SAVE);                                  /* FAT can't rename over a file */
    rename(MTG_TMP, MTG_SAVE);
}
static bool mt_read(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    uint32_t head[2];
    mtg_t g;
    const bool ok = fread(head, sizeof(head), 1, f) == 1 && head[0] == MTG_MAGIC && head[1] == sizeof(g) &&
                    fread(&g, sizeof(g), 1, f) == 1 && mtg_valid(&g);
    fclose(f);
    if (ok) s_mt = g;
    return ok;
}
/* call before a change; mt_save() after it */
static void mt_mark(void)
{
    if (!s_mt_undo || !s_mt.n) return;                  /* nothing to go back to before the first game */
    s_mt_undo[s_mt_uhead] = s_mt;
    s_mt_uhead = (s_mt_uhead + 1) % MTG_UNDO;
    if (s_mt_un < MTG_UNDO) s_mt_un++;
}
static bool mt_undo(void)
{
    if (!s_mt_un) return false;
    s_mt_uhead = (s_mt_uhead + MTG_UNDO - 1) % MTG_UNDO;
    const mtg_t now = s_mt;
    s_mt = s_mt_undo[s_mt_uhead];                      /* settings aren't game moves: keep them */
    s_mt.dark = now.dark; s_mt.init_low = now.init_low; s_mt.low_flash = now.low_flash; s_mt.full_every = now.full_every;
    s_mt_un--;
    mt_save();
    return true;
}

static void mt_button(int x, int y, int w, int h, const char *label, bool on)
{
    if (on) fb_rect(x, y, w, h, L_LIGHT);
    fb_frame(x, y, w, h, on ? 4 : 2, L_BLACK);
    font_text_c(&font_b31, x + w / 2, y + h / 2 + 11, label, 3);
}
static void mt_bar(const char *const *labels, int n)
{
    for (int k = 0; k < n; k++) mt_button(12 + k * (660 / n), MT_BAR_Y, 660 / n - 8, MT_BAR_H, labels[k], false);
}
static int mt_bar_hit(const event_t *e, int n)
{
    if (e->type != EV_TAP || e->y < MT_BAR_Y - 6 || e->y >= MT_BAR_Y + MT_BAR_H + 2 || e->x < 12) return -1;
    const int k = (e->x - 12) / (660 / n);
    return k < n ? k : -1;
}

/* names for the three keys printed below the screen, each above its key (kept above row 1196, see show_full) */
#define MT_K_HOME 36
#define MT_K_BACK 444
#define MT_K_FWD  616
static void mt_arrow(int x, int y, int dir)             /* dir -1 left, 1 right, 0 down */
{
    for (int i = 0; i < 9; i++) {
        if (dir) fb_rect(x + (dir < 0 ? i : -i), y - i, 1, 2 * i + 1, L_BLACK);
        else fb_rect(x - i, y - i + 4, 2 * i + 1, 1, L_BLACK);
    }
}
static void mt_keys(const char *home, bool steps)
{
    fb_rect(12, 1169, 660, 1, L_BLACK);
    font_text(&font_b24, 10, 1193, home, 3, 0);
    mt_arrow(10 + font_width(&font_b24, home) + 16, 1184, 0);
    if (!steps) return;
    const char *what = s_mt.use_phases ? "phase" : "turn";
    char s[24];
    snprintf(s, sizeof(s), "Prev %s", what);
    int w = font_width(&font_b24, s);
    font_text(&font_b24, MT_K_BACK - w / 2 + 8, 1193, s, 3, 0);
    mt_arrow(MT_K_BACK - w / 2 - 8, 1184, -1);
    snprintf(s, sizeof(s), "Next %s", what);
    w = font_width(&font_b24, s);
    const int fwd = mtg_clamp(MT_K_FWD, 0, SCR_W - 12 - w / 2);   /* keep the arrow on the screen */
    font_text(&font_b24, fwd - w / 2 - 8, 1193, s, 3, 0);
    mt_arrow(fwd + w / 2 + 8, 1184, 1);
}
/* around each redraw of a whole screen: with Low flash on, only the pixels that changed are driven */
static void mt_begin(void)
{
    s_pu_ready = s_low_flash && s_partials_since_full < s_full_every &&
                 (pu_begin(0, 0, SCR_W, 1196) || pu_begin_all(0, 0, SCR_W, 1196));
}
static void mt_apply(void) { s_invert = s_mt.dark; s_low_flash = s_mt.low_flash; s_full_every = s_mt.full_every; }

static int mt_pick(const char *const *rows, int n, const char *title)
{
    const int c = gb_menu(rows, NULL, n, 8, title);
    if (c < 0 && s_last_ev == EV_HOME) s_mt_home = true;
    return c;
}
static bool mt_text(const char *title, const char *hint, const char *start, char *out, size_t n)
{
    s_kb_ok = "Save";
    const bool ok = edit_text_ex(title, hint, start, out, n, true);
    if (!ok && s_last_ev == EV_HOME) s_mt_home = true;
    return ok;
}
/* back (-1) or forward (+1) a phase; false if the stack has to be emptied first */
static bool mt_step(int dir)
{
    if (dir > 0 && s_mt.use_stack && s_mt.depth) return false;
    mt_mark();
    if (dir > 0) mtg_advance(&s_mt); else mtg_back(&s_mt);
    mt_save();
    return true;
}
static void mt_where(char *s, size_t n)                 /* "Upkeep - Ann's turn" */
{
    if (s_mt.use_phases) snprintf(s, n, "%s - %s's turn", mtg_phase_names[s_mt.phase], s_mt.p[s_mt.active].name);
    else snprintf(s, n, "Turn %d - %s's turn", s_mt.turn, s_mt.p[s_mt.active].name);
}

/* ---- deck color symbols: simple shapes of our own, 36 px across (sun, drop, skull, flame, tree, diamond) ---- */
static void mt_disc(int cx, int cy, int r, int level)
{
    for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++) if (x * x + y * y <= r * r) fb_px(cx + x, cy + y, level);
}
static void mt_poly(int cx, int cy, const int8_t (*v)[2], int n, int level)
{
    for (int y = -18; y <= 18; y++) {
        int xs[12], m = 0;
        for (int i = 0, j = n - 1; i < n; j = i++)
            if ((v[i][1] > y) != (v[j][1] > y)) xs[m++] = v[i][0] + (y - v[i][1]) * (v[j][0] - v[i][0]) / (v[j][1] - v[i][1]);
        for (int a = 1; a < m; a++) for (int b = a; b && xs[b] < xs[b - 1]; b--) { const int t = xs[b]; xs[b] = xs[b - 1]; xs[b - 1] = t; }
        for (int a = 0; a + 1 < m; a += 2) fb_rect(cx + xs[a], cy + y, xs[a + 1] - xs[a] + 1, 1, level);
    }
}
static void mt_symbol(int cx, int cy, int c)
{
    mt_disc(cx, cy, 18, L_BLACK);
    mt_disc(cx, cy, 16, L_WHITE);
    if (c == 0) {                                        /* white: sun */
        static const int8_t d[8][2] = { {0,-10}, {7,-7}, {10,0}, {7,7}, {0,10}, {-7,7}, {-10,0}, {-7,-7} };
        mt_disc(cx, cy, 5, L_BLACK);
        for (int i = 0; i < 8; i++) { mt_disc(cx + d[i][0], cy + d[i][1], 2, L_BLACK); mt_disc(cx + d[i][0] * 5 / 4, cy + d[i][1] * 5 / 4, 1, L_BLACK); }
    } else if (c == 1) {                                 /* blue: drop */
        static const int8_t v[3][2] = { {0,-13}, {8,3}, {-8,3} };
        mt_poly(cx, cy, v, 3, L_BLACK); mt_disc(cx, cy + 4, 8, L_BLACK);
    } else if (c == 2) {                                 /* black: skull */
        mt_disc(cx, cy - 2, 10, L_BLACK); fb_rect(cx - 5, cy + 5, 11, 7, L_BLACK);
        mt_disc(cx - 4, cy - 2, 3, L_WHITE); mt_disc(cx + 4, cy - 2, 3, L_WHITE);
        fb_rect(cx - 2, cy + 8, 1, 4, L_WHITE); fb_rect(cx + 2, cy + 8, 1, 4, L_WHITE);
    } else if (c == 3) {                                 /* red: flame */
        static const int8_t v[9][2] = { {0,-14}, {5,-5}, {9,-7}, {10,4}, {5,12}, {-5,12}, {-10,4}, {-8,-7}, {-3,-2} };
        mt_poly(cx, cy, v, 9, L_BLACK); mt_disc(cx, cy + 6, 3, L_WHITE);
    } else if (c == 4) {                                 /* green: tree */
        mt_disc(cx, cy - 6, 7, L_BLACK); mt_disc(cx - 6, cy, 6, L_BLACK); mt_disc(cx + 6, cy, 6, L_BLACK);
        fb_rect(cx - 2, cy - 2, 5, 15, L_BLACK);
    } else {                                             /* colorless: diamond */
        static const int8_t o[4][2] = { {0,-12}, {10,0}, {0,12}, {-10,0} }, in[4][2] = { {0,-7}, {6,0}, {0,7}, {-6,0} };
        mt_poly(cx, cy, o, 4, L_BLACK); mt_poly(cx, cy, in, 4, L_WHITE);
    }
}
static void mt_symbols(int cx, int cy, int colors)      /* centered on cx */
{
    int n = 0;
    for (int c = 0; c < 6; c++) n += (colors >> c) & 1;
    int x = cx - (n - 1) * 21;
    for (int c = 0; c < 6; c++) if (colors >> c & 1) { mt_symbol(x, cy, c); x += 42; }
}

/* ---------------- the table ---------------- */
static void mt_tile_rect(int i, int *x, int *y, int *w, int *h)
{
    const int cols = s_mt.n <= 3 ? 1 : 2, rows = (s_mt.n + cols - 1) / cols;
    *w = 660 / cols; *h = MT_GRID_H / rows;
    *x = 12 + i % cols * *w; *y = MT_GRID_Y + i / cols * *h;
}
static void mt_tile(int i)
{
    int x, y, w, h;
    mt_tile_rect(i, &x, &y, &w, &h);
    const mtg_player_t *p = &s_mt.p[i];
    const bool on = i == s_mt.active;
    x += 4; y += 4; w -= 8; h -= 8;
    if (on) fb_rect(x, y, w, 46, L_LIGHT);
    fb_frame(x, y, w, h, on ? 7 : 2, L_BLACK);
    font_text(&font_b31, x + 14, y + 35, p->name, 3, w - 140);
    const char *flag = p->out ? "OUT" : mtg_losing(&s_mt, i) ? "LOSES?" : on ? "TURN" : "";
    font_text_r(&font_b24, x + w - 14, y + 33, flag, 3);
    char s[16];
    snprintf(s, sizeof(s), "%d", p->life);
    const int mid = y + h / 2 + (h < 260 ? -7 : -14);
    font_text_c(&font_life, x + w / 2, mid + 43, s, p->out ? 1 : 3);
    font_text_c(&font_title, x + 30, mid + 14, "-", 2);
    font_text_c(&font_title, x + w - 30, mid + 14, "+", 2);
    mt_symbols(x + w / 2, mid + (h < 260 ? 62 : 68), p->colors);
    /* counters in use, as many as fit */
    int cx = x + 14, shown = 0, used = 0;
    for (int k = 0; k < p->ns; k++) used += p->slot[k].value != 0;
    if (mtg_cmdr_max(&s_mt, i)) {                        /* the most from any one commander */
        snprintf(s, sizeof(s), "Cmdr %d", mtg_cmdr_max(&s_mt, i));
        font_text(&font_b24, cx, y + h - 7, s, 3, 0);
        cx += font_width(&font_b24, s) + 20;
    }
    for (int k = 0; k < p->ns; k++) {
        const mtg_slot_t *c = &p->slot[k];
        if (!c->value) continue;
        char chip[24];
        snprintf(chip, sizeof(chip), "%.6s %d", c->label ? s_mt.labels[c->label - 1] : s_mt_cshort[c->type], c->value);
        const int cw = font_width(&font_b24, chip);
        if (cx + cw > x + w - 66) break;
        font_text(&font_b24, cx, y + h - 7, chip, 3, 0);
        cx += cw + 20; shown++;
    }
    if (used > shown) { snprintf(s, sizeof(s), "+%d", used - shown); font_text_r(&font_b24, x + w - 14, y + h - 7, s, 3); }
}
static void mt_draw_table(const char *note)
{
    char s[64];
    snprintf(s, sizeof(s), "Turn %d", s_mt.turn);
    draw_header(s);
    fb_frame(16, 104, 652, 100, 3, L_BLACK);
    font_text(&font_b38, 34, 148, s_mt.use_phases ? mtg_phase_names[s_mt.phase] : s_mt.p[s_mt.active].name, 3, 620);
    if (note) strlcpy(s, note, sizeof(s));
    else if (s_mt.use_phases) snprintf(s, sizeof(s), "%s's turn - step %d of %d", s_mt.p[s_mt.active].name, s_mt.phase + 1, MTG_PHASES);
    else strlcpy(s, "has the turn", sizeof(s));
    font_text(&font_small, 36, 188, s, 3, 620);
    for (int i = 0; i < s_mt.n; i++) mt_tile(i);
    char st[20];
    snprintf(st, sizeof(st), "Stack (%d)", s_mt.depth);
    const char *bar[3] = { "Undo", "Menu", st };
    mt_bar(bar, s_mt.use_stack ? 3 : 2);
    mt_keys("Exit", true);
}
static void mt_redraw_table(int x, int y, int w, int h)     /* only that part of the panel changes */
{
    partial_prepare(x, y, w, h);
    mt_draw_table(NULL);
    partial_show();
}

/* ---------------- one player ---------------- */
static void mt_player_life(int who)
{
    char s[16];
    static const char *const b[4] = { "-5", "-1", "+1", "+5" };
    static const int bx[4] = { 12, 126, 456, 570 };
    for (int k = 0; k < 4; k++) mt_button(bx[k], 112, 102, 130, b[k], false);
    snprintf(s, sizeof(s), "%d", s_mt.p[who].life);
    font_text_c(&font_life, SCR_W / 2, 223, s, 3);
}
static void mt_counter_cell(int who, int pos, int k, bool editing)
{
    const int at = pos % MT_PER_PAGE, x = 12 + at % 2 * 330, y = MT_C_Y + at / 2 * MT_C_H;
    const mtg_slot_t *c = &s_mt.p[who].slot[k];
    const char *name = c->label ? s_mt.labels[c->label - 1] : s_mt_cname[c->type];
    if (c->value) fb_rect(x + 4, y + 4, 322, MT_C_H - 8, L_LIGHT);
    fb_frame(x + 4, y + 4, 322, MT_C_H - 8, c->value ? 4 : 2, L_BLACK);
    char s[8];
    snprintf(s, sizeof(s), "%d", c->value);
    if (!editing) { font_text_c(&font_title, x + 28, y + 60, "-", 3); font_text_c(&font_title, x + 306, y + 60, "+", 3); }
    font_text(&font_body, x + 52, y + 57, name, 3, 184);
    font_text_r(&font_b38, x + 284, y + 59, s, 3);
}
/* Commander games: a cell for each player's commander (two with partners), listed right after poison */
static int mt_sources(int *from, int *which)
{
    int n = 0;
    if (s_mt.commander) for (int i = 0; i < s_mt.n; i++)
        for (int k = 0; k <= s_mt.p[i].partner; k++) { from[n] = i; which[n] = k; n++; }
    return n;
}
static void mt_cmdr_cell(int who, int at, int from, int which)
{
    const int k = at % MT_PER_PAGE, x = 12 + k % 2 * 330, y = MT_C_Y + k / 2 * MT_C_H, v = s_mt.p[who].cmdr[from][which];
    if (v) fb_rect(x + 4, y + 4, 322, MT_C_H - 8, L_LIGHT);
    fb_frame(x + 4, y + 4, 322, MT_C_H - 8, v >= MTG_CMDR_LOSS ? 8 : v ? 4 : 2, L_BLACK);
    char s[32];
    font_text_c(&font_title, x + 28, y + 60, "-", 3);
    font_text(&font_small, x + 52, y + 34, "Commander", 3, 0);            /* small, so the name fits under it */
    if (s_mt.p[from].partner) {                          /* the A or B stays when the name is cut short */
        font_text(&font_b31, x + 52, y + 70, s_mt.p[from].name, 3, 160);
        font_text(&font_b31, x + 220, y + 70, which ? "B" : "A", 3, 0);
    } else font_text(&font_b31, x + 52, y + 70, s_mt.p[from].name, 3, 184);
    snprintf(s, sizeof(s), "%d", v);
    font_text_r(&font_b38, x + 284, y + 59, s, 3);
    font_text_c(&font_title, x + 306, y + 60, "+", 3);
}
/* The list on a player's screen: poison, commander damage, then the counters added. A cell at position pos is
 * either slot *slot, or (slot -1) damage from commander *from. */
static int mt_cells(int who)
{
    int from[MTG_PLAYERS * 2], which[MTG_PLAYERS * 2];
    return s_mt.p[who].ns + mt_sources(from, which);
}
static int mt_pages(int who) { return (mt_cells(who) + MT_PER_PAGE - 1) / MT_PER_PAGE; }
static void mt_cell_at(int pos, int *slot, int *from, int *which)
{
    int f[MTG_PLAYERS * 2], w[MTG_PLAYERS * 2];
    const int nc = mt_sources(f, w);
    *slot = -1;
    if (pos == 0) *slot = 0;
    else if (pos <= nc) { *from = f[pos - 1]; *which = w[pos - 1]; }
    else *slot = pos - nc;
}
static void mt_draw_player(int who, int page, bool editing)
{
    const mtg_player_t *p = &s_mt.p[who];
    draw_header(p->name);
    mt_player_life(who);
    mt_button(12, 256, 159, 76, "Give turn", who == s_mt.active);
    mt_button(179, 256, 159, 76, p->out ? "Back in" : "Knock out", p->out);
    mt_button(346, 256, 159, 76, "Colors", false);
    mt_button(513, 256, 159, 76, "Setup", false);
    const int cells = mt_cells(who), pages = mt_pages(who);
    for (int pos = page * MT_PER_PAGE; pos < cells && pos < (page + 1) * MT_PER_PAGE; pos++) {
        int slot, from = 0, which = 0;
        mt_cell_at(pos, &slot, &from, &which);
        if (slot >= 0) mt_counter_cell(who, pos, slot, editing);
        else mt_cmdr_cell(who, pos, from, which);
    }
    char f[80];
    if (editing) font_text_c(&font_small, SCR_W / 2, 1068, "Tap an added counter to rename or remove it.", 3);
    else if (pages > 1) { snprintf(f, sizeof(f), "Page %d of %d - swipe", page + 1, pages); font_text_c(&font_small, SCR_W / 2, 1068, f, 2); }
    else { mt_where(f, sizeof(f)); font_text_c(&font_small, SCR_W / 2, 1068, f, 2); }
    const char *bar[2] = { "Add counter", editing ? "Done" : "Edit" };
    mt_bar(bar, 2);
    mt_keys("Table", true);
}
static void mt_colors(int who)
{
    static const char *const names[6] = { "White", "Blue", "Black", "Red", "Green", "Colorless" };
    while (s_fatal == ESP_OK) {
        mt_begin();
        draw_header("Deck colors");
        for (int c = 0; c < 6; c++) {
            const int y = 130 + c * 124;
            const bool on = s_mt.p[who].colors >> c & 1;
            if (on) fb_rect(24, y + 6, SCR_W - 48, 112, L_LIGHT);
            fb_frame(24, y + 6, SCR_W - 48, 112, on ? 6 : 2, L_BLACK);
            mt_symbol(80, y + 62, c);
            font_text(&font_title, 130, y + 78, names[c], 3, 0);
            if (on) font_text_r(&font_b31, SCR_W - 48, y + 73, "Chosen", 3);
        }
        mt_button(12, MT_BAR_Y, 652, MT_BAR_H, "Done", false);
        mt_keys("Table", false);
        partial_show();
        for (;;) {
            const event_t e = wait_event(-1);
            if (e.type == EV_HOME) { s_mt_home = true; return; }
            if (e.type == EV_SELECT || (e.type == EV_TAP && e.y >= MT_BAR_Y - 6)) return;
            if (e.type == EV_TAP && e.y >= 130 && e.y < 130 + 6 * 124) {
                mt_mark(); s_mt.p[who].colors ^= (uint8_t)(1 << (e.y - 130) / 124); mt_save();
                break;
            }
            if (s_fatal != ESP_OK) return;
        }
    }
}
static void mt_setup_player(int who)
{
    const char *rows[] = { "Rename", s_mt.p[who].partner ? "Partner commanders: on" : "Partner commanders: off", "Cancel" };
    if (!s_mt.commander) rows[1] = "Cancel";
    const int c = mt_pick(rows, s_mt.commander ? 3 : 2, s_mt.p[who].name);
    char name[MTG_NAME + 1];
    if (c == 0 && mt_text("Player name", "Up to 12 letters.", s_mt.p[who].name, name, sizeof(name)) && name[0]) {
        mt_mark(); snprintf(s_mt.p[who].name, sizeof(s_mt.p[who].name), "%s", name); mt_save();
    }
    if (c == 1 && s_mt.commander) { mt_mark(); s_mt.p[who].partner = !s_mt.p[who].partner; mt_save(); }
}
static void mt_add_counter(int who)
{
    if (s_mt.p[who].ns >= MTG_SLOTS) return;
    const char *rows[MTG_COUNTERS - 1];
    rows[0] = "Type your own name";
    for (int i = 1; i < MTG_COUNTERS - 1; i++) rows[i] = s_mt_cname[i];
    int type = mt_pick(rows, MTG_COUNTERS - 1, "Add counter");
    if (type < 0) return;
    char name[MTG_LABEL + 1] = "";
    bool named = type == 0;
    if (!named) {
        const char *how[] = { "Add it", "Add it with my own name" };
        const int c = mt_pick(how, 2, s_mt_cname[type]);
        if (c < 0) return;
        named = c == 1;
    } else type = MTG_COUNTERS - 1;
    if (named && (!mt_text("Counter name", "Up to 12 letters.", "", name, sizeof(name)) || !name[0])) return;
    mt_mark(); mtg_add(&s_mt, who, type, name); mt_save();
}
static void mt_edit_counter(int who, int k)
{
    if (k == 0) return;                                  /* poison stays */
    static const char *const rows[] = { "Rename", "Remove", "Cancel" };
    const int c = mt_pick(rows, 3, "Counter");
    char name[MTG_LABEL + 1];
    const mtg_slot_t *sl = &s_mt.p[who].slot[k];
    if (c == 0 && mt_text("Counter name", "Up to 12 letters. Empty: the usual name.", sl->label ? s_mt.labels[sl->label - 1] : "", name, sizeof(name))) {
        mt_mark(); s_mt.p[who].slot[k].label = 0; s_mt.p[who].slot[k].label = (uint8_t)mtg_label(&s_mt, name); mt_save();
    }
    if (c == 1) { mt_mark(); mtg_drop(&s_mt, who, k); mt_save(); }
}
static void app_mtg_stack(void);
static void app_mtg_player(int who)
{
    int page = 0;
    bool editing = false;
    mt_begin();
    mt_draw_player(who, page, editing);
    partial_show();
    while (s_fatal == ESP_OK && !s_mt_home) {
        const event_t e = wait_event_hold(-1);
        const int b = mt_bar_hit(&e, 2);
        if (e.type == EV_HOME) { s_mt_home = true; return; }
        if (e.type == EV_SELECT) return;
        if (b == 0) { editing = false; mt_add_counter(who); page = mt_pages(who) - 1; }
        else if (b == 1) editing = !editing;
        else if (e.type == EV_SWIPE_L || e.type == EV_SWIPE_R) page = (page + (e.type == EV_SWIPE_L ? 1 : mt_pages(who) - 1)) % mt_pages(who);
        else if (e.type == EV_PREV || e.type == EV_NEXT || e.type == EV_DOWN) {
            if (!mt_step(e.type == EV_PREV ? -1 : 1)) app_mtg_stack();
        } else if (e.type == EV_UP) {
            if (!mt_undo()) continue;
            if (who >= s_mt.n) return;
        } else if (e.type != EV_TAP && e.type != EV_HOLD) continue;
        else if (e.y >= 112 && e.y < 242) {
            const int d = e.x < 114 ? -5 : e.x < 232 ? -1 : e.x >= 570 ? 5 : e.x >= 452 ? 1 : 0;
            if (!d) continue;
            mt_mark(); mtg_life(&s_mt, who, d); mt_save();
            partial_prepare(232, 112, 220, 140);
            mt_draw_player(who, page, editing);
            partial_show();
            continue;
        } else if (e.y >= 256 && e.y < 332) {
            if (e.x < 175) { if (s_mt.p[who].out) continue; mt_mark(); s_mt.active = (uint8_t)who; s_mt.phase = 0; mt_save(); }
            else if (e.x < 342) { mt_mark(); s_mt.p[who].out = !s_mt.p[who].out; mt_save(); }
            else if (e.x < 509) mt_colors(who);
            else mt_setup_player(who);
        } else if (e.y >= MT_C_Y && e.y < MT_C_Y + MT_PER_PAGE / 2 * MT_C_H && e.x >= 12 && e.x < 672) {
            const int col = (e.x - 12) / 330, at = (e.y - MT_C_Y) / MT_C_H * 2 + col;
            const int d = ((e.x - 12) % 330 < 165 ? -1 : 1) * (e.type == EV_HOLD ? 5 : 1);
            const int pos = page * MT_PER_PAGE + at;
            if (pos >= mt_cells(who)) continue;
            int slot, from = 0, which = 0;
            mt_cell_at(pos, &slot, &from, &which);
            if (editing) {
                if (slot < 1) continue;
                mt_edit_counter(who, slot);
                if (s_mt_home) return;
                if (page >= mt_pages(who)) page = mt_pages(who) - 1;
                mt_begin();
                mt_draw_player(who, page, editing);
                partial_show();
                continue;
            }
            if (slot < 0) {
                if (d < 0 && !s_mt.p[who].cmdr[from][which]) continue;
                mt_mark(); mtg_cmdr(&s_mt, who, from, which, d); mt_save();
                partial_prepare(0, 112, SCR_W, MT_C_Y + (at / 2 + 1) * MT_C_H - 112);   /* life changes too */
            } else {
                if (d < 0 && !s_mt.p[who].slot[slot].value) continue;
                mt_mark(); mtg_counter(&s_mt, who, slot, d); mt_save();
                partial_prepare(12 + col * 330, MT_C_Y + at / 2 * MT_C_H, 330, MT_C_H);
            }
            mt_draw_player(who, page, editing);
            partial_show();
            continue;
        } else continue;
        if (s_mt_home) return;
        if (page >= mt_pages(who)) page = mt_pages(who) - 1;
        mt_begin();
        mt_draw_player(who, page, editing);
        partial_show();
    }
}

/* ---------------- the stack ---------------- */
#define MT_S_Y 150
#define MT_S_H 100
#define MT_S_N 9
static void mt_describe(const mtg_spell_t *sp, char *s, size_t n)
{
    const char *a = s_mt.p[sp->who].name, *t = sp->target == MTG_NOBODY ? "" : s_mt.p[sp->target].name;
    if (sp->kind == MTG_ATTACK) snprintf(s, n, "%s attacks %s", a, t);
    else if (sp->kind == MTG_BLOCK) snprintf(s, n, "%s blocks %s", a, t);
    else if (sp->kind == MTG_DAMAGE) snprintf(s, n, "%s damages %s", a, t);
    else snprintf(s, n, "%s - %s", a, mtg_kind_names[sp->kind]);
}
static void mt_draw_stack(void)
{
    draw_header("Stack");
    char s[64];
    mt_where(s, sizeof(s));
    font_text(&font_small, 28, 132, s, 3, 630);
    if (!s_mt.depth) font_text_c(&font_body, SCR_W / 2, 320, "The stack is empty.", 2);
    for (int row = 0; row < MT_S_N && row < s_mt.depth; row++) {
        const int i = s_mt.depth - 1 - row, y = MT_S_Y + row * MT_S_H;
        const mtg_spell_t *sp = &s_mt.stack[i];
        if (!row) fb_rect(20, y + 4, 644, MT_S_H - 8, L_LIGHT);
        fb_frame(20, y + 4, 644, MT_S_H - 8, row ? 2 : 5, L_BLACK);
        snprintf(s, sizeof(s), "%d. %s", i + 1, sp->name[0] ? sp->name : mtg_kind_names[sp->kind]);
        font_text(&font_b38, 40, y + 47, s, 3, 604);
        mt_describe(sp, s, sizeof(s));
        font_text(&font_small, 42, y + 81, s, 3, 604);
    }
    font_text_c(&font_small, SCR_W / 2, 1068, "Top resolves first. Tap one to name or remove it.", 2);
    static const char *const bar[3] = { "Add spell", "Combat", "Resolve" };
    mt_bar(bar, 3);
    mt_keys("Table", true);
}
/* a player other than skip (or anyone if skip < 0); -1 if cancelled */
static int mt_pick_player(const char *title, int skip)
{
    const char *rows[MTG_PLAYERS];
    int id[MTG_PLAYERS], n = 0;
    for (int i = 0; i < s_mt.n; i++) if (i != skip && !s_mt.p[i].out) { rows[n] = s_mt.p[i].name; id[n++] = i; }
    if (!n) return -1;
    const int c = mt_pick(rows, n, title);
    return c < 0 ? -1 : id[c];
}
static void mt_stack_add(void)
{
    const int p = mt_pick_player("Who is casting?", -1);
    if (p < 0) return;
    const int k = mt_pick(mtg_kind_names, MTG_SPELLS, "What is it?");
    if (k < 0 || s_mt.depth >= MTG_STACK) return;
    mt_mark(); mtg_push(&s_mt, p, k); mt_save();
}
static void mt_stack_combat(void)
{
    const int c = mt_pick(mtg_kind_names + MTG_SPELLS, MTG_KINDS - MTG_SPELLS, "Combat");
    if (c < 0 || s_mt.depth >= MTG_STACK) return;
    const int kind = MTG_SPELLS + c, active = s_mt.active;
    int who = active, target;
    if (kind == MTG_BLOCK) { who = mt_pick_player("Who is blocking?", active); target = active; }
    else target = mt_pick_player(kind == MTG_ATTACK ? "Who is attacked?" : "Who takes the damage?", active);
    if (who < 0 || target < 0) return;
    mt_mark(); mtg_push(&s_mt, who, kind); s_mt.stack[s_mt.depth - 1].target = (uint8_t)target; mt_save();
}
static void app_mtg_stack(void)
{
    mt_begin();
    mt_draw_stack();
    partial_show();
    while (s_fatal == ESP_OK && !s_mt_home) {
        const event_t e = wait_event(-1);
        const int b = mt_bar_hit(&e, 3), row = e.type == EV_TAP && e.y >= MT_S_Y ? (e.y - MT_S_Y) / MT_S_H : -1;
        if (e.type == EV_HOME) { s_mt_home = true; return; }
        if (e.type == EV_SELECT) return;
        if (b == 0) mt_stack_add();
        else if (b == 1) mt_stack_combat();
        else if ((b == 2 || e.type == EV_DOWN) && s_mt.depth) { mt_mark(); mtg_remove(&s_mt, s_mt.depth - 1); mt_save(); }
        else if (e.type == EV_PREV || e.type == EV_NEXT) { if (!mt_step(e.type == EV_PREV ? -1 : 1)) continue; }
        else if (e.type == EV_UP) { if (!mt_undo()) continue; }
        else if (b < 0 && row >= 0 && row < MT_S_N && row < s_mt.depth) {
            static const char *const rows[] = { "Resolve or counter (remove)", "Name it", "Cancel" };
            const int i = s_mt.depth - 1 - row, c = mt_pick(rows, 3, "Stack item");
            char name[MTG_SPELL + 1];
            if (c == 0) { mt_mark(); mtg_remove(&s_mt, i); mt_save(); }
            if (c == 1 && mt_text("Name it", "A short name, up to 24 letters.", s_mt.stack[i].name, name, sizeof(name))) {
                mt_mark(); snprintf(s_mt.stack[i].name, sizeof(s_mt.stack[i].name), "%s", name); mt_save();
            }
        } else continue;
        if (s_mt_home) return;
        mt_begin();
        mt_draw_stack();
        partial_show();
    }
}

/* ---------------- initiative ---------------- */
static int mt_seat(int who, bool rev)                   /* who follows, in that direction */
{
    for (int k = 1; k <= s_mt.n; k++) {
        const int i = (who + k * (rev ? s_mt.n - 1 : 1)) % s_mt.n;
        if (!s_mt.p[i].out) return i;
    }
    return who;
}
static void mt_draw_initiative(const uint8_t *roll, int in, int best, int win)
{
    draw_header("Initiative");
    char s[64];
    fb_frame(16, 104, 652, 100, 3, L_BLACK);
    if (win >= 0) snprintf(s, sizeof(s), "%s wins with %d", s_mt.p[win].name, roll[win]);
    else snprintf(s, sizeof(s), "Tie at %d", roll[__builtin_ctz(best)]);
    font_text(&font_b38, 34, 148, s, 3, 620);
    if (win < 0) strlcpy(s, "Only the tied players roll again.", sizeof(s));
    else snprintf(s, sizeof(s), "Ascending: %s next. Descending: %s.", s_mt.p[mt_seat(win, false)].name, s_mt.p[mt_seat(win, true)].name);
    font_text(&font_small, 36, 188, s, 3, 620);
    for (int i = 0; i < s_mt.n; i++) {
        int x, y, w, h;
        mt_tile_rect(i, &x, &y, &w, &h);
        x += 4; y += 4; w -= 8; h -= 8;
        const bool tied = win < 0 && (best >> i & 1);
        fb_frame(x, y, w, h, tied ? 8 : 2, L_BLACK);
        font_text(&font_b31, x + 14, y + 35, s_mt.p[i].name, 3, w - 140);
        font_text_r(&font_b24, x + w - 14, y + 33, !(in >> i & 1) ? "OUT" : tied ? "TIE" : i == win ? "FIRST" : "", 3);
        if (!(in >> i & 1)) continue;
        snprintf(s, sizeof(s), "%d", roll[i]);
        font_text_c(&font_life, x + w / 2, y + h / 2 + 50, s, 3);
        if (i == win)                                   /* the winner: the whole tile reversed */
            for (int py = y; py < y + h; py++) for (int px = x; px < x + w; px++) fb_px(px, py, 3 - fb_get(px, py));
    }
    if (win < 0) mt_button(12, MT_BAR_Y, 652, MT_BAR_H, "Roll the tie again", false);
    else { static const char *const bar[2] = { "Ascending", "Descending" }; mt_bar(bar, 2); }
    mt_keys("Skip", false);
}
/* everyone rolls a d20; the winner starts and picks which way turns go. HOME leaves the game as it was. */
static void mt_initiative(void)
{
    uint8_t roll[MTG_PLAYERS] = { 0 };
    int in = 0;
    for (int i = 0; i < s_mt.n; i++) if (!s_mt.p[i].out) { in |= 1 << i; roll[i] = (uint8_t)(esp_random() % 20 + 1); }
    if (!in) return;
    int best = mtg_best(roll, in, s_mt.init_low);
    while (s_fatal == ESP_OK) {
        const int win = best & (best - 1) ? -1 : __builtin_ctz(best);
        mt_begin();
        mt_draw_initiative(roll, in, best, win);
        partial_show();
        for (;;) {
            const event_t e = wait_event(-1);
            if (s_fatal != ESP_OK) return;
            if (e.type == EV_HOME) { s_mt_home = true; return; }
            if (win < 0) {
                if (mt_bar_hit(&e, 1) != 0 && e.type != EV_SELECT) continue;
                for (int i = 0; i < s_mt.n; i++) if (best >> i & 1) roll[i] = (uint8_t)(esp_random() % 20 + 1);
                best = mtg_best(roll, best, s_mt.init_low);
                break;
            }
            const int b = mt_bar_hit(&e, 2);
            if (b < 0) continue;
            mt_mark(); mtg_start(&s_mt, win, b == 1); mt_save();
            return;
        }
    }
}

/* ---------------- setup and menu ---------------- */
static bool mt_setup(void)
{
    static const char *const players[] = { "2 players", "3 players", "4 players", "5 players", "6 players", "7 players", "8 players" };
    static const char *const modes[] = { "Commander - 40 life", "Standard - 20 life", "25 life", "30 life" };
    static const int life[] = { 40, 20, 25, 30 };
    const int n = gb_menu(players, NULL, 7, 7, "New game");
    if (n < 0) return false;
    const int l = gb_menu(modes, NULL, 4, 4, "Game type");
    if (l < 0) return false;
    mt_mark(); mtg_new(&s_mt, n + 2, life[l], l == 0); mt_save();
    mt_apply();
    mt_initiative();
    return true;
}
static bool s_mt_refresh;                               /* "Refresh now" was chosen */
static void mt_refresh_menu(void)
{
    static const uint8_t every[] = { 5, 10, 20, 40 };
    int k = 0;
    while (s_fatal == ESP_OK && !s_mt_home) {
        char lf[32], fe[40];
        snprintf(lf, sizeof(lf), "Low flash: %s", s_mt.low_flash ? "on" : "off");
        snprintf(fe, sizeof(fe), "Full refresh every %d", s_mt.full_every);
        const char *rows[] = { lf, fe, "Refresh now", "Back" };
        const int c = mt_pick(rows, 4, "Screen refresh");
        if (c == 0) s_mt.low_flash = !s_mt.low_flash;
        else if (c == 1) {
            for (k = 0; k < 4 && every[k] <= s_mt.full_every; k++) {}
            s_mt.full_every = every[k % 4];
        } else {
            if (c == 2) s_mt_refresh = true;
            return;
        }
        mt_apply(); mt_save();
    }
}
static bool mt_menu(void)                                  /* false: leave the app */
{
    char ph[32], st[32], dk[32], in[32];
    snprintf(dk, sizeof(dk), "Dark mode: %s", s_mt.dark ? "on" : "off");
    snprintf(ph, sizeof(ph), "Phase tracking: %s", s_mt.use_phases ? "on" : "off");
    snprintf(st, sizeof(st), "Stack tracking: %s", s_mt.use_stack ? "on" : "off");
    snprintf(in, sizeof(in), "Initiative: %s wins", s_mt.init_low ? "lowest" : "highest");
    const char *rows[] = { "Back to the game", "New game", "Roll initiative", in, ph, st, dk, "Screen refresh", "Leave" };
    const int c = gb_menu(rows, NULL, 9, 9, "Magic");
    if (c < 0 && s_last_ev == EV_HOME) s_mt_home = true;
    if (c == 1) mt_setup();
    if (c == 2) mt_initiative();
    if (c == 3) { s_mt.init_low = !s_mt.init_low; mt_save(); }
    if (c == 4) { mt_mark(); s_mt.use_phases = !s_mt.use_phases; s_mt.phase = 0; mt_save(); }
    if (c == 5) { mt_mark(); s_mt.use_stack = !s_mt.use_stack; mt_save(); }
    if (c == 6) { s_mt.dark = !s_mt.dark; mt_apply(); mt_save(); }
    if (c == 7) mt_refresh_menu();
    return c != 8;
}
static void mt_show_table(void)
{
    mt_begin();
    mt_draw_table(NULL);
    partial_show();
}
static void app_mtg_run(void)
{
    if (!s_mt.n && !mt_read(MTG_SAVE) && !mt_read(MTG_TMP)) {
        if (!mt_setup()) return;
    }
    mt_apply();
    mt_draw_table(NULL);
    show_full();
    while (s_fatal == ESP_OK) {
        s_mt_home = false;
        const event_t e = wait_event_hold(-1);
        const int nb = s_mt.use_stack ? 3 : 2, b = mt_bar_hit(&e, nb);
        if (e.type == EV_HOME) {                           /* don't leave on a stray press */
            static const char *const ask[] = { "Stay in the game", "Leave" };
            if (mt_pick(ask, 2, "Leave Magic?") == 1) return;
        } else if (e.type == EV_UP || b == 0) {
            if (!mt_undo()) continue;
        } else if (e.type == EV_PREV || e.type == EV_NEXT || e.type == EV_DOWN) {
            const int was = s_mt.active, turn = s_mt.turn;
            if (!mt_step(e.type == EV_PREV ? -1 : 1)) app_mtg_stack();       /* it has to empty first */
            else if (s_mt.turn == turn && s_mt.active == was) { mt_redraw_table(16, 104, 652, 100); continue; }
        } else if (e.type == EV_SELECT || b == 1) {
            if (!mt_menu()) return;
        } else if (b == 2) app_mtg_stack();
        else if ((e.type == EV_TAP || e.type == EV_HOLD) && e.y >= MT_GRID_Y && e.y < MT_GRID_Y + MT_GRID_H) {
            int who = -1, x = 0, y = 0, w = 0, h = 0;
            for (int i = 0; i < s_mt.n && who < 0; i++) {
                mt_tile_rect(i, &x, &y, &w, &h);
                if (e.x >= x && e.x < x + w && e.y >= y && e.y < y + h) who = i;
            }
            if (who < 0) continue;
            const int third = (e.x - x) * 3 / w;
            if (e.y < y + 50 || e.y >= y + h - 36 || third == 1) app_mtg_player(who);
            else {
                mt_mark(); mtg_life(&s_mt, who, (third ? 1 : -1) * (e.type == EV_HOLD ? 5 : 1)); mt_save();
                mt_redraw_table(x, y, w, h);
                continue;
            }
        } else continue;
        if (s_mt_refresh) {                                /* one full flash, even with Low flash on */
            s_mt_refresh = false;
            mt_draw_table(NULL);
            s_low_flash = false; show_full(); mt_apply();
        } else mt_show_table();
    }
}
static void app_mtg(void)
{
    if (sd_mount() == ESP_OK) { mkdir(CUSTOM_DIR, 0775); mt_names(); }
    else for (int i = 0; i < MTG_COUNTERS; i++) mt_name(i, s_mt_defaults[i]);
    s_mt_undo = calloc(MTG_UNDO, sizeof(*s_mt_undo));
    s_mt_un = s_mt_uhead = 0;
    const bool sleep_screen = s_sleep_screen_on;
    s_sleep_screen_on = false;                              /* asleep, the life totals stay on the panel */
    app_mtg_run();
    s_invert = s_low_flash = false;
    s_full_every = PU_FULL_EVERY;
    s_sleep_screen_on = sleep_screen;
    free(s_mt_undo); s_mt_undo = NULL;
}
