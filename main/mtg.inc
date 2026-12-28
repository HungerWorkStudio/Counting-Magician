/*
 * Magic: life totals, commander damage, 32 counters each for up to 8 players, turns, phases and the stack (rules in mtg_game.h).
 * Table: tap the left or right of a player for -1 / +1 (hold: 5), the middle or the name for their counters.
 * VOL- moves the game on, VOL+ undoes, POWER is the menu, HOME leaves. The game is saved after every change.
 */
#include "mtg_game.h"
#include "mtg_font.h"
#define MTG_SAVE    CUSTOM_DIR "/mtg.sav"
#define MTG_TMP     CUSTOM_DIR "/mtg.tmp"
#define MTG_NAMES   CUSTOM_DIR "/counters.txt"
#define MTG_MAGIC   0x3247544Du           /* "MTG2" */
#define MTG_UNDO    12
#define MT_BAR_Y    1074
#define MT_BAR_H    92
#define MT_GRID_Y   214
#define MT_GRID_H   852
#define MT_C_Y      344
#define MT_C_H      90
#define MT_PER_PAGE 16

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
    s_mt = s_mt_undo[s_mt_uhead];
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
    if (e->type != EV_TAP || e->y < MT_BAR_Y - 6 || e->x < 12) return -1;
    const int k = (e->x - 12) / (660 / n);
    return k < n ? k : -1;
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
    const int mid = y + 46 + (h - 46 - 40) / 2;
    font_text_c(&font_life, x + w / 2, mid + 46, s, p->out ? 1 : 3);
    font_text_c(&font_title, x + 30, mid + 16, "-", 2);
    font_text_c(&font_title, x + w - 30, mid + 16, "+", 2);
    /* counters in use, as many as fit */
    int cx = x + 14, shown = 0, used = 0;
    for (int c = 0; c < MTG_COUNTERS; c++) used += p->counter[c] != 0;
    if (mtg_cmdr_max(&s_mt, i)) {                        /* the most from any one commander */
        snprintf(s, sizeof(s), "Cmdr %d", mtg_cmdr_max(&s_mt, i));
        font_text(&font_b24, cx, y + h - 14, s, 3, 0);
        cx += font_width(&font_b24, s) + 20;
    }
    for (int c = 0; c < MTG_COUNTERS; c++) {
        if (!p->counter[c]) continue;
        char chip[20];
        snprintf(chip, sizeof(chip), "%s %d", s_mt_cshort[c], p->counter[c]);
        const int cw = font_width(&font_b24, chip);
        if (cx + cw > x + w - 66) break;
        font_text(&font_b24, cx, y + h - 14, chip, 3, 0);
        cx += cw + 20; shown++;
    }
    if (used > shown) { snprintf(s, sizeof(s), "+%d", used - shown); font_text_r(&font_b24, x + w - 14, y + h - 14, s, 3); }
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
    const char *bar[4] = { "Undo", s_mt.use_phases ? "Next step" : "Next turn", "Menu", st };
    mt_bar(bar, s_mt.use_stack ? 4 : 3);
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
static void mt_counter_cell(int who, int c)
{
    const int k = c % MT_PER_PAGE, x = 12 + k % 2 * 330, y = MT_C_Y + k / 2 * MT_C_H, v = s_mt.p[who].counter[c];
    if (v) fb_rect(x + 4, y + 4, 322, MT_C_H - 8, L_LIGHT);
    fb_frame(x + 4, y + 4, 322, MT_C_H - 8, v ? 4 : 2, L_BLACK);
    char s[8];
    snprintf(s, sizeof(s), "%d", v);
    font_text_c(&font_title, x + 28, y + 60, "-", 3);
    font_text(&font_body, x + 52, y + 57, s_mt_cname[c], 3, 184);
    font_text_r(&font_b38, x + 284, y + 59, s, 3);
    font_text_c(&font_title, x + 306, y + 60, "+", 3);
}
/* the commander page: a cell for each player's commander, two for a player with partners */
static int mt_sources(int *from, int *which)
{
    int n = 0;
    for (int i = 0; i < s_mt.n; i++)
        for (int k = 0; k <= s_mt.p[i].partner; k++) { from[n] = i; which[n] = k; n++; }
    return n;
}
static void mt_cmdr_cell(int who, int k, int from, int which)
{
    const int x = 12 + k % 2 * 330, y = MT_C_Y + k / 2 * MT_C_H, v = s_mt.p[who].cmdr[from][which];
    if (v) fb_rect(x + 4, y + 4, 322, MT_C_H - 8, L_LIGHT);
    fb_frame(x + 4, y + 4, 322, MT_C_H - 8, v >= MTG_CMDR_LOSS ? 8 : v ? 4 : 2, L_BLACK);
    char s[32];
    font_text_c(&font_title, x + 28, y + 60, "-", 3);
    if (s_mt.p[from].partner) {                          /* the A or B stays when the name is cut short */
        font_text(&font_body, x + 52, y + 57, s_mt.p[from].name, 3, 154);
        font_text(&font_b31, x + 214, y + 57, which ? "B" : "A", 3, 0);
    } else font_text(&font_body, x + 52, y + 57, s_mt.p[from].name, 3, 184);
    snprintf(s, sizeof(s), "%d", v);
    font_text_r(&font_b38, x + 284, y + 59, s, 3);
    font_text_c(&font_title, x + 306, y + 60, "+", 3);
}
static void mt_draw_player(int who, int page)
{
    const mtg_player_t *p = &s_mt.p[who];
    draw_header(p->name);
    mt_player_life(who);
    mt_button(12, 256, 159, 76, "Give turn", who == s_mt.active);
    mt_button(179, 256, 159, 76, p->out ? "Back in" : "Knock out", p->out);
    mt_button(346, 256, 159, 76, "Rename", false);
    mt_button(513, 256, 159, 76, "Partner", p->partner);
    if (page < 2) for (int c = page * MT_PER_PAGE; c < (page + 1) * MT_PER_PAGE; c++) mt_counter_cell(who, c);
    else {
        int from[MTG_PLAYERS * 2], which[MTG_PLAYERS * 2];
        const int n = mt_sources(from, which);
        for (int k = 0; k < n; k++) mt_cmdr_cell(who, k, from[k], which[k]);
    }
    static const char *const bar[4] = { "Table", "1 - 16", "17 - 32", "Cmdr dmg" };
    mt_bar(bar, 4);
    fb_rect(12 + (page + 1) * 165 + 16, MT_BAR_Y + MT_BAR_H - 16, 125, 8, L_BLACK);     /* the page shown */
    draw_footer(page < 2 ? "Hold to change by 5" : "Damage taken from: also comes off life. Hold: 5");
}
static void app_mtg_player(int who)
{
    int page = 0;
    mt_draw_player(who, page);
    show_full();
    while (s_fatal == ESP_OK) {
        const event_t e = wait_event_hold(-1);
        const int b = mt_bar_hit(&e, 4);
        if (e.type == EV_HOME || e.type == EV_SELECT || b == 0) return;
        if (b > 0 || e.type == EV_SWIPE_L || e.type == EV_SWIPE_R) {
            page = b > 0 ? b - 1 : (page + (e.type == EV_SWIPE_L ? 1 : 2)) % 3;
        } else if (e.type == EV_PREV || e.type == EV_NEXT) {
            who = (who + (e.type == EV_NEXT ? 1 : s_mt.n - 1)) % s_mt.n;
        } else if (e.type == EV_UP) {
            if (!mt_undo()) continue;
            if (who >= s_mt.n) return;
        } else if (e.type != EV_TAP && e.type != EV_HOLD) continue;
        else if (e.y >= 112 && e.y < 242) {
            const int d = e.x < 114 ? -5 : e.x < 232 ? -1 : e.x >= 570 ? 5 : e.x >= 452 ? 1 : 0;
            if (!d) continue;
            mt_mark(); mtg_life(&s_mt, who, d); mt_save();
            partial_prepare(232, 112, 220, 140);
            mt_draw_player(who, page);
            partial_show();
            continue;
        } else if (e.y >= 256 && e.y < 332) {
            if (e.x < 175) { if (s_mt.p[who].out) continue; mt_mark(); s_mt.active = (uint8_t)who; s_mt.phase = 0; mt_save(); }
            else if (e.x < 342) { mt_mark(); s_mt.p[who].out = !s_mt.p[who].out; mt_save(); }
            else if (e.x >= 509) { mt_mark(); s_mt.p[who].partner = !s_mt.p[who].partner; mt_save(); }
            else {
                char name[MTG_NAME + 1];
                s_kb_ok = "Save";
                if (edit_text_ex("Player name", "Up to 12 letters.", s_mt.p[who].name, name, sizeof(name), true) && name[0]) {
                    mt_mark(); strlcpy(s_mt.p[who].name, name, sizeof(s_mt.p[who].name)); mt_save();
                }
            }
        } else if (e.y >= MT_C_Y && e.y < MT_C_Y + MT_PER_PAGE / 2 * MT_C_H && e.x >= 12 && e.x < 672) {
            if (page == 2) {
                int from[MTG_PLAYERS * 2], which[MTG_PLAYERS * 2];
                const int n = mt_sources(from, which), k = (e.y - MT_C_Y) / MT_C_H * 2 + (e.x - 12) / 330;
                if (k >= n) continue;
                const int d = ((e.x - 12) % 330 < 165 ? -1 : 1) * (e.type == EV_HOLD ? 5 : 1);
                if (d < 0 && !s_mt.p[who].cmdr[from[k]][which[k]]) continue;
                mt_mark(); mtg_cmdr(&s_mt, who, from[k], which[k], d); mt_save();
                partial_prepare(0, 112, SCR_W, MT_C_Y + (k / 2 + 1) * MT_C_H - 112);   /* life changes too */
                mt_draw_player(who, page);
                partial_show();
                continue;
            }
            const int col = (e.x - 12) / 330, c = page * MT_PER_PAGE + (e.y - MT_C_Y) / MT_C_H * 2 + col;
            const int d = ((e.x - 12) % 330 < 165 ? -1 : 1) * (e.type == EV_HOLD ? 5 : 1);
            if (d < 0 && !s_mt.p[who].counter[c]) continue;
            mt_mark(); mtg_counter(&s_mt, who, c, d); mt_save();
            const int k = c % MT_PER_PAGE;
            partial_prepare(12 + col * 330, MT_C_Y + k / 2 * MT_C_H, 330, MT_C_H);
            mt_draw_player(who, page);
            partial_show();
            continue;
        } else continue;
        mt_draw_player(who, page);
        show_full();
    }
}

/* ---------------- the stack ---------------- */
#define MT_S_Y 150
#define MT_S_H 104
#define MT_S_N 9
static void mt_draw_stack(void)
{
    draw_header("Stack");
    font_text(&font_small, 28, 132, s_mt.depth ? "Top resolves first. Tap one to name or remove it." : "The stack is empty.", 3, 630);
    for (int row = 0; row < MT_S_N && row < s_mt.depth; row++) {
        const int i = s_mt.depth - 1 - row, y = MT_S_Y + row * MT_S_H;
        const mtg_spell_t *sp = &s_mt.stack[i];
        if (!row) fb_rect(20, y + 4, 644, MT_S_H - 8, L_LIGHT);
        fb_frame(20, y + 4, 644, MT_S_H - 8, row ? 2 : 5, L_BLACK);
        char s[64];
        snprintf(s, sizeof(s), "%d. %s", i + 1, sp->name[0] ? sp->name : mtg_kind_names[sp->kind]);
        font_text(&font_b38, 40, y + 50, s, 3, 604);
        snprintf(s, sizeof(s), "%s - %s", s_mt.p[sp->who].name, mtg_kind_names[sp->kind]);
        font_text(&font_small, 42, y + 84, s, 3, 604);
    }
    static const char *const bar[3] = { "Table", "Add", "Resolve top" };
    mt_bar(bar, 3);
}
static void mt_stack_add(void)
{
    const char *who[MTG_PLAYERS];
    for (int i = 0; i < s_mt.n; i++) who[i] = s_mt.p[i].name;
    const int p = gb_menu(who, NULL, s_mt.n, 8, "Who is casting?");
    if (p < 0) return;
    const int k = gb_menu(mtg_kind_names, NULL, MTG_KINDS, 8, "What is it?");
    if (k < 0 || s_mt.depth >= MTG_STACK) return;
    mt_mark(); mtg_push(&s_mt, p, k); mt_save();
}
static void app_mtg_stack(void)
{
    mt_draw_stack();
    show_full();
    while (s_fatal == ESP_OK) {
        const event_t e = wait_event(-1);
        const int b = mt_bar_hit(&e, 3), row = e.type == EV_TAP && e.y >= MT_S_Y ? (e.y - MT_S_Y) / MT_S_H : -1;
        if (e.type == EV_HOME || e.type == EV_SELECT || b == 0) return;
        if (b == 1) mt_stack_add();
        else if ((b == 2 || e.type == EV_DOWN) && s_mt.depth) { mt_mark(); mtg_remove(&s_mt, s_mt.depth - 1); mt_save(); }
        else if (e.type == EV_UP) { if (!mt_undo()) continue; }
        else if (b < 0 && row >= 0 && row < MT_S_N && row < s_mt.depth) {
            static const char *const rows[] = { "Resolve or counter (remove)", "Name it", "Cancel" };
            const int i = s_mt.depth - 1 - row, c = gb_menu(rows, NULL, 3, 3, "Stack item");
            if (c == 0) { mt_mark(); mtg_remove(&s_mt, i); mt_save(); }
            if (c == 1) {
                char name[MTG_SPELL + 1];
                s_kb_ok = "Save";
                if (edit_text_ex("Spell or ability", "A short name, up to 24 letters.", s_mt.stack[i].name, name, sizeof(name), true)) {
                    mt_mark(); strlcpy(s_mt.stack[i].name, name, sizeof(s_mt.stack[i].name)); mt_save();
                }
            }
        } else continue;
        mt_draw_stack();
        show_full();
    }
}

/* ---------------- setup and menu ---------------- */
static bool mt_setup(void)
{
    static const char *const players[] = { "2 players", "3 players", "4 players", "5 players", "6 players", "7 players", "8 players" };
    static const char *const lives[] = { "20 life", "25 life", "30 life", "40 life" };
    static const int life[] = { 20, 25, 30, 40 };
    const int n = gb_menu(players, NULL, 7, 7, "New game");
    if (n < 0) return false;
    const int l = gb_menu(lives, NULL, 4, 4, "Starting life");
    if (l < 0) return false;
    mt_mark(); mtg_new(&s_mt, n + 2, life[l]); mt_save();
    return true;
}
static bool mt_menu(void)                                  /* false: leave the app */
{
    char ph[32], st[32];
    snprintf(ph, sizeof(ph), "Phase tracking: %s", s_mt.use_phases ? "on" : "off");
    snprintf(st, sizeof(st), "Stack tracking: %s", s_mt.use_stack ? "on" : "off");
    const char *rows[] = { "Back to the game", "New game", ph, st, "Previous step", "Random first player", "Leave" };
    const int c = gb_menu(rows, NULL, 7, 7, "Magic");
    if (c == 1) mt_setup();
    if (c == 2) { mt_mark(); s_mt.use_phases = !s_mt.use_phases; s_mt.phase = 0; mt_save(); }
    if (c == 3) { mt_mark(); s_mt.use_stack = !s_mt.use_stack; mt_save(); }
    if (c == 4) { mt_mark(); mtg_back(&s_mt); mt_save(); }
    if (c == 5) {
        int in[MTG_PLAYERS], n = 0;
        for (int i = 0; i < s_mt.n; i++) if (!s_mt.p[i].out) in[n++] = i;
        if (n) { mt_mark(); s_mt.active = (uint8_t)in[esp_random() % n]; s_mt.phase = 0; mt_save(); }
    }
    return c != 6;
}
static void app_mtg_run(void)
{
    if (!s_mt.n && !mt_read(MTG_SAVE) && !mt_read(MTG_TMP) && !mt_setup()) return;
    mt_draw_table(NULL);
    show_full();
    while (s_fatal == ESP_OK) {
        const event_t e = wait_event_hold(-1);
        const int nb = s_mt.use_stack ? 4 : 3, b = mt_bar_hit(&e, nb);
        if (e.type == EV_HOME) return;
        if (e.type == EV_UP || b == 0) {
            if (!mt_undo()) continue;
        } else if (e.type == EV_DOWN || b == 1) {
            if (s_mt.use_stack && s_mt.depth) app_mtg_stack();          /* it has to empty first */
            else {
                const int was = s_mt.active, turn = s_mt.turn;
                mt_mark(); mtg_advance(&s_mt); mt_save();
                if (s_mt.turn == turn && s_mt.active == was) { mt_redraw_table(16, 104, 652, 100); continue; }
            }
        } else if (e.type == EV_SELECT || b == 2) {
            if (!mt_menu()) return;
        } else if (b == 3) app_mtg_stack();
        else if ((e.type == EV_TAP || e.type == EV_HOLD) && e.y >= MT_GRID_Y && e.y < MT_GRID_Y + MT_GRID_H) {
            int who = -1, x = 0, y = 0, w = 0, h = 0;
            for (int i = 0; i < s_mt.n && who < 0; i++) {
                mt_tile_rect(i, &x, &y, &w, &h);
                if (e.x >= x && e.x < x + w && e.y >= y && e.y < y + h) who = i;
            }
            if (who < 0) continue;
            const int third = (e.x - x) * 3 / w;
            if (e.y < y + 50 || e.y >= y + h - 44 || third == 1) app_mtg_player(who);
            else {
                mt_mark(); mtg_life(&s_mt, who, (third ? 1 : -1) * (e.type == EV_HOLD ? 5 : 1)); mt_save();
                mt_redraw_table(x, y, w, h);
                continue;
            }
        } else continue;
        mt_draw_table(NULL);
        show_full();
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
    s_sleep_screen_on = sleep_screen;
    free(s_mt_undo); s_mt_undo = NULL;
}
