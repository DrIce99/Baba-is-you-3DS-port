#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "baba.h"

StrList menu;

void menu_init(const char *first) {
    sl_free(&menu);
    sl_push(&menu, first);
}

static void menu_push_front(const char *item) {
    sl_push(&menu, item);
    char *last = menu.data[menu.count - 1];
    memmove(&menu.data[1], &menu.data[0], (size_t)(menu.count - 1) * sizeof(char *));
    menu.data[0] = last;
}
static void menu_pop_front(void) {
    if (menu.count == 0) return;
    free(menu.data[0]);
    memmove(&menu.data[0], &menu.data[1], (size_t)(menu.count - 1) * sizeof(char *));
    menu.count--;
}
static const char *menu_top(void) { return menu.count > 0 ? menu.data[0] : ""; }
static void setstr(Unit *u, int idx, const char *s) { snprintf(u->strings[idx], USTRLEN, "%s", s ? s : ""); }

/* ---------------- text ---------------- */
void langtext(const char *id, char *out, size_t n) {
    const char *result = MF_read("lang", "texts", id);
    if (!result[0]) {
        char msg[USTRLEN];
        snprintf(msg, sizeof msg, "%s gave an empty langtext string!", id);
        MF_alert(msg);
        result = "not found";
    } else if (streq(result, "$s")) {
        result = id;
    }
    snprintf(out, n, "%s", result);
    for (char *p = out; *p; p++) *p = (char)tolower((unsigned char)*p);
}

void writetext(const char *text_, int owner, double xoffset, double yoffset, const char *type,
               bool centered, int layer_, bool absolute_unused, const int *colours_, int credits) {
    (void)absolute_unused;  /* Lua: `absolute_ or true` is always true, so offsets are always 0 */

    /* expand "#command" tokens via langtext() */
    char text[2048];
    size_t o = 0;
    for (const char *p = text_; *p && o < sizeof text - 1;) {
        if (*p == '#') {
            const char *s = p + 1;
            size_t n = strcspn(s, " ");
            char cmd[STRLEN], res[USTRLEN];
            snprintf(cmd, sizeof cmd, "%.*s", (int)(n < STRLEN - 1 ? n : STRLEN - 1), s);
            langtext(cmd, res, sizeof res);
            for (const char *r = res; *r && o < sizeof text - 1; r++) text[o++] = *r;
            p = s + n;
        } else {
            text[o++] = *p++;
        }
    }
    text[o] = 0;

    /* 3DS: free centred texts (not button labels, not credits) longer than the screen are wrapped
       on spaces: 32 letters of 10 px on the bottom screen, 40 on the top one; one line per tile */
    if (centered && credits == 0 && (owner == 0 || owner == -1)) {
        int maxw = MF_uiscreen_top() ? 40 : 32, vis = 0;
        for (const char *p = text; *p; p++) {
            if (*p == '$' && p[1] && p[2] == ',' && p[3]) { p += 3; continue; }
            vis++;
        }
        if (vis > maxw) {
            const char *p = text;
            int line = 0;
            while (*p) {
                const char *q = p, *cut = NULL;
                int n = 0;
                while (*q && n < maxw) {
                    if (*q == '$' && q[1] && q[2] == ',' && q[3]) { q += 4; continue; }
                    if (*q == ' ') cut = q;
                    q++; n++;
                }
                if (!*q) cut = q;                             /* the rest fits */
                else if (*q == ' ') cut = q;
                else if (!cut) cut = q;                       /* one long word: hard cut */
                char chunk[512];
                snprintf(chunk, sizeof chunk, "%.*s", (int)(cut - p), p);
                writetext(chunk, owner, xoffset, yoffset + line * tilesize, type, true, layer_, true, colours_, 0);
                line++;
                p = cut;
                while (*p == ' ') p++;
            }
            return;
        }
    }

    int length = (int)strlen(text);
    int dollars = 0;
    for (int i = 0; i < length; i++) if (text[i] == '$') dollars++;
    double vislength = length - 4 * dollars;

    double letterw = 10;
    if (credits > 0 && credits != 2) letterw = 20;
    else if (credits == 2) letterw = 24;

    int layer = (owner == -1 || owner == 0) ? 3 : 2;
    if (layer_ >= 0) layer = layer_;

    int c1, c2;
    getuicolour("default", NULL, &c1, &c2);
    if (colours_) { c1 = colours_[0]; c2 = colours_[1]; }

    double x = 0, y = 0, finalx = 0, finaly = 0;
    int vi = 0, offset = 0;

    for (int i = 1; i <= length; i++) {
        int j = i + offset;
        if (j > length) break;
        char letter = text[j - 1];

        if (letter != '$') {
            x += letterw;
            vi++;
        } else {
            if (j < length)     c1 = text[j] - '0';       /* string.sub(cdata, 1, 1) */
            if (j + 2 <= length) c2 = text[j + 2] - '0';  /* string.sub(cdata, 3, 3) */
            offset += 3;
        }

        if (!centered) { finalx = x; finaly = y; }
        else finalx = (-(vislength * 0.5) + vi) * letterw;

        if (letter != ' ' && letter != '$') {
            char ls[2] = { letter, 0 };
            int tid = (credits == 0)
                ? MF_letter(ls, owner, type, xoffset + finalx - 4, yoffset + finaly, layer)
                : MF_creditsletter(ls, xoffset + finalx - 4, yoffset + finaly, layer, credits, vi);
            if (c1 != 0 || (c2 != 3 && tid != 0)) MF_setcolour(tid, c1, c2);
        }

        if (i + offset >= length) break;
    }
}

void erase(char *text) {
    size_t n = strlen(text);
    if (n > 0) text[n - 1] = 0;
}

/* ---------------- buttons and sliders ---------------- */
int createbutton(const char *func, double x, double y, int layer, double xscale, double yscale,
                 const char *text, const char *menuname, int c1_, int c2_, const char *id_,
                 bool disabled_, int selected) {
    int buttonid = MF_create("Editor_editorbutton");
    Unit *button = MF_getunit(buttonid);

    button->x = x;
    button->y = y;
    button->values[ONLINE] = 1;
    button->values[YORIGIN] = y;
    button->layer = layer;
    button->scaleX = xscale - 8.0 / tilesize;
    button->scaleY = yscale - 8.0 / tilesize;
    setstr(button, BUTTONFUNC, func);
    writetext(text, buttonid, 0, 0, menuname, true, -1, true, NULL, 0);

    int ec1, ec2;
    getuicolour("editorui", NULL, &ec1, &ec2);
    int c1 = c1_ >= 0 ? c1_ : ec1;
    int c2 = c2_ >= 0 ? c2_ : ec2;

    char colour[32];
    snprintf(colour, sizeof colour, "%d,%d", c1, c2);
    setstr(button, UI_CUSTOMCOLOUR, colour);

    button->values[BUTTON_SELECTED] = selected;
    if (selected == 1) getuicolour("toggle_on", NULL, &c1, &c2);
    MF_setcolour(buttonid, c1, c2);

    button->values[XPOS] = x;
    button->values[YPOS] = y;

    int disabled = disabled_ ? 1 : 0;
    const char *id = id_ ? id_ : "EditorButton";
    setstr(button, BUTTONID, id);
    button->values[BUTTON_DISABLED] = disabled;

    static const struct { const char *dir; int ox, oy; } bits[] = {
        {"ul", -1, -1}, {"u", 0, -1}, {"ur", 1, -1}, {"l", -1, 0}, {"r", 1, 0},
        {"dl", -1, 1}, {"d", 0, 1}, {"dr", 1, 1}, {"s", -1, 0},
    };
    for (size_t i = 0; i < sizeof bits / sizeof bits[0]; i++) {
        char cls[STRLEN];
        snprintf(cls, sizeof cls, "Editor_button_%s_edge", bits[i].dir);
        int bid = MF_specialcreate(cls);
        Unit *b = MF_getunit(bid);

        setstr(b, BUTTONFUNC, func);
        b->values[ONLINE] = buttonid;
        b->layer = layer;
        b->values[XPOS] = bits[i].ox;
        b->values[YPOS] = bits[i].oy;
        b->values[XVEL] = xscale;
        b->values[YVEL] = yscale;
        b->values[YORIGIN] = y;
        setstr(b, BUTTONID, id);
        b->values[BUTTON_DISABLED] = disabled;

        if (streq(bits[i].dir, "u") || streq(bits[i].dir, "d")) b->scaleX = xscale - 8.0 / tilesize;
        else if (streq(bits[i].dir, "l") || streq(bits[i].dir, "r")) b->scaleY = yscale - 8.0 / tilesize;
    }
    return buttonid;
}

void updatebuttontext(const char *func, const char *text, const char *menuname) {
    IntList buttons = {0};
    MF_getbutton(func, &buttons);
    for (int i = 0; i < buttons.count; i++) {
        MF_buttonletterclear(buttons.data[i]);
        writetext(text, buttons.data[i], 0, 0, menuname, true, -1, true, NULL, 0);
    }
    il_free(&buttons);
}

int gettoggle(int value, int *c1, int *c2) {
    if (value == 1) { getuicolour("toggle_on", NULL, c1, c2); return 1; }
    getuicolour("editorui", NULL, c1, c2);
    return 0;
}

void updatebuttoncolour(int unitid, int value) {
    int c1, c2;
    int s = gettoggle(value, &c1, &c2);
    MF_getunit(unitid)->values[BUTTON_SELECTED] = s;
    MF_setcolour(unitid, c1, c2);
}

void slider(const char *func, double x, double y, double width, const int colour[2], const int colour2[2],
            const char *id, double minimum, double maximum, double current) {
    int barid = MF_create("Editor_slider");
    int knobid = MF_create("Editor_sliderknob");
    Unit *bar = MF_getunit(barid), *knob = MF_getunit(knobid);

    MF_setcolour(barid, colour[0], colour[1]);
    MF_setcolour(knobid, colour2[0], colour2[1]);

    bar->scaleX = width;
    bar->x = x;
    bar->y = y;
    bar->layer = 2;
    bar->values[ONLINE] = 1;
    bar->values[YORIGIN] = y;
    setstr(bar, BUTTONFUNC, func);
    setstr(bar, BUTTONID, id);
    bar->values[SLIDER_MIN] = minimum;
    bar->values[SLIDER_CURR] = current;
    bar->values[SLIDER_MAX] = maximum;

    knob->layer = 2;
    knob->values[ONLINE] = 1;
    knob->values[YORIGIN] = y;
    knob->values[SLIDERKNOB_OWNER] = barid;
    setstr(knob, BUTTONFUNC, func);
    setstr(knob, BUTTONID, id);

    char c[32];
    snprintf(c, sizeof c, "%d,%d", colour[0], colour[1]);
    setstr(bar, UI_CUSTOMCOLOUR, c);
    snprintf(c, sizeof c, "%d,%d", colour2[0], colour2[1]);
    setstr(knob, UI_CUSTOMCOLOUR, c);
}

void displaylevelname(const char *name_, const char *level, int layer, const char *group,
                      bool hasxy, double x_, double y_, bool absolute) {
    double xoffset = hasxy ? x_ : tilesize * 0.5;
    double yoffset = hasxy ? y_ : tilesize * 0.5;
    char name[USTRLEN];
    snprintf(name, sizeof name, "%s", name_);

    if (layer < 0) layer = 2;
    if (!group) group = "editorname";

    if (streq(generaldata->strings[WORLD], "baba") && !streq(generaldata->strings[LANG], "en")) {
        const char *l = MF_read("lang", "texts", level);
        if (l[0]) snprintf(name, sizeof name, "%s", l);
    }

    MF_letterclear(group, -1);
    writetext(name, -1, xoffset, yoffset, group, hasxy, layer, absolute, NULL, 0);
}

/* ---------------- menu stack ---------------- */
static void set_inmenu(const MenuFuncs *f) {
    generaldata2->values[INMENU] = (f && f->structure) ? 1 : 0;
}

void submenu(const char *menuitem) {
    char currmenu[USTRLEN];
    snprintf(currmenu, sizeof currmenu, "%s", menu_top());

    menu_push_front(menuitem);
    MF_letterhide(currmenu, 0);
    setstr(editor, MENU, menu_top());

    const MenuFuncs *f = menufuncs_get(currmenu);
    if (f) {
        if (f->button) MF_visible(f->button, 0);
        if (f->submenu_leave) f->submenu_leave(currmenu, menuitem, f->button);
    }

    generaldata2->values[INMENU] = 0;
    f = menufuncs_get(menuitem);
    if (f && f->enter) f->enter(currmenu, menuitem, f->button);
    if (f && f->structure) set_inmenu(f);

    editor->values[SCROLLAMOUNT] = 0;
}

void changemenu(const char *menuitem_) {
    char menuitem[USTRLEN], currmenu[USTRLEN];
    snprintf(menuitem, sizeof menuitem, "%s", menuitem_);
    snprintf(currmenu, sizeof currmenu, "%s", menu_top());

    MF_letterclear(currmenu, 0);
    if (menu.count == 0) sl_push(&menu, menuitem);
    else { free(menu.data[0]); menu.data[0] = xstrdup(menuitem); }
    setstr(editor, MENU, menu_top());

    const MenuFuncs *f = menufuncs_get(currmenu);
    if (f) {
        if (f->button) MF_delete(f->button);
        if (f->leave) f->leave(menu.count > 1 ? menu.data[1] : NULL, currmenu, f->button);
    }

    generaldata2->values[INMENU] = 0;
    f = menufuncs_get(menuitem);
    if (f && f->enter) f->enter(currmenu, menuitem, f->button);
    if (f && f->structure) set_inmenu(f);

    editor->values[SCROLLAMOUNT] = 0;
}

void closemenu(void) {
    char deleted_[USTRLEN];
    snprintf(deleted_, sizeof deleted_, "%s", menu_top());

    MF_letterclear(deleted_, -1);
    menu_pop_front();
    const char *currmenu = menu_top();
    MF_letterhide(currmenu, 1);
    setstr(editor, MENU, currmenu);

    const MenuFuncs *f = menufuncs_get(deleted_);
    if (f) {
        if (f->button) MF_delete(f->button);
        if (f->leave) f->leave(currmenu, deleted_, f->button);
    }

    generaldata2->values[INMENU] = 0;
    f = menufuncs_get(currmenu);
    if (f) {
        if (f->button) MF_visible(f->button, 1);
        if (f->submenu_return) f->submenu_return(deleted_, currmenu, f->button);
        if (f->structure) set_inmenu(f);
    }

    editor->values[SCROLLAMOUNT] = 0;
}

void scrollarea(const IntList *list) {
    double miny = 0, maxy = 0;
    if (list->count == 0) MF_print("No list");

    for (int i = 0; i < list->count; i++) {
        double top, bottom;
        MF_unitbounds(list->data[i], &top, &bottom);
        if (top < miny || miny == 0) miny = top;
        if (bottom > maxy || maxy == 0) maxy = bottom;
    }
    editor->values[SCROLLAREA] = maxy - miny;
}

void makeselection(const StrList *options, int choice) {
    for (int i = 0; i < options->count; i++) {
        IntList buttons = {0};
        MF_getbutton(options->data[i], &buttons);
        int selected = (i + 1 == choice) ? 1 : 0;
        int c1, c2;
        gettoggle(selected, &c1, &c2);

        for (int a = 0; a < buttons.count; a++) {
            Unit *u = MF_getunit(buttons.data[a]);
            u->values[BUTTON_SELECTED] = selected;
            if (u->visible) MF_setcolour(buttons.data[a], c1, c2);
        }
        il_free(&buttons);
    }
}

void creditstext(const char *text_, int id) {
    char text[USTRLEN * 2];
    snprintf(text, sizeof text, "%s", text_);
    for (char *p = text; *p; p++) *p = (char)tolower((unsigned char)*p);
    writetext(text, 0, screenw * 0.5, screenh + tilesize * 2 + id * 48, "credits", true, 3, true, NULL, 1);
}

void clearletters(const char *group) { MF_letterclear(group, -1); }

/* ---------------- controls ---------------- */
int createcontrolicon(const char *name, bool gamepad, double x, double y, const char *iid, int update_, int layer_) {
    bool create = update_ == 0;
    int iconid = create ? MF_specialcreate("ControlIcon") : update_;
    Unit *icon = MF_getunit(iconid);

    if (create) { icon->x = x; icon->y = y; }

    const char *group = gamepad ? "gamepad" : "keyboard";
    const char *bindgroup = (gamepad && MF_profilefound_ex(NULL, 0) == 1) ? "named" : "raw";

    char buttonstring[USTRLEN];
    snprintf(buttonstring, sizeof buttonstring, "%s", MF_read("settings", group, name));
    bool hasbutton = buttonstring[0] != 0;

    int buttonid = -1;
    char buttonname[USTRLEN] = "";
    int anim = 5, dir = 31, frame = 0;

    if (hasbutton && gamepad && buttonstring[0] != 'a' && !streq(buttonstring, "dpad")) {
        char *end;
        long v = strtol(buttonstring, &end, 10);
        buttonid = (*end == 0) ? (int)v : -1;   /* Lua: tonumber() could yield nil here */
    }
    if (gamepad) anim = 0;

    if (gamepad && hasbutton) {
        if (!streq(buttonstring, "dpad")) {
            if (streq(bindgroup, "named")) {
                if (buttonid <= -1) {
                    char tmp[USTRLEN];
                    snprintf(tmp, sizeof tmp, "%s+", buttonstring);
                    buttonid = MF_gamepadbuttonid(tmp);
                }
                const char *bindname = MF_gamepadprofilename(buttonid);
                const BindEntry *b = bind_get("named", bindname);
                snprintf(buttonname, sizeof buttonname, "%s", bindname);
                anim = b ? b->anim : 2;
                dir = b ? b->dir : 31;
            } else {
                const BindEntry *b = NULL;
                const char *found = NULL;
                if (buttonid > -1) found = bind_find_by_id("raw", buttonid + 1, &b);
                else if ((b = bind_get("raw", buttonstring)) != NULL) found = buttonstring;
                if (found && b) {
                    snprintf(buttonname, sizeof buttonname, "%s", found);
                    anim = b->anim;
                    dir = b->dir;
                }
            }
        } else {
            snprintf(buttonname, sizeof buttonname, "%s", buttonstring);
            anim = 2;
            dir = 13;
        }
    } else if (!gamepad && hasbutton) {
        int kid = atoi(buttonstring);
        const char *keystr = (kid != 8) ? MF_keyid(kid) : "backspace";
        int idx = keyboard_bind_find(keystr);
        if (idx > 0) {
            snprintf(buttonname, sizeof buttonname, "%d", idx);
            frame = idx;
        }
    }

    icon->animSet = anim;
    icon->direction = dir;
    setstr(icon, BUTTONFUNC, buttonname);
    setstr(icon, BUTTONID, iid);
    setstr(icon, BUTTONNAME, name);
    icon->values[NOTABSOLUTE] = 1;
    icon->layer = layer_ >= 0 ? layer_ : 2;
    if (!gamepad) icon->animFrame = frame;

    return iconid;
}

void updatecontrolicons(bool gamepad) {
    IntList all = {0};
    MF_getbuttongroup("KeyConfigButton", &all);
    for (int i = 0; i < all.count; i++) {
        Unit *u = MF_getunit(all.data[i]);
        if (!streq(u->className, "ControlIcon")) continue;
        char bname[USTRLEN], bid[USTRLEN];
        snprintf(bname, sizeof bname, "%s", u->strings[BUTTONNAME]);
        snprintf(bid, sizeof bid, "%s", u->strings[BUTTONID]);
        createcontrolicon(bname, gamepad, 0, 0, bid, u->fixed, -1);
    }
    il_free(&all);
}

static const char *CONTROLNAMES_KB[] = {
    "right","up","left","down","right2","up2","left2","down2","idle","undo","restart","confirm",
    "pause","idle2","undo2","restart2","confirm2" };
static const char *CONTROLNAMES_PAD[] = {
    "move","move2","idle","undo","restart","confirm","pause","idle2","undo2","restart2","confirm2" };

const char *getcontrolname(int type, int id) {
    if (type == 0 && id >= 0 && id < (int)(sizeof CONTROLNAMES_KB / sizeof *CONTROLNAMES_KB)) return CONTROLNAMES_KB[id];
    if (type == 1 && id >= 0 && id < (int)(sizeof CONTROLNAMES_PAD / sizeof *CONTROLNAMES_PAD)) return CONTROLNAMES_PAD[id];
    return NULL;
}

void getcontrolid(const char *type, const char *id, int *group, int *result) {
    bool pad = streq(type, "gamepad");
    const char **names = pad ? CONTROLNAMES_PAD : CONTROLNAMES_KB;
    int n = pad ? (int)(sizeof CONTROLNAMES_PAD / sizeof *CONTROLNAMES_PAD)
                : (int)(sizeof CONTROLNAMES_KB / sizeof *CONTROLNAMES_KB);
    *group = pad ? 1 : 0;
    *result = -2;   /* Lua: -1 - 1 when not found */
    for (int i = 0; i < n; i++) if (streq(names[i], id)) *result = i;
}

int geticon(int mode, const char *rawname_, const char *name_, char *outname, size_t n) {
    char rawname[USTRLEN], name[USTRLEN];
    snprintf(rawname, sizeof rawname, "%s", rawname_);
    snprintf(name, sizeof name, "%s", name_ ? name_ : "");

    if (rawname_[0] == 'a' && strlen(rawname_) == 3) {
        snprintf(rawname, sizeof rawname, "%.2s", rawname_);
        char tmp[USTRLEN];
        snprintf(tmp, sizeof tmp, "%s+", rawname);
        snprintf(name, sizeof name, "%s", MF_getprofileID(tmp));
    }

    const BindEntry *b = NULL;
    if (mode == 0) b = bind_get("raw", rawname);
    else if (mode == 1) { b = bind_get("named", name); if (!b) b = bind_get("raw", rawname); }

    snprintf(outname, n, "%s", name);
    return b ? b->id : -1;
}

void undotooltip(int state) {
    if (state == 1) {
        double y = tilesize * 0.8;
        bool gamepad = MF_profilefound();
        static const struct { const char *ctrl, *sprite; double xoff; int frame; } parts[2] = {
            { "undo", "button_undo_0", -3.0, 0 },
            { "restart", "button_restart_0", 1.5, 1 },
        };

        for (int k = 0; k < 2; k++) {
            double x = screenw * 0.5 + tilesize * parts[k].xoff;
            createcontrolicon(parts[k].ctrl, gamepad, x, y, "UndoTooltip", 0, -1);
            /* 3DS: the tooltip is drawn on the bottom screen (render3ds.c), the particles live in
               the level on the top one: the "glow" around the buttons is not created */

            int uid = MF_specialcreate("customsprite");
            Unit *u = MF_getunit(uid);

            u->values[ONLINE] = 1;
            u->values[XPOS] = x + tilesize * 1.6;
            u->values[YPOS] = y;
            setstr(u, OBJECTID, "UndoTooltip");
            u->layer = 2;
            u->direction = parts[k].frame;
            MF_loadsprite(uid, parts[k].sprite, parts[k].frame, false);
        }
    } else {
        IntList tips = {0};
        MF_findspecial("UndoTooltip", &tips);
        for (int i = 0; i < tips.count; i++) {
            MF_cleanspecialremove(tips.data[i]);   /* 3DS: no "glow" (see above) */
        }
        il_free(&tips);
    }
}

const char *menu_position(const char *menuname, int x, int y, const char *build,
                          int *xdim, int *ydim, int *ox, int *oy) {
    const MenuFuncs *f = menufuncs_get(menuname);
    *xdim = *ydim = *ox = *oy = 0;
    if (!f || !f->structure || f->nstructure == 0) return "";

    const MenuLayout *structure = &f->structure[0];
    for (int i = 0; i < f->nstructure; i++)
        if (f->structure[i].build && streq(f->structure[i].build, build)) structure = &f->structure[i];

    if (y < 0 || y >= structure->nrows) {
        babalog("Row %d doesn't exist in menu %s", y, menuname);
        return "";
    }

    const MenuRow *row = &structure->rows[y];
    *xdim = row->ncells;
    *ydim = structure->nrows;

    if (x < 0 || x >= row->ncells) {
        babalog("column %d doesn't exist on row %d in menu %s", x, y, menuname);
        return "";
    }

    *ox = row->cells[x].ox;
    *oy = row->cells[x].oy;
    return row->cells[x].name;
}

void introlangtext(void) {
    char text1[USTRLEN], text2[USTRLEN];
    langtext("intro_mp2", text1, sizeof text1);
    langtext("intro_mmf2", text2, sizeof text2);

    double x = screenw * 0.5, y = screenh * 0.5;
    writetext(text1, 0, x, y + tilesize * 3.2, "IntroText", true, 1, true, NULL, 0);
    writetext(text2, 0, x, y * 2 - tilesize * 0.8, "IntroText", true, 1, true, NULL, 0);
}