#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "baba.h"

/* Special glyphs used in the save-slot labels. The game font is presumed to use
   single-byte (Latin-1) codes; adjust if your font maps them differently. */
#define SYM_TIME   "\xA3"   /* £ */
#define SYM_CLEARS "\xA4"   /* ¤ */

/* ---------------- helpers ---------------- */
static const char *L(const char *id) {              /* langtext() with rotating buffers */
    static char buf[8][USTRLEN];
    static int k = 0;
    k = (k + 1) % 8;
    langtext(id, buf[k], USTRLEN);
    return buf[k];
}

static const char *LC(const char *id, const char *suffix) {
    static char buf[4][USTRLEN];
    static int k = 0;
    k = (k + 1) % 4;
    snprintf(buf[k], USTRLEN, "%s%s", L(id), suffix);
    return buf[k];
}

static double centerx(void) { return roomsizex * tilesize * 0.5 * spritedata->values[TILEMULT]; }

static void select_opts(const char *const *names, int n, int choice) {
    StrList opts = {0};
    for (int i = 0; i < n; i++) sl_push(&opts, names[i]);
    makeselection(&opts, choice);
    sl_free(&opts);
}

static int toggle_setting(const char *key) {
    int c1, c2;
    return gettoggle(atoi(MF_read("settings", "settings", key)), &c1, &c2);
}

static void button(const char *f, double x, double y, double w, double h, const char *text,
                   const char *menuname, int c1, int c2, const char *id) {
    createbutton(f, x, y, 2, w, h, text, menuname, c1, c2, id, false, 0);
}

static int levelnum_symbol(double x, double y) {
    int symbolid = MF_specialcreate("Editor_levelnum");
    Unit *s = MF_getunit(symbolid);
    s->x = x;
    s->y = y;
    s->layer = 3;
    return symbolid;
}

/* ---------------- main / pause / settings ---------------- */
/* 3DS: buttons are drawn 18 px high (render3ds.c); the PC layouts stacked them one tile
   (16 px) apart, so they touched and the letters crowded. Stacked buttons use MSTEP instead. */
#define MSTEP 22.0

static void main_enter(const char *parent, const char *name, const char *bid) {
    (void)parent;
    double x = screenw * 0.5, y = screenh * 0.5 + tilesize;
    bool disable = MF_unfinished();
    const char *build = generaldata->strings[BUILD];

    button("start", x, y, 8, 1, L("main_start"), name, 3, 2, bid);
    y += MSTEP;
    button("settings", x, y, 8, 1, L("settings"), name, 3, 2, bid);

    if (streq(build, "debug")) {
        y += MSTEP;
        createbutton("custom", x, y, 2, 8, 1, L("main_custom"), name, 3, 2, bid, disable, 0);
        y += MSTEP;
        createbutton("editor", x, y, 2, 8, 1, L("main_editor"), name, 3, 2, bid, disable, 0);
    }

    y += MSTEP;
    button("credits", x, y, 8, 1, L("credits"), name, 3, 2, bid);

    if (!streq(build, "n")) {
        y += MSTEP;
        button("quit", x, y, 8, 1, L("main_exit"), name, 3, 2, bid);
    }

    if (!streq(generaldata->strings[LANG], "en"))
        writetext(L("intro_madeby"), 0, screenw * 0.5, screenh - tilesize * 0.8, name, true, 1, true, NULL, 0);
}

static void pause_enter(const char *parent, const char *name, const char *bid) {
    double mx = screenw * 0.5, y = tilesize * 2;
    char leveltitle[USTRLEN * 2];

    snprintf(leveltitle, sizeof leveltitle, "%s", generaldata->strings[LEVELNAME]);
    if ((int)strlen(generaldata->strings[LEVELNUMBER_NAME]) > leveltree.count)
        snprintf(leveltitle, sizeof leveltitle, "%s: %s", generaldata->strings[LEVELNUMBER_NAME], generaldata->strings[LEVELNAME]);
    if (VI(editor, LEVELTYPE) == 1)
        snprintf(leveltitle, sizeof leveltitle, "%s", generaldata->strings[LEVELNAME]);

    displaylevelname(leveltitle, generaldata->strings[CURRLEVEL], 2, name, true, mx, tilesize * 0.5, true);

    y += MSTEP; button("resume", mx, y, 8, 1, L("resume"), name, 1, 3, bid);
    y += MSTEP; button("restart", mx, y, 8, 1, L("restart"), name, 1, 3, bid);
    y += MSTEP; button("settings", mx, y, 8, 1, L("settings"), name, 1, 3, bid);
    y += MSTEP;
    createbutton("return", mx, y, 2, 8, 1, L("pause_returnmap"), name, 1, 3, bid, leveltree.count <= 1, 0);
    y += MSTEP * 1.5; button("returnmain", mx, y, 8, 1, L("pause_returnmain"), name, 1, 3, bid);

    /* 3DS: the rules list (writerules) is drawn on the top screen by render3ds.c
       (draw_pause_rules), over the dimmed level: on the bottom screen it did not fit */
    (void)parent;
}

static void settings_enter(const char *parent, const char *name, const char *bid) {
    (void)parent;
    const char *build = generaldata->strings[BUILD];
    static const int col1[2] = { 1, 3 }, col2[2] = { 1, 4 };
    double x = screenw * 0.5, y = tilesize;           /* 3DS: higher, to fit the MSTEP rows */

    writetext(LC("settings", ":"), 0, x, y, name, true, 2, true, NULL, 0);

    /* 3DS layout: the PC one (labels at x - 6 / 8.5 tiles, 8-tile sliders in the middle) was made
       for 24 px tiles; with 16 px tiles and 10 px letters the labels ran into the sliders. Labels
       from the left edge (up to 20 letters), 6-tile sliders aligned to the right edge. */
    double lx = 4, sx = screenw - tilesize * 3 - 8;
    y += 28;
    writetext(LC("settings_music", ":"), 0, lx, y, name, false, 2, true, NULL, 0);
    slider("music", sx, y, 6, col1, col2, bid, 0, 100, atof(MF_read("settings", "settings", "music")));

    y += MSTEP;
    writetext(LC("settings_sound", ":"), 0, lx, y, name, false, 2, true, NULL, 0);
    slider("sound", sx, y, 6, col1, col2, bid, 0, 100, atof(MF_read("settings", "settings", "sound")));

    y += MSTEP;
    writetext(LC("settings_repeat", ":"), 0, lx, y, name, false, 2, true, NULL, 0);
    slider("delay", sx, y, 6, col1, col2, bid, 7, 20, atof(MF_read("settings", "settings", "delay")));

    x = screenw * 0.5;
    y += 28;

    if (streq(build, "debug")) {
        button("language", x, y, 16, 1, L("settings_language"), name, 3, 2, bid);
        y += tilesize;
    }

    if (!streq(build, "n")) {
        button("controls", x, y, 16, 1, L("controls"), name, 3, 2, bid);
        y += tilesize;
        createbutton("fullscreen", x, y, 2, 16, 1, L("settings_fullscreen"), name, 3, 2, bid, false, toggle_setting("fullscreen"));
        y += tilesize;
    }

    static const struct { const char *f, *key, *label; } toggles[] = {
        { "grid", "grid", "settings_grid" }, { "wobble", "wobble", "settings_wobble" },
        { "contrast", "contrast", "settings_palette" }, { "restartask", "restartask", "settings_restart" },
        { "zoom", "zoom", "settings_zoom" },
    };
    for (size_t i = 0; i < sizeof toggles / sizeof toggles[0]; i++) {
        createbutton(toggles[i].f, x, y, 2, 16, 1, L(toggles[i].label), name, 3, 2, bid, false, toggle_setting(toggles[i].key));
        y += MSTEP;
    }

    button("return", x, y, 16, 1, L("return"), name, 3, 2, bid);
}

/* ---------------- controls ---------------- */
static void controls_enter(const char *parent, const char *name, const char *bid) {
    (void)parent;
    double x = screenw * 0.5, y = 3 * tilesize;
    writetext(LC("controls_setup", ":"), 0, x, y, name, true, 2, true, NULL, 0);

    char padname[USTRLEN] = "", padtext[USTRLEN];
    int pad = MF_profilefound_ex(padname, sizeof padname);
    snprintf(padtext, sizeof padtext, "%s", L("controls_noconnectedgamepad"));

    if (pad == 1) {
        char shortname[32];
        snprintf(shortname, sizeof shortname, "%.25s", padname);
        for (char *p = shortname; *p; p++) *p = (char)tolower((unsigned char)*p);
        snprintf(padtext, sizeof padtext, "%s: %s", L("controls_gamepadname"), shortname);
    } else if (pad == 0) {
        snprintf(padtext, sizeof padtext, "%s", L("controls_unknowngamepad"));
    }

    y += tilesize;
    writetext(padtext, 0, x, y, name, true, 2, true, NULL, 0);

    y += tilesize * 2;   button("detect", x, y, 16, 1, L("controls_detectgamepad"), name, 3, 2, bid);
    y += tilesize * 2;   button("gamepad", x, y, 16, 1, L("controls_gamepadsetup"), name, 3, 2, bid);
    y += tilesize;       button("default_gamepad", x, y, 16, 1, L("controls_defaultgamepad"), name, 3, 2, bid);
    y += tilesize * 1.5; button("keyboard", x, y, 16, 1, L("controls_keysetup"), name, 3, 2, bid);
    y += tilesize;       button("default_keyboard", x, y, 16, 1, L("controls_defaultkey"), name, 3, 2, bid);
    y += tilesize * 2;   button("return", x, y, 16, 1, L("return"), name, 3, 2, bid);
}

static void control_row(const char *a, const char *labelkey, double x, double y, bool pad,
                        const char *menuname, const char *bid) {
    char b[STRLEN];
    snprintf(b, sizeof b, "%s2", a);
    button(a, x - tilesize * 6, y, 4, 1, L(labelkey), menuname, 3, 2, bid);
    createcontrolicon(a, pad, x + tilesize * 2.5, y, bid, 0, -1);
    button(b, x - tilesize * 1, y, 4, 1, LC(labelkey, " 2"), menuname, 3, 2, bid);
    createcontrolicon(b, pad, x + tilesize * 4.5, y, bid, 0, -1);
}

static void control_pause(double x, double y, bool pad, const char *menuname, const char *bid) {
    button("pause", x - tilesize * 3, y, 8, 1, L("pause"), menuname, 3, 2, bid);
    createcontrolicon("pause", pad, x + tilesize * 3.5, y, bid, 0, -1);
}

static void gamepad_enter(const char *parent, const char *name, const char *bid) {
    (void)parent;
    double x = screenw * 0.5, y = 3 * tilesize;
    button("return", x, y, 16, 1, L("return"), name, 3, 2, bid);

    x += tilesize * 1.5;
    y += tilesize * 2;
    static const char *rows[][2] = { {"move","move"}, {"idle","idle"}, {"undo","undo"},
                                     {"restart","controls_restart"}, {"confirm","confirm"} };
    for (int i = 0; i < 5; i++) {
        control_row(rows[i][0], rows[i][1], x, y, true, name, bid);
        y += tilesize * 1.4;
    }
    control_pause(x, y, true, name, bid);
}

static void keyboard_enter(const char *parent, const char *name, const char *bid) {
    (void)parent;
    double x = centerx(), y = 3 * tilesize;
    button("return", x, y, 16, 1, L("return"), name, 3, 2, bid);

    y += tilesize * 2;
    static const char *dirsrows[] = { "right", "up", "left", "down" };
    for (int i = 0; i < 4; i++) {
        control_row(dirsrows[i], dirsrows[i], x, y, false, name, bid);
        y += (i < 3) ? tilesize : tilesize * 1.2;
    }
    static const char *rows[][2] = { {"idle","idle"}, {"undo","undo"},
                                     {"restart","controls_restart"}, {"confirm","confirm"} };
    for (int i = 0; i < 4; i++) {
        control_row(rows[i][0], rows[i][1], x, y, false, name, bid);
        y += tilesize;
    }
    control_pause(x, y, false, name, bid);
}

static void change_enter(const char *parent, const char *name, const char *bid) {
    (void)parent; (void)bid;
    writetext(L("controls_pressany"), 0, screenw * 0.5, screenh * 0.5, name, true, 2, true, NULL, 0);
}

/* ---------------- editor: world / level / name ---------------- */
static void world_enter(const char *parent, const char *name, const char *bid) {
    (void)parent;
    double x = screenw * 0.5, y = tilesize * 1.5;
    button("return", x, y, 16, 1, L("return"), name, 3, 2, bid);
    y += tilesize * 2;
    writetext("select the world you want to edit:", 0, x, y, name, true, 1, true, NULL, 0);
}

static void level_enter(const char *parent, const char *name, const char *bid) {
    (void)parent; (void)bid;
    double x = screenw * 0.5, y = tilesize * 0.5;
    writetext("select the level you want to edit:", 0, x, y, name, true, 2, true, NULL, 0);
    y += tilesize * 2;
    button("newlevel", x, y, 10, 1, "create a new level", name, 3, 2, "LevelButton");
    button("themes", x, y + tilesize, 10, 1, "edit themes", name, 3, 2, "LevelButton");
    button("return", x, y + tilesize * 2, 10, 1, "return to world list", name, 3, 2, "LevelButton");
    MF_visible("LevelButton", 1);
    editor->values[STATE] = 0;
}
static void level_leave(const char *p, const char *n, const char *b) {
    (void)p; (void)n; (void)b;
    MF_delete("LevelButton");
    MF_letterclear("leveltext", -1);
    MF_letterclear("nametext", -1);
}
static void level_sleave(const char *p, const char *n, const char *b) {
    (void)p; (void)n; (void)b;
    MF_visible("LevelButton", 0);
    MF_letterclear("nametext", -1);
}
static void level_sreturn(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_visible("LevelButton", 1); }

static void name_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    writetext("enter the name:", 0, centerx(), tilesize * 1.5, name, true, -1, true, NULL, 0);
}
static void name_leave(const char *p, const char *n, const char *b) {
    (void)p; (void)n; (void)b;
    MF_delete("LetterButton");
    MF_letterclear("nametext", -1);
}

/* ---------------- editor main screen ---------------- */
static void editor_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    displaylevelname(generaldata->strings[LEVELNAME], generaldata->strings[CURRLEVEL], -1, "editorname", false, 0, 0, true);

    double x = screenw - tilesize * 2, y = tilesize * 0.5;
    button("menu", x, y, 4, 1, "menu", name, 3, 2, NULL);      x -= tilesize * 4;
    button("objects", x, y, 4, 1, "objects", name, 3, 2, NULL); x -= tilesize * 2.5;
    button("l3", x, y, 1, 1, "3", name, 3, 2, NULL);           x -= tilesize;
    button("l2", x, y, 1, 1, "2", name, 3, 2, NULL);           x -= tilesize;
    button("l1", x, y, 1, 1, "1", name, 3, 2, NULL);           x -= tilesize * 2;
    button("save", x, y, 3, 1, "save", name, 3, 2, NULL);

    x = tilesize * 2.5;
    y = screenh - tilesize * 0.5;
    button("addlevel", x, y, 5, 1, "add level", name, 3, 2, NULL);   x += tilesize * 5.5;
    button("selector", x, y, 6, 1, "set selector", name, 3, 2, NULL); x += tilesize * 5;
    button("addpath", x, y, 4, 1, "add path", name, 3, 2, NULL);     x += tilesize * 4;
    button("setpath", x, y, 4, 1, "set path", name, 3, 2, NULL);

    editor->values[STATE] = 0;
}
static void editor_leave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_delete("EditorButton"); }
static void editor_sleave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_visible("EditorButton", 0); }
static void editor_sreturn(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_visible("EditorButton", 1); }

static void editormenu_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    double x = screenw * 0.5, y = tilesize * 3;
    static const char *items[][2] = {
        {"closemenu","close menu"}, {"return","return to level list"}, {"rename","rename level"},
        {"theme","change level theme"}, {"palette","change level palette"},
        {"objectsetup","object settings"}, {"mapsetup","map-related settings"},
    };
    for (int i = 0; i < 7; i++) {
        button(items[i][0], x, y, 16, 1, items[i][1], name, 3, 2, "EditorMenuButton");
        y += tilesize;
    }
    y += tilesize;
    button("delete", x, y, 16, 1, "delete level", name, 3, 2, "EditorMenuButton");

    y += tilesize * 2;
    writetext("change level size:", 0, x, y, name, true, -1, true, NULL, 0);
    y += tilesize;

    static const char *sizes[][2] = {
        {"s148","14x8"}, {"s1710","17x10"}, {"s1616","16x16"}, {"s2616","26x16"}, {"s3018","30x18"},
        {"s2020","20x20"}, {"s2620","26x20"}, {"s3520","35x20"}, {"s5230","52x30"},
    };
    for (int i = 0; i < 9; i++)
        button(sizes[i][0], x + tilesize * (-12 + 3 * i), y, 3, 1, sizes[i][1], name, 3, 2, "EditorMenuButton");
}
static void editormenu_leave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_delete("EditorMenuButton"); }
static void editormenu_sleave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_visible("EditorMenuButton", 0); }
static void editormenu_sreturn(const char *parent, const char *n, const char *b) {
    (void)n; (void)b;
    MF_visible("EditorMenuButton", 1);
    if (streq(parent, "name")) {
        MF_letterclear("editorname", -1);
        writetext(generaldata->strings[LEVELNAME], 0, tilesize * 0.5, tilesize * 0.5, "editorname", false, 2, true, NULL, 0);
        MF_letterhide("editorname", 1);
    }
}

/* ---------------- palette ---------------- */
static void palette_buttons(const StrList *pals, double x, double *y, const char *menuname, const char *group) {
    for (int i = 0; i < pals->count; i++) {
        char label[USTRLEN];
        size_t n = strlen(pals->data[i]);
        snprintf(label, sizeof label, "%.*s", (int)(n >= 4 ? n - 4 : 0), pals->data[i]);
        *y += tilesize;
        button(pals->data[i], x, *y, 8, 1, label, menuname, 3, 2, group);
    }
}

static void palette_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    StrList rootpals = {0}, pals = {0};
    char path[USTRLEN];
    MF_filelist("Data/Palettes/", "*.png", &rootpals);
    snprintf(path, sizeof path, "Data/Worlds/%s/Palettes/", generaldata->strings[WORLD]);
    MF_filelist(path, "*.png", &pals);

    double x = centerx(), y = tilesize * 2;
    writetext("select the palette you want to use:", 0, x, y, name, true, -1, true, NULL, 0);
    x *= 0.5;
    y += tilesize;
    button("return", x, y, 8, 1, "return", name, 3, 2, "PaletteButton");
    palette_buttons(&rootpals, x, &y, name, "RootPaletteButton");
    palette_buttons(&pals, x, &y, name, "PaletteButton");

    sl_free(&rootpals);
    sl_free(&pals);
}
static void palette_leave(const char *p, const char *n, const char *b) {
    (void)p; (void)n; (void)b;
    MF_delete("PaletteButton");
    MF_delete("RootPaletteButton");
}

/* ---------------- map setup ---------------- */
static void arrows(double x, double y, const char *menuname, const char *group, double o1, double o2, double o3, double o4) {
    button("y--", x + tilesize * o1, y, 1, 1, "<<", menuname, 3, 2, group);
    button("y-",  x + tilesize * o2, y, 1, 1, "<",  menuname, 3, 2, group);
    button("y+",  x + tilesize * o3, y, 1, 1, ">",  menuname, 3, 2, group);
    button("y++", x + tilesize * o4, y, 1, 1, ">>", menuname, 3, 2, group);
}

static void mapsetup_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    double tm = spritedata->values[TILEMULT];
    double x = centerx(), y = tilesize * 2;

    writetext("what is this level?", 0, x, y, name, true, -1, true, NULL, 0);
    y += tilesize;
    button("islevel", roomsizex * tilesize * 0.25 * tm, y, 8, 1, "level", name, 3, 2, "MapSetupButton");
    button("ismap", roomsizex * tilesize * 0.75 * tm, y, 8, 1, "map", name, 3, 2, "MapSetupButton");
    static const char *lm[] = { "islevel", "ismap" };
    select_opts(lm, 2, VI(editor, LEVELTYPE) + 1);

    y += tilesize; writetext("levels needed for clear:", 0, x, y, name, true, -1, true, NULL, 0);
    y += tilesize; writetext("(zero -> unclearable)", 0, x, y, name, true, -1, true, NULL, 0);
    y += tilesize;
    arrows(x, y, name, "MapSetupButton", -2, -1, 1, 2);

    int sid = levelnum_symbol(Xoffset + x, Yoffset + y);
    MF_getunit(sid)->values[TYPE] = editor->values[UNLOCKCOUNT];

    y += tilesize * 2; button("seticons", x, y, 16, 1, "map icon setup", name, 3, 2, "MapSetupButton");
    y += tilesize * 2; writetext("level to return to after beating:", 0, x, y, name, true, -1, true, NULL, 0);
    y += tilesize;     button("reset", x, y, 16, 1, "parent level", name, 3, 2, "MapSetupButton");

    int customparent = 1;
    const char *cparentname = "select a level";
    if (editor2->strings[CUSTOMPARENT][0]) {
        customparent = 2;
        cparentname = editor2->strings[CUSTOMPARENTNAME];
    }
    static const char *rs[] = { "reset" };
    select_opts(rs, 1, customparent);

    y += tilesize;     button("changelevel", x, y, 16, 1, cparentname, name, 3, 2, "MapSetupButton");
    y += tilesize * 2; button("return", x, y, 8, 1, "return", name, 3, 2, "MapSetupButton");
}
static void mapsetup_leave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_delete("MapSetupButton"); }
static void mapsetup_sleave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_visible("MapSetupButton", 0); }
static void mapsetup_sreturn(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_visible("MapSetupButton", 1); }

/* ---------------- add level ---------------- */
static void addlevel_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    double x = centerx(), leftx = tilesize * 2, y = tilesize * 1.5;
    Unit *unit = MF_getunit(VI(editor, EDITTARGET));

    writetext("which level this leads to:", 0, x, y, name, true, -1, true, NULL, 0);
    y += tilesize;
    button("changelevel", x, y, 16, 1, unit->strings[U_LEVELNAME], name, 3, 2, "AddLevel");

    y += tilesize * 3;
    writetext("icon colour:", 0, leftx, y, name, false, -1, true, NULL, 0);

    y += tilesize * 3;
    writetext("initial state:", 0, leftx - tilesize * 1.5, y, name, false, -1, true, NULL, 0);
    button("s1", leftx + tilesize * 6, y, 3.5, 1, "hidden", name, 3, 2, "AddLevel");
    button("s2", leftx + tilesize * 9.5, y, 3.5, 1, "normal", name, 3, 2, "AddLevel");
    button("s3", leftx + tilesize * 13, y, 3.5, 1, "opened", name, 3, 2, "AddLevel");
    static const char *ss[] = { "s1", "s2", "s3" };
    select_opts(ss, 3, VI(unit, COMPLETED) + 1);

    y += tilesize;
    writetext("symbol style:", 0, leftx - tilesize * 1.5, y, name, false, -1, true, NULL, 0);
    button("l1", leftx + tilesize * 5.5, y, 2.5, 1, "none", name, 3, 2, "AddLevel");
    button("l2", leftx + tilesize * 8.6, y, 3.5, 1, "numbers", name, 3, 2, "AddLevel");
    button("l3", leftx + tilesize * 11.6, y, 2.5, 1, "text", name, 3, 2, "AddLevel");
    button("l4", leftx + tilesize * 14.1, y, 2.5, 1, "dots", name, 3, 2, "AddLevel");
    button("l5", leftx + tilesize * 16.4, y, 2, 1, "...", name, 3, 2, "AddLevel");

    int lselect = VI(unit, VISUALSTYLE);
    if (lselect == -2) lselect = -1;
    else if (lselect == -1) lselect = 3;
    static const char *ls[] = { "l1", "l2", "l3", "l4", "l5" };
    select_opts(ls, 5, lselect + 2);

    y += tilesize;
    writetext("symbol:", 0, leftx - tilesize * 1.5, y, name, false, -1, true, NULL, 0);
    arrows(leftx, y, name, "AddLevel", 5, 6, 9, 10);
    levelnum_symbol(Xoffset + leftx + tilesize * 7.5, Yoffset + y);

    y += tilesize;
    button("return", x, y, 16, 1, "return", name, 3, 2, "AddLevel");
}
static void addlevel_sleave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_visible("AddLevel", 0); }
static void addlevel_sreturn(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_visible("AddLevel", 1); }
static void addlevel_leave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_delete("AddLevel"); }

/* ---------------- selection screens ---------------- */
static void levelselect_leave(const char *parent, const char *n, const char *b) {
    (void)n; (void)b;
    MF_delete("LevelButton");
    MF_letterclear("leveltext", -1);
    Unit *unit = MF_getunit(VI(editor, EDITTARGET));
    updatebuttontext("changelevel", unit->strings[U_LEVELNAME], parent);
}
static void maplevelselect_leave(const char *parent, const char *n, const char *b) {
    (void)n; (void)b;
    MF_delete("LevelButton");
    MF_letterclear("leveltext", -1);
    updatebuttontext("changelevel", editor2->strings[CUSTOMPARENTNAME], parent);
}
static void spriteselect_leave(const char *p, const char *n, const char *b) {
    (void)p; (void)n; (void)b;
    MF_delete("SpriteButton");
    MF_letterclear("leveltext", -1);
}

static void icon_return_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    button("return", centerx(), tilesize * 1.5, 16, 1, "return", name, 3, 2, "IconButton");
}
static void icon_leave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_delete("IconButton"); }
static void icon_sleave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_visible("IconButton", 0); }
static void icon_sreturn(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_visible("IconButton", 1); }

static void deleteconfirm_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    double x = centerx();
    double y = roomsizey * tilesize * 0.5 * spritedata->values[TILEMULT] - tilesize * 3;
    writetext("really remove this level?", 0, x, y, name, true, -1, true, NULL, 0);
    y += tilesize * 2; button("yes", x, y, 16, 1, "yes", name, 3, 2, "DeleteConfirm");
    y += tilesize * 2; button("no", x, y, 16, 1, "no", name, 3, 2, "DeleteConfirm");
}
static void deleteconfirm_leave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_delete("DeleteConfirm"); }

/* ---------------- paths ---------------- */
static void setpath_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    double tm = spritedata->values[TILEMULT];
    double x = centerx(), y = tilesize * 2.5;

    button("return", x, y, 16, 1, "return", name, 3, 2, "PathButton");
    y += tilesize;
    button("hidden", roomsizex * tilesize * 0.25 * tm, y, 8, 1, "hidden", name, 3, 2, "PathButton");
    button("visible", roomsizex * tilesize * 0.75 * tm, y, 8, 1, "visible", name, 3, 2, "PathButton");
    static const char *hv[] = { "hidden", "visible" };
    select_opts(hv, 2, VI(editor, PATHSTYLE) + 1);

    y += tilesize;
    writetext("is this path locked?", 0, x, y, name, true, -1, true, NULL, 0);
    y += tilesize;
    button("s1", roomsizex * tilesize * 0.2 * tm, y, 6, 1, "nope", name, 3, 2, "PathButton");
    button("s2", roomsizex * tilesize * 0.5 * tm, y, 6, 1, "level clears", name, 3, 2, "PathButton");
    button("s3", roomsizex * tilesize * 0.8 * tm, y, 6, 1, "map clears", name, 3, 2, "PathButton");
    static const char *ss[] = { "s1", "s2", "s3" };
    select_opts(ss, 3, VI(editor, PATHGATE) + 1);

    y += tilesize;
    levelnum_symbol(Xoffset + x, Yoffset + y);
    arrows(x, y, name, "PathButton", -2, -1, 1, 2);
}
static void setpath_leave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_delete("PathButton"); }

/* ---------------- objects ---------------- */
static void objectsetup_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    double x = centerx(), y = tilesize * 1.5;
    button("return", x, y, 16, 1, "return", name, 3, 2, "ObjectButton");

    if (VI(editor, OBJECTSETUPTYPE) == 0) {
        y += tilesize * 2;
    } else if (VI(editor, OBJECTSETUPTYPE) == 1) {
        y += tilesize;
        button("palette", x, y, 16, 1, "change palette", name, 3, 2, "ObjectButton");
        y += tilesize;
    }
    writetext("select the object you wish to edit:", 0, x, y, name, true, -1, true, NULL, 0);
}
static void objectsetup_leave(const char *p, const char *n, const char *b) {
    (void)p; (void)n; (void)b;
    MF_delete("ObjectButton");
    MF_delete("ChangedTile");
}
static void objectsetup_sleave(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    MF_visible("ObjectButton", 0);
    if (!streq(name, "palette")) MF_delete("ChangedTile");
    else MF_visible("ChangedTile", 0);
}
static void objectsetup_sreturn(const char *p, const char *n, const char *b) {
    (void)p; (void)n; (void)b;
    MF_visible("ObjectButton", 1);
    MF_visible("ChangedTile", 1);
}

static void write_objectinfo(double x, double y) {
    Unit *unit = MF_getunit(VI(editor, EDITTARGET));
    char info[USTRLEN * 3];
    snprintf(info, sizeof info, "%s (%s) - %s", unit->strings[UNITNAME], unit->className, unit->strings[UNITTYPE]);
    writetext(info, 0, x, y, "objectinfo", true, -1, true, NULL, 0);
}

static void objectedit_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    double x = screenw * 0.5, y = tilesize * 1.5;
    Unit *unit = MF_getunit(VI(editor, EDITTARGET));

    button("return", x, y, 16, 1, "return", name, 3, 2, "ObjectEditButton");
    y += tilesize * 2;
    write_objectinfo(x, y);

    x = screenw * 0.65;
    y += tilesize; button("sprite", x, y, 12, 1, "change sprite", name, 3, 2, "ObjectEditButton");
    y += tilesize; button("name", x, y, 12, 1, "change name", name, 3, 2, "ObjectEditButton");
    y += tilesize; button("type", x, y, 12, 1, "change type", name, 3, 2, "ObjectEditButton");
    y += tilesize; writetext("change colour:", 0, x, y, name, true, -1, true, NULL, 0);
    y += tilesize;
    button("colour", x - tilesize * 3.5, y, 7, 1, "base colour", name, 3, 2, "ObjectEditButton");
    button("acolour", x + tilesize * 3.5, y, 7, 1, "active colour", name, 3, 2, "ObjectEditButton");

    y += tilesize; writetext("animation style:", 0, x, y, name, true, -1, true, NULL, 0);
    y += tilesize;
    double w = 4.5, bw = w * tilesize, bh = tilesize, ox = x - bw;
    button("a1", ox, y, w, 1, "none", name, 3, 2, "ObjectEditButton");
    button("a2", ox + bw, y, w, 1, "dirs", name, 3, 2, "ObjectEditButton");
    button("a3", ox + bw * 2, y, w, 1, "anim", name, 3, 2, "ObjectEditButton");
    button("a4", ox, y + bh, w, 1, "anim-dirs", name, 3, 2, "ObjectEditButton");
    button("a5", ox + bw, y + bh, w, 1, "character", name, 3, 2, "ObjectEditButton");
    button("a6", ox + bw * 2, y + bh, w, 1, "tiled", name, 3, 2, "ObjectEditButton");

    int t = VI(unit, TILING), aselect = t;
    if (t == 4) aselect = 1;
    else if (t == 3) aselect = 2;
    else if (t == 2) aselect = 3;
    else if (t == 1) aselect = 4;
    static const char *as[] = { "a1", "a2", "a3", "a4", "a5", "a6" };
    select_opts(as, 6, aselect + 2);

    y += tilesize * 2; writetext("text type:", 0, x, y, name, true, -1, true, NULL, 0);
    y += tilesize;
    button("w1", ox, y, w, 1, "baba", name, 3, 2, "ObjectEditButton");
    button("w2", ox + bw, y, w, 1, "is", name, 3, 2, "ObjectEditButton");
    button("w3", ox + bw * 2, y, w, 1, "you", name, 3, 2, "ObjectEditButton");
    static const char *ws[] = { "w1", "w2", "w3" };
    select_opts(ws, 3, VI(unit, TYPE) + 1);

    y += tilesize; writetext("manual text type selection:", 0, x, y, name, true, -1, true, NULL, 0);
    y += tilesize;
    button("-", x - tilesize, y, 1, 1, "<", name, 3, 2, "ObjectEditButton");
    button("+", x + tilesize, y, 1, 1, ">", name, 3, 2, "ObjectEditButton");
    Unit *s1 = MF_getunit(levelnum_symbol(x, y));
    s1->values[1] = 0;
    s1->values[TYPE] = unit->values[TYPE];

    y += tilesize; writetext("z level:", 0, x, y, name, true, -1, true, NULL, 0);
    y += tilesize;
    button("l-", x - tilesize, y, 1, 1, "<", name, 3, 2, "ObjectEditButton");
    button("l+", x + tilesize, y, 1, 1, ">", name, 3, 2, "ObjectEditButton");
    Unit *s2 = MF_getunit(levelnum_symbol(x, y));
    s2->values[1] = -1;
    s2->values[TYPE] = unit->values[ZLAYER];

    y += tilesize;
    button("reset", x, y, 12, 1, "reset all values", name, 3, 2, "ObjectEditButton");
}
static void objectedit_leave(const char *p, const char *n, const char *b) {
    (void)p; (void)n; (void)b;
    MF_delete("ObjectEditButton");
    MF_letterclear("objectinfo", 0);
}
static void objectedit_sleave(const char *p, const char *n, const char *b) {
    (void)p; (void)n; (void)b;
    MF_visible("ObjectEditButton", 0);
    MF_letterclear("objectinfo", 0);
}
static void objectedit_sreturn(const char *p, const char *n, const char *b) {
    (void)p; (void)n; (void)b;
    MF_visible("ObjectEditButton", 1);
    write_objectinfo(centerx(), tilesize * 3.5);
}

/* ---------------- themes / colours ---------------- */
static void themes_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    double x = centerx(), y = tilesize * 1.5;
    writetext("select the theme you want to edit:", 0, x, y, name, true, 1, true, NULL, 0);
    button("return", x, y + tilesize, 16, 1, "return", name, 3, 2, "ThemeChoice");
}
static void themes_leave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_delete("ThemeChoice"); }
static void themes_sleave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_visible("ThemeChoice", 0); }
static void themes_sreturn(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_visible("ThemeChoice", 1); }

static void themeselect_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    double x = centerx(), y = tilesize * 1.5;
    writetext("select the theme you want to use:", 0, x, y, name, true, 2, true, NULL, 0);
    button("return", x, y + tilesize, 16, 1, "return to level setup", name, 3, 2, "ThemeButton");
}
static void themeselect_leave(const char *p, const char *n, const char *b) {
    (void)p; (void)n; (void)b;
    MF_delete("ThemeButton");
    MF_delete("ThemeChoice");
    MF_letterclear("themes", -1);
}

static void objectcolour_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    double x = centerx(), y = tilesize * 2;
    writetext("what colour should this object use?", 0, x, y, name, true, -1, true, NULL, 0);
    button("return", x, y + tilesize, 8, 1, "return", name, 3, 2, "ColourButton");
}
static void objectcolour_leave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_delete("ColourButton"); }

/* ---------------- confirmations ---------------- */
static const int TIPCOLOUR[2] = { 1, 4 };

/* 3DS layout of the confirmations: question and tip are longer than 32 letters in English and
   writetext() wraps them on two lines, so each gets two lines of room (the PC layout put them
   one line apart and they overlapped); the buttons move down accordingly. */
#define CONFIRM_Y 40.0

static void restartconfirm_enter(const char *p, const char *name, const char *b) {
    (void)p; (void)b;
    double x = screenw * 0.5, y = CONFIRM_Y;
    writetext(L("restart_confirm"), 0, x, y, name, true, 2, true, NULL, 0);
    y += tilesize * 2.5;
    writetext(L("restart_tip"), 0, x, y, name, true, 2, true, TIPCOLOUR, 0);
    y += tilesize * 3.5; button("no", x, y, 16, 1, L("no"), name, 3, 2, "RestartConfirm");
    y += tilesize * 2;   button("yes", x, y, 16, 1, L("yes"), name, 3, 2, "RestartConfirm");
}
static void restartconfirm_leave(const char *p, const char *n, const char *b) { (void)p; (void)n; (void)b; MF_delete("RestartConfirm"); }

static void eraseconfirm_enter(const char *p, const char *name, const char *bid) {
    (void)p;
    double x = screenw * 0.5, y = CONFIRM_Y;               /* layout: see restartconfirm_enter */
    writetext(L("erase_confirm"), 0, x, y, name, true, 2, true, NULL, 0);
    y += tilesize * 2.5;
    writetext(L("erase_tip"), 0, x, y, name, true, 2, true, TIPCOLOUR, 0);
    y += tilesize * 3.5; button("no", x, y, 16, 1, L("no"), name, 3, 2, bid);
    y += tilesize * 2;   button("yes", x, y, 16, 1, L("yes"), name, 3, 2, bid);
}

static void watchintro_enter(const char *p, const char *name, const char *bid) {
    (void)p;
    double x = screenw * 0.5, y = screenh * 0.5 - tilesize * 4;
    writetext(L("intro_confirm"), 0, x, y, name, true, 2, true, NULL, 0);
    y += tilesize * 2; button("yes", x, y, 16, 1, L("yes"), name, 3, 2, bid);
    y += tilesize * 2; button("no", x, y, 16, 1, L("no"), name, 3, 2, bid);
    y += tilesize * 2; button("cancel", x, y, 16, 1, L("cancel"), name, 3, 2, bid);
}

static void langrestart_enter(const char *p, const char *name, const char *bid) {
    (void)p;
    double x = screenw * 0.5, y = screenh * 0.5 - tilesize * 3;
    writetext(L("lang_restart"), 0, x, y, name, true, 2, true, NULL, 0);
    y += tilesize * 2; button("yes", x, y, 16, 1, L("yes"), name, 3, 2, bid);
    y += tilesize * 2; button("no", x, y, 16, 1, L("no"), name, 3, 2, bid);
}

/* ---------------- custom levels / slots / languages ---------------- */
static void customlevels_enter(const char *p, const char *name, const char *bid) {
    (void)p;
    double x = screenw * 0.5, y = tilesize * 1.5;
    button("return", x, y, 16, 1, "return", name, 3, 2, bid);
    y += tilesize * 2;
    writetext("select the world you want to play:", 0, x, y, name, true, 1, true, NULL, 0);
    y += tilesize;

    StrList worlds = {0};
    MF_dirlist("Data/Worlds/*", &worlds);
    for (int i = 0; i < worlds.count; i++) {
        const char *v = worlds.data[i];
        size_t n = strlen(v);
        char folder[USTRLEN], path[USTRLEN * 2], wname[USTRLEN];
        snprintf(folder, sizeof folder, "%.*s", (int)(n >= 2 ? n - 2 : 0), v + (n > 0 ? 1 : 0));   /* strip first and last char */

        y += tilesize;
        snprintf(path, sizeof path, "Data/Worlds/%s/world_data.txt", folder);
        MF_setfile("world", path);
        snprintf(wname, sizeof wname, "%s", MF_read("world", "general", "name"));
        for (char *q = wname; *q; q++) *q = (char)tolower((unsigned char)*q);
        button(folder, x, y, 16, 1, wname, name, 3, 2, bid);
    }
    sl_free(&worlds);
}

/* builds the label of a save slot, exactly as the three copies in the Lua did */
static void slot_label(const char *savefile, int slot, char *out, size_t n) {
    MF_setfile("save", savefile);
    int prizes = atoi(MF_read("save", "baba_prize", "total"));
    int clears = atoi(MF_read("save", "baba_clears", "total"));
    int bonus  = atoi(MF_read("save", "baba_bonus", "total"));
    int timer  = atoi(MF_read("save", "baba", "time"));
    int win    = atoi(MF_read("save", "baba", "end"));
    int done   = atoi(MF_read("save", "baba", "done"));

    snprintf(out, n, "%s %d", L("slot"), slot);

    if (prizes > 0) {
        size_t len = 0;
        out[0] = 0;
        if (win == 1)  len += (size_t)snprintf(out + len, n - len, "{ ");
        if (done == 1) len += (size_t)snprintf(out + len, n - len, "} ");
        if (win == 1 || done == 1) len += (size_t)snprintf(out + len, n - len, "  ");
        snprintf(out + len, n - len, "%d:%02d" SYM_TIME "  %d@  %d" SYM_CLEARS,
                 timer / 3600, (timer / 60) % 60, prizes, clears);
    }

    if (bonus > 0) {
        size_t len = strlen(out);
        snprintf(out + len, n - len, "  (+%d)", bonus);
    }
}

/* 3DS layout: title and slots on the top screen (400 px wide), the other buttons on the bottom one */
#define TOPX 200.0

static void slots_enter(const char *p, const char *name, const char *bid) {
    (void)p;
    char label[USTRLEN];
    static const char *ids[] = { "s1", "s2", "s3" };

    MF_uiscreen(1);
    writetext(LC("slots_select", ":"), 0, TOPX, 40, name, true, 2, true, NULL, 0);
    for (int i = 0; i < 3; i++) {
        char file[16];
        snprintf(file, sizeof file, "%dba.ba", i);
        slot_label(file, i + 1, label, sizeof label);
        createbutton(ids[i], TOPX, 90 + i * 50, 2, 16, 2, label, name, 3, 2, bid, false, 0);
    }
    MF_setfile("save", "ba.ba");
    MF_uiscreen(0);

    double x = screenw * 0.5;
    button("return", x, 100, 16, 1, L("return"), name, 3, 2, bid);
    button("erase", x, 140, 16, 1, L("slots_erase"), name, 3, 2, bid);
}

static void slotserase_enter(const char *p, const char *name, const char *bid) {
    (void)p;
    char label[USTRLEN];

    MF_uiscreen(1);
    writetext(LC("erase_select", ":"), 0, TOPX, 40, name, true, 2, true, NULL, 0);
    for (int i = 0; i < 3; i++) {
        char file[16], id[8];
        snprintf(file, sizeof file, "%dba.ba", i);
        snprintf(id, sizeof id, "%dba", i);
        slot_label(file, i + 1, label, sizeof label);
        createbutton(id, TOPX, 90 + i * 50, 2, 16, 2, label, name, 2, 2, bid, false, 0);
    }
    MF_setfile("save", "ba.ba");
    MF_uiscreen(0);

    button("return", screenw * 0.5, 120, 16, 1, L("return"), name, 3, 2, bid);
}

static void languages_enter(const char *p, const char *name, const char *bid) {
    (void)p;
    double x = screenw * 0.5, y = screenh * 0.5 - tilesize * 4;
    writetext(LC("lang_setup", ":"), 0, x, y, name, true, 2, true, NULL, 0);

    StrList langs = {0}, options = {0};
    MF_filelist("Data/Languages/", "*.txt", &langs);
    y += tilesize * 2;

    int selection = 0;
    for (int c = 0; c < langs.count; c++) {
        const char *d = langs.data[c];
        size_t n = strlen(d);
        char buttonname[USTRLEN], langname[USTRLEN];

        MF_setfile("lang", d);
        snprintf(buttonname, sizeof buttonname, "%.*s", (int)(n >= 4 ? n - 4 : 0), d);
        snprintf(langname, sizeof langname, "%s", MF_read("lang", "general", "name"));
        button(buttonname, x, y, 16, 1, langname, name, 3, 2, bid);

        if (strlen(buttonname) >= 5 && streq(generaldata->strings[LANG], buttonname + 5)) selection = c + 1;
        sl_push(&options, buttonname);
        y += tilesize;
    }
    makeselection(&options, selection);

    char langfile[USTRLEN];
    snprintf(langfile, sizeof langfile, "lang_%s.txt", generaldata->strings[LANG]);
    MF_setfile("lang", langfile);

    y += tilesize;
    button("return", x, y, 16, 1, L("return"), name, 3, 2, bid);

    editor2->values[MENU_XDIM] = 1;
    editor2->values[MENU_YDIM] = langs.count + 1;

    sl_free(&langs);
    sl_free(&options);
}

/* ======================= structures (menu_position) ======================= */
#define CELL(n)       { n, 0, 0 }
#define CELLX(n, ox)  { n, ox, 0 }
#define ROW1(a)       { (const MenuCell[]){ a }, 1 }
#define ROW2(a, b)    { (const MenuCell[]){ a, b }, 2 }
#define LAYOUT(build, ...) { build, (const MenuRow[]){ __VA_ARGS__ }, \
                             (int)(sizeof((const MenuRow[]){ __VA_ARGS__ }) / sizeof(MenuRow)) }
#define STRUCT(...)   (const MenuLayout[]){ __VA_ARGS__ }, \
                      (int)(sizeof((const MenuLayout[]){ __VA_ARGS__ }) / sizeof(MenuLayout))
#define NOSTRUCT      NULL, 0

typedef struct { const char *name; MenuFuncs f; } MenuEntry;

static const MenuEntry MENUS[] = {
    { "main", { "MainMenuButton", main_enter, NULL, NULL, NULL, STRUCT(
        LAYOUT(NULL, ROW1(CELL("start")), ROW1(CELL("settings")), ROW1(CELL("credits")), ROW1(CELL("quit"))),
        LAYOUT("n", ROW1(CELL("start")), ROW1(CELL("settings")), ROW1(CELL("credits"))),
        LAYOUT("debug", ROW1(CELL("start")), ROW1(CELL("settings")), ROW1(CELL("custom")),
                        ROW1(CELL("editor")), ROW1(CELL("credits")), ROW1(CELL("quit")))) } },

    { "pause", { "PauseMenu", pause_enter, NULL, NULL, NULL, STRUCT(
        LAYOUT(NULL, ROW1(CELL("resume")), ROW1(CELL("restart")), ROW1(CELL("settings")),
                     ROW1(CELL("return")), ROW1(CELL("returnmain")))) } },

    { "settings", { "SettingsButton", settings_enter, NULL, NULL, NULL, STRUCT(
        LAYOUT(NULL, ROW1(CELLX("music", -144)), ROW1(CELLX("sound", -144)), ROW1(CELLX("delay", -204)),
                     ROW1(CELL("controls")), ROW1(CELL("fullscreen")), ROW1(CELL("grid")), ROW1(CELL("wobble")),
                     ROW1(CELL("contrast")), ROW1(CELL("restartask")), ROW1(CELL("zoom")), ROW1(CELL("return"))),
        LAYOUT("n", ROW1(CELLX("music", -144)), ROW1(CELLX("sound", -144)), ROW1(CELLX("delay", -204)),
                    ROW1(CELL("grid")), ROW1(CELL("wobble")), ROW1(CELL("contrast")),
                    ROW1(CELL("restartask")), ROW1(CELL("zoom")), ROW1(CELL("return")))) } },

    { "controls", { "ControlsButton", controls_enter, NULL, NULL, NULL, STRUCT(
        LAYOUT(NULL, ROW1(CELL("detect")), ROW1(CELL("gamepad")), ROW1(CELL("default_gamepad")),
                     ROW1(CELL("keyboard")), ROW1(CELL("default_keyboard")), ROW1(CELL("return")))) } },

    { "gamepad", { "KeyConfigButton", gamepad_enter, NULL, NULL, NULL, STRUCT(
        LAYOUT(NULL, ROW1(CELL("return")), ROW2(CELL("move"), CELL("move2")), ROW2(CELL("idle"), CELL("idle2")),
                     ROW2(CELL("undo"), CELL("undo2")), ROW2(CELL("restart"), CELL("restart2")),
                     ROW2(CELL("confirm"), CELL("confirm2")), ROW1(CELL("pause")))) } },

    { "keyboard", { "KeyConfigButton", keyboard_enter, NULL, NULL, NULL, STRUCT(
        LAYOUT(NULL, ROW1(CELL("return")), ROW2(CELL("right"), CELL("right2")), ROW2(CELL("up"), CELL("up2")),
                     ROW2(CELL("left"), CELL("left2")), ROW2(CELL("down"), CELL("down2")),
                     ROW2(CELL("move"), CELL("move2")), ROW2(CELL("idle"), CELL("idle2")),
                     ROW2(CELL("undo"), CELL("undo2")), ROW2(CELL("restart"), CELL("restart2")),
                     ROW2(CELL("confirm"), CELL("confirm2")), ROW1(CELL("pause")))) } },

    { "change_keyboard", { "Change", change_enter, NULL, NULL, NULL, NOSTRUCT } },
    { "change_gamepad",  { "Change", change_enter, NULL, NULL, NULL, NOSTRUCT } },
    { "world",           { "WorldChoice", world_enter, NULL, NULL, NULL, NOSTRUCT } },
    { "level",           { NULL, level_enter, level_leave, level_sleave, level_sreturn, NOSTRUCT } },
    { "name",            { NULL, name_enter, name_leave, NULL, NULL, NOSTRUCT } },
    { "editor",          { NULL, editor_enter, editor_leave, editor_sleave, editor_sreturn, NOSTRUCT } },
    { "editormenu",      { NULL, editormenu_enter, editormenu_leave, editormenu_sleave, editormenu_sreturn, NOSTRUCT } },
    { "palette",         { NULL, palette_enter, palette_leave, NULL, NULL, NOSTRUCT } },
    { "mapsetup",        { NULL, mapsetup_enter, mapsetup_leave, mapsetup_sleave, mapsetup_sreturn, NOSTRUCT } },
    { "addlevel",        { NULL, addlevel_enter, addlevel_leave, addlevel_sleave, addlevel_sreturn, NOSTRUCT } },
    { "levelselect",     { NULL, NULL, levelselect_leave, NULL, NULL, NOSTRUCT } },
    { "maplevelselect",  { NULL, NULL, maplevelselect_leave, NULL, NULL, NOSTRUCT } },
    { "spriteselect",    { NULL, NULL, spriteselect_leave, NULL, NULL, NOSTRUCT } },
    { "iconselect",      { NULL, icon_return_enter, icon_leave, icon_sleave, icon_sreturn, NOSTRUCT } },
    { "icons",           { NULL, icon_return_enter, icon_leave, NULL, NULL, NOSTRUCT } },
    { "deleteconfirm",   { NULL, deleteconfirm_enter, deleteconfirm_leave, NULL, NULL, NOSTRUCT } },
    { "setpath",         { NULL, setpath_enter, setpath_leave, NULL, NULL, NOSTRUCT } },
    { "objectsetup",     { NULL, objectsetup_enter, objectsetup_leave, objectsetup_sleave, objectsetup_sreturn, NOSTRUCT } },
    { "objectedit",      { NULL, objectedit_enter, objectedit_leave, objectedit_sleave, objectedit_sreturn, NOSTRUCT } },
    { "themes",          { NULL, themes_enter, themes_leave, themes_sleave, themes_sreturn, NOSTRUCT } },
    { "themeselect",     { NULL, themeselect_enter, themeselect_leave, NULL, NULL, NOSTRUCT } },
    { "object_colour",   { NULL, objectcolour_enter, objectcolour_leave, NULL, NULL, NOSTRUCT } },
    { "restartconfirm",  { NULL, restartconfirm_enter, restartconfirm_leave, NULL, NULL, NOSTRUCT } },
    { "customlevels",    { "CustomLevels", customlevels_enter, NULL, NULL, NULL, NOSTRUCT } },

    { "slots", { "SlotMenu", slots_enter, NULL, NULL, NULL, STRUCT(
        LAYOUT(NULL, ROW1(CELL("s1")), ROW1(CELL("s2")), ROW1(CELL("s3")), ROW1(CELL("return")), ROW1(CELL("erase")))) } },

    { "slots_erase", { "SlotEraseMenu", slotserase_enter, NULL, NULL, NULL, STRUCT(
        LAYOUT(NULL, ROW1(CELL("0ba")), ROW1(CELL("1ba")), ROW1(CELL("2ba")), ROW1(CELL("return")))) } },

    { "eraseconfirm", { "EraseConfirm", eraseconfirm_enter, NULL, NULL, NULL, STRUCT(
        LAYOUT(NULL, ROW1(CELL("no")), ROW1(CELL("yes")))) } },

    { "watchintro", { "IntroConfirm", watchintro_enter, NULL, NULL, NULL, STRUCT(
        LAYOUT(NULL, ROW1(CELL("yes")), ROW1(CELL("no")), ROW1(CELL("cancel")))) } },

    { "languages", { "LanguageMenu", languages_enter, NULL, NULL, NULL, NOSTRUCT } },

    { "lang_restart", { "LangConfirm", langrestart_enter, NULL, NULL, NULL, STRUCT(
        LAYOUT(NULL, ROW1(CELL("yes")), ROW1(CELL("no")))) } },
};

const MenuFuncs *menufuncs_get(const char *menuname) {
    if (!menuname) return NULL;
    for (size_t i = 0; i < sizeof MENUS / sizeof MENUS[0]; i++)
        if (streq(MENUS[i].name, menuname)) return &MENUS[i].f;
    return NULL;
}