#include <stdio.h>
#include <string.h>
#include "platform3ds.h"

static const char *L(const char *id) {
    static char buf[4][USTRLEN];
    static int k = 0;
    k = (k + 1) % 4;
    langtext(id, buf[k], USTRLEN);
    return buf[k];
}

static int mx, my;
static char current[STRLEN];
static char selected[STRLEN];
static char pending_erase[8];

const char *menu3ds_selected(void) { return selected; }

/* menus without a `structure` in editor_menudata */
static const char *FALLBACK_RESTART[] = { "no", "yes" };

static const char *cell_at(const char *m, int x, int y, int *xdim, int *ydim) {
    int ox, oy;
    if (streq(m, "restartconfirm")) {
        *xdim = 1; *ydim = 2;
        return (y >= 0 && y < 2) ? FALLBACK_RESTART[y] : "";
    }
    return menu_position(m, x, y, generaldata->strings[BUILD], xdim, ydim, &ox, &oy);
}

static void setting_toggle(const char *key) {
    int v = atoi(MF_read("settings", "settings", key)) ? 0 : 1;
    char s[4];
    snprintf(s, sizeof s, "%d", v);
    MF_store("settings", "settings", key, s);
    storage_flush();

    IntList b = {0};
    MF_getbutton(key, &b);
    for (int i = 0; i < b.count; i++) updatebuttoncolour(b.data[i], v);
    il_free(&b);
}

static bool slider_adjust(const char *func, int delta) {
    IntList b = {0};
    bool done = false;
    MF_getbutton(func, &b);
    for (int i = 0; i < b.count; i++) {
        Unit *bar = MF_getunit(b.data[i]);
        if (!streq(bar->className, "Editor_slider")) continue;
        double step = streq(func, "delay") ? 1 : 10;
        double v = bar->values[SLIDER_CURR] + delta * step;
        if (v < bar->values[SLIDER_MIN]) v = bar->values[SLIDER_MIN];
        if (v > bar->values[SLIDER_MAX]) v = bar->values[SLIDER_MAX];
        bar->values[SLIDER_CURR] = v;

        char s[16];
        snprintf(s, sizeof s, "%d", (int)v);
        MF_store("settings", "settings", func, s);
        done = true;
    }
    il_free(&b);
    if (done) storage_flush();
    return done;
}

/* ---------------- credits ----------------
   In the original this screen lived in the MMF engine. Lines use the texts available in
   lang_en.txt / ending.lua; "$4,1" colours the next words like the rest of the game. */
static void credits_open(void) {
    static const char *lines[] = {
        "$4,1baba is you",
        "",
        "a game by",
        "$4,1arvi teikari",
        "",
        NULL,                               /* "porting" (langtext) */
        "$4,1mp2 games",
        "",
        "made using",
        "$4,1multimedia fusion 2",
        "by clickteam",
        "",
        "nintendo 3ds port",
        "conversion (lua-c): drice",
        "",
        "",
        NULL,                               /* "thank you for playing!" (langtext) */
    };
    const int n = (int)(sizeof lines / sizeof lines[0]);

    submenu("credits");                     /* hides the main menu letters first */

    for (int i = 0; i < n; i++) {
        const char *s = lines[i];
        if (!s) s = (i == 5) ? L("credits_porting") : L("ending");
        if (s[0]) writetext(s, 0, BOT_W * 0.5, BOT_H + 20 + i * 18, "credits", true, 2, true, NULL, 0);
    }
}

/* scrolls the lines up; any button (or a touch) goes back, and so does reaching the end */
static void credits_update(u32 down) {
    float lowest = -1000;
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (!streq(u->className, "Letter") || !streq(u->strings[2], "credits")) continue;
        u->y -= 0.6;
        if (u->y > lowest) lowest = (float)u->y;
    }
    if ((down & (BTN_BACK | BTN_CONFIRM | KEY_START | KEY_TOUCH)) || lowest < -20) closemenu();
}

/* button actions: in the original these lived in the MMF event sheet */
static void activate(const char *m, const char *f) {
    if (streq(m, "main")) {
        if (streq(f, "start")) submenu("slots");
        else if (streq(f, "settings")) submenu("settings");
        else if (streq(f, "credits")) credits_open();
    } else if (streq(m, "slots")) {
        if (f[0] == 's' && f[1] >= '1' && f[1] <= '3') slot_start(f[1] - '1');
        else if (streq(f, "return")) closemenu();
        else if (streq(f, "erase")) submenu("slots_erase");
    } else if (streq(m, "slots_erase")) {
        if (streq(f, "return")) closemenu();
        else { snprintf(pending_erase, sizeof pending_erase, "%s", f); submenu("eraseconfirm"); }
    } else if (streq(m, "eraseconfirm")) {
        if (streq(f, "yes")) {
            char file[16];
            snprintf(file, sizeof file, "%s.ba", pending_erase);
            storage_erase(file);
        }
        closemenu();
        changemenu("slots_erase");   /* rebuild labels */
    } else if (streq(m, "pause")) {
        if (streq(f, "resume")) closemenu();
        else if (streq(f, "restart")) { closemenu(); game_restart(true); }
        else if (streq(f, "settings")) submenu("settings");
        else if (streq(f, "return")) {
            closemenu();
            if (leveltree.count > 1) { uplevel(); transition_level(generaldata->strings[CURRLEVEL]); }
        } else if (streq(f, "returnmain")) game_to_main();
    } else if (streq(m, "settings")) {
        if (streq(f, "return")) closemenu();
        else if (!streq(f, "music") && !streq(f, "sound") && !streq(f, "delay")) setting_toggle(f);
    } else if (streq(m, "restartconfirm")) {
        closemenu();
        if (streq(f, "yes")) game_restart(true);
    } else if (streq(f, "return") || streq(f, "no") || streq(f, "cancel")) {
        closemenu();
    }
}

static void back(const char *m) {
    if (streq(m, "main") || streq(m, "intro")) return;
    if (streq(m, "eraseconfirm")) { closemenu(); return; }
    closemenu();
}

/* touch: pick the button under the stylus */
static const char *touched_button(const touchPosition *tp) {
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        HostObj *o = host_obj(id);
        if (!o || o->top) continue;
        if (!u->visible || !streq(u->className, "Editor_editorbutton")) continue;
        double hw = (u->scaleX * BASE_TILE + 8) * 0.5, hh = (u->scaleY * BASE_TILE + 8) * 0.5;
        if (tp->px >= u->x - hw && tp->px <= u->x + hw && tp->py >= u->y - hh && tp->py <= u->y + hh)
            return u->strings[BUTTONFUNC];
    }
    return NULL;
}

void menu3ds_update(u32 down, u32 held, const touchPosition *tp) {
    (void)held;
    const char *m = menu.count > 0 ? menu.data[0] : "";
    if (!streq(m, current)) {
        snprintf(current, sizeof current, "%s", m);
        mx = my = 0;
    }
    if (streq(m, "credits")) { credits_update(down); return; }

    int xdim = 0, ydim = 0;
    const char *name = cell_at(m, mx, my, &xdim, &ydim);

    if (ydim > 0) {
        if (down & DIR_DOWN) my = (my + 1) % ydim;
        if (down & DIR_UP)   my = (my - 1 + ydim) % ydim;
        name = cell_at(m, mx, my, &xdim, &ydim);
        if (mx >= xdim) mx = xdim - 1;

        if (down & (DIR_LEFT | DIR_RIGHT)) {
            int d = (down & DIR_RIGHT) ? 1 : -1;
            if (!slider_adjust(name, d) && xdim > 1) mx = (mx + d + xdim) % xdim;
        }
        name = cell_at(m, mx, my, &xdim, &ydim);
    }
    snprintf(selected, sizeof selected, "%s", name ? name : "");

    if ((down & KEY_TOUCH)) {
        const char *t = touched_button(tp);
        if (t) { char f[STRLEN]; snprintf(f, sizeof f, "%s", t); activate(m, f); return; }
    }
    if ((down & BTN_CONFIRM) && selected[0]) { char f[STRLEN]; snprintf(f, sizeof f, "%s", selected); activate(m, f); return; }
    if (down & BTN_BACK) { back(m); return; }
    if ((down & BTN_PAUSE) && streq(m, "pause")) closemenu();
}