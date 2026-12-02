#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "baba.h"

static void setstr(Unit *u, int idx, const char *s) { snprintf(u->strings[idx], USTRLEN, "%s", s ? s : ""); }

void loadtileset(void) {
    SMIter it = sm_iter(&tileslist);
    const char *cls;
    void *val;

    while (sm_next(&it, &cls, &val)) {
        TileData *tile = val;
        int x = tile->tile[0], y = tile->tile[1];
        int vx = tile->grid[0], vy = tile->grid[1];   /* edge has no grid: grid == tile == {0,0} */
        const ColourPair *colour = tile->active.set ? &tile->active : &tile->colour;

        int unitid = MF_create(cls);
        int backid = MF_create("Editor_background");
        Unit *unit = MF_getunit(unitid);
        Unit *back = MF_getunit(backid);

        back->flags[NOSCROLL] = true;
        unit->values[XPOS] = vx;
        unit->values[YPOS] = vy;
        unit->values[GRID_X] = x;
        unit->values[GRID_Y] = y;

        getmetadata(unit);

        unit->x = vx * tilesize + tilesize * 0.5;
        unit->y = -tilesize;

        char tileid[32];
        snprintf(tileid, sizeof tileid, "%d,%d", x, y);
        setstr(unit, GRID_TILE, tileid);

        unit->values[ONLINE] = 2;
        unit->visible = false;
        unit->layer = 2;
        MF_setcolour(unitid, colour->c1, colour->c2);
    }
}

void editor_setunitmap(void) {
    unitmap_init();
    units.count = 0;
}

void placetile(const char *name_, int x, int y, int z, int dir_, bool loading) {
    int id = x + y * roomsizex;
    const char *name = "error";
    int special = 0;
    double tm = spritedata->values[TILEMULT];

    if (sm_get(&tileslist, name_) && !streq(name_, "level")) name = name_;
    else if (streq(name_, "level"))         { name = name_; special = 1; }
    else if (streq(name_, "path"))          { name = name_; special = 2; }
    else if (streq(name_, "specialobject")) { name = name_; special = 3; }
    else babalog("Error! Couldn't find object called %s", name_);

    int dir = dir_ >= 0 ? dir_ : 3;
    TileData *tile = sm_get(&tileslist, name);
    int unitid = MF_create(name);
    Unit *unit = MF_getunit(unitid);

    unit->values[XPOS] = x;
    unit->values[YPOS] = y;
    unit->values[LAYER] = z;
    if (special == 0) unit->values[DIR] = dir;

    unit->x = Xoffset + x * tilesize * tm + tilesize * 0.5 * tm;
    unit->y = Yoffset + y * tilesize * tm + tilesize * 0.5 * tm;
    unit->direction = VI(unit, DIR) * 8;
    unit->scaleX = 0.5 * spritedata->values[SPRITEMULT] * tm;
    unit->scaleY = 0.5 * spritedata->values[SPRITEMULT] * tm;
    unit->values[ONLINE] = 3;

    IntList *cell = tile_at(id);
    if (cell) il_push(cell, unitid);
    PUSH(&units, unit);

    getmetadata(unit);
    if (sm_get(&changes, name)) dochanges(unitid);

    uth_add(id, unit->strings[UNITNAME], 1);
    dynamic(unitid, NULL, 0);

    if (special == 0 && tile) {
        updateunitcolour(unitid, true);
        if (!loading) {
            MF_layerset(z, x, y, tile->tile[0], tile->tile[1]);
            MF_sublayer(0, x, y, VI(editor, EDITORDIR));
        }
    }

    if (special == 1) {
        int c1, c2;
        char col[32];
        editor->values[EDITTARGET] = unitid;
        setstr(unit, U_LEVELFILE, generaldata->strings[LEVELFILE]);
        setstr(unit, U_LEVELNAME, generaldata->strings[LEVELNAME]);
        getuicolour("level", NULL, &c1, &c2);
        MF_setcolour(unitid, c1, c2);
        snprintf(col, sizeof col, "%d,%d", c1, c2);
        setstr(unit, COLOUR, col);
        submenu("addlevel");
    } else if (special == 2) {
        int c1, c2;
        getuicolour("path", NULL, &c1, &c2);
        MF_setcolour(unitid, c1, c2);
        unit->values[PATH_STYLE] = editor->values[PATHSTYLE];
        unit->values[PATH_GATE] = editor->values[PATHGATE];
        unit->values[PATH_REQUIREMENT] = editor->values[PATHREQUIREMENT];
        setstr(unit, PATHOBJECT, editor->strings[PATHOBJECT]);
    }
}

void copytile(int data, int unitid) {
    Unit *unit = MF_getunit(unitid);
    Unit *dunit = MF_getunit(data);
    TileData *td = sm_get(&tileslist, unit->className);
    if (!td) return;

    dunit->values[XPOS] = td->grid[0];
    dunit->values[YPOS] = td->grid[1];
    setstr(dunit, NAME, unit->className);
    dunit->values[ACTUALX] = td->tile[0];
    dunit->values[ACTUALY] = td->tile[1];
}

void removetile(int unitid, int x, int y) {
    int id = x + y * roomsizex;
    Unit *unit = MF_getunit(unitid);

    IntList *cell = tile_at(id);
    if (cell) il_remove_value(cell, unitid);
    uth_add(id, unit->strings[UNITNAME], -1);

    for (int i = 0; i < units.count; i++)
        if (units.items[i]->fixed == unitid) {
            memmove(&units.items[i], &units.items[i + 1], (size_t)(units.count - i - 1) * sizeof(Unit *));
            units.count--;
            break;
        }

    MF_cleanremove(unitid);
    dynamicat(x, y);

    if (x >= 0 && y >= 0 && x < roomsizex && y < roomsizey)
        MF_layerunset(VI(editor, LAYER), x, y);
}

void changetile(const char *name, int x, int y, int z, int dir, int unitid) {
    Unit *old = MF_getunit(unitid);
    if (streq(old->strings[UNITNAME], "level") && streq(name, "level")) {
        editor->values[EDITTARGET] = unitid;
        submenu("addlevel");
        MF_leveldata(unitid);
    } else {
        removetile(unitid, x, y);
        placetile(name, x, y, z, dir, false);
    }
}

/* shared layout for the editor's grid lists */
static void grid_place(Unit *unit, int unitid, int id, int rsize, double tsize, double x0, double y0, double scale) {
    int x = id % rsize, y = id / rsize;
    unit->x = x0 + x * tsize;
    unit->y = y0 + y * tsize;
    unit->values[YORIGIN] = unit->y;
    unit->values[XPOS] = x;
    unit->values[YPOS] = y;
    unit->values[TYPE] = id;
    unit->scaleX = scale;
    unit->scaleY = scale;
    MF_setcolour(unitid, 1, 1);
}

void buttonposition(int unitid, int id) {
    double tsize = tilesize * 1.5;
    int rsize = (int)floor(roomsizex * tilesize / tsize);
    grid_place(MF_getunit(unitid), unitid, id, rsize, tsize,
               Xoffset + tilesize, Yoffset + tilesize * 3 + tilesize, 1.5);
}

void writename(const char *name) {
    MF_letterclear("nametext", -1);
    writetext(name, 0, screenw * 0.5, tilesize * 2.5, "nametext", true, -1, true, NULL, 0);
}

void levelname(const char *name) {
    writetext(name, -1, screenw * 0.5, tilesize * 1.5, "leveltext", true, -1, true, NULL, 0);
}

void createlist(int id, const char *name, const char *folder, const char *menuname, const char *buttontype) {
    char lower[USTRLEN];
    snprintf(lower, sizeof lower, "%s", name);
    for (char *p = lower; *p; p++) *p = (char)tolower((unsigned char)*p);
    createbutton(folder, screenw * 0.5, tilesize * 5.5 + tilesize * id, 2, 16, 1, lower, menuname, 3, 2, buttontype, false, 0);
}

void levellist(int unitid, int id) {
    double multiplier = 4, tsize = tilesize * multiplier;
    double rsize_ = floor(screenw / tilesize) * tilesize;
    int rsize = (int)floor(rsize_ / tsize);
    grid_place(MF_getunit(unitid), unitid, id, rsize, tsize,
               rsize_ * 0.5 - rsize * 0.5 * tsize + tsize * 0.5, tilesize * 6 + tilesize, multiplier / 4);
}

void spritelist(int unitid, int id) {
    double multiplier = 2, tsize = tilesize * multiplier;
    int rsize = (int)floor(roomsizex * tilesize / tsize);
    grid_place(MF_getunit(unitid), unitid, id, rsize, tsize,
               Xoffset + tilesize * multiplier * 0.5, Yoffset + tilesize * 2 + tilesize, multiplier / 2);
}

void iconlist(int unitid, int id) {
    double multiplier = 2, tsize = tilesize * multiplier;
    int rsize = (int)floor(roomsizex * tilesize / tsize);
    Unit *unit = MF_getunit(unitid);

    grid_place(unit, unitid, id, rsize, tsize,
               Xoffset + tilesize * multiplier * 0.5, Yoffset + tilesize * 2 + tilesize, multiplier / 2);
    setstr(unit, UNITTYPE, "IconButton");

    int symbolid = MF_specialcreate("Editor_levelnum");
    Unit *symbol = MF_getunit(symbolid);
    symbol->x = unit->x;
    symbol->y = unit->y;
    symbol->layer = 3;
    symbol->values[ONLINE] = -1 - id;
    symbol->values[LEVELNUMBER] = id;
    symbol->values[LEVELSTYLE] = -1;
    symbol->flags[SPECIAL] = true;
}

void editordelete(int id) {
    delunit(id);
    MF_cleanremove(id);
}

void editor_moveall(int dir) {
    int ox = ndirs[dir][0], oy = ndirs[dir][1];

    for (int i = 0; i < units.count; i++) {
        Unit *u = units.items[i];
        int oldx = VI(u, XPOS), oldy = VI(u, YPOS);
        int newx = oldx + ox, newy = oldy + oy;

        if (newx <= 0) newx = roomsizex - 2;
        else if (newx >= roomsizex - 1) newx = 1;
        if (newy <= 0) newy = roomsizey - 2;
        else if (newy >= roomsizey - 1) newy = 1;

        u->values[XPOS] = newx;
        u->values[YPOS] = newy;
        u->x = Xoffset + newx * tilesize + tilesize * 0.5;
        u->y = Yoffset + newy * tilesize + tilesize * 0.5;

        updateunitmap(u->fixed, oldx, oldy, newx, newy, u->strings[UNITNAME]);
    }

    for (int z = 0; z <= 2; z++)
        for (int i = 1; i <= roomsizex - 2; i++)
            for (int j = 1; j <= roomsizey - 2; j++) {
                MF_layerunset(z, i, j);
                MF_setsublayer(0, i, j, z, 3);

                IntList *cell = tile_at(i + j * roomsizex);
                if (!cell) continue;
                for (int a = 0; a < cell->count; a++) {
                    Unit *u = MF_getunit(cell->data[a]);
                    if (VI(u, LAYER) != z || streq(u->className, "level") ||
                        streq(u->className, "path") || streq(u->className, "specialobject"))
                        continue;
                    TileData *td = sm_get(&tileslist, u->className);
                    if (!td) continue;
                    MF_layerset(z, i, j, td->tile[0], td->tile[1]);
                    MF_setsublayer(0, i, j, z, VI(u, DIR));
                }
            }
}

void editor_objectselectionhack(int choice, const char *id) {
    if (streq(id, "a")) {
        int aselect = choice;
        if (choice == 4) aselect = 1;
        else if (choice == 3) aselect = 2;
        else if (choice == 2) aselect = 3;
        else if (choice == 1) aselect = 4;

        StrList opts = {0};
        static const char *a[] = { "a1", "a2", "a3", "a4", "a5", "a6" };
        for (int i = 0; i < 6; i++) sl_push(&opts, a[i]);
        makeselection(&opts, aselect + 2);
        sl_free(&opts);
    } else if (streq(id, "w")) {
        StrList opts = {0};
        sl_push(&opts, "w1"); sl_push(&opts, "w2"); sl_push(&opts, "w3");
        makeselection(&opts, choice + 1);
        sl_free(&opts);
    }
}

/* ======================= tools.lua: writerules ======================= */
/* text of one rule as writerules() writes it: target, conditions with parameters ("on rock &
   tree"), prefix conditions in front ("lonely baba"), verb and effect. Also used by the 3DS
   rules panel (render3ds.c). */
void rule_text(const Rule *r, char *out, size_t n) {
    char text[USTRLEN * 2], tmp[USTRLEN * 2];
    snprintf(text, sizeof text, "%s ", r->base.target);

    for (int a = 0; a < r->conds.count; a++) {
        const Cond *c = &r->conds.items[a];
        if (c->params.count > 0) {
            size_t L = strlen(text);
            L += (size_t)snprintf(text + L, sizeof text - L, "%s ", c->name);
            for (int p = 0; p < c->params.count && L < sizeof text; p++) {
                L += (size_t)snprintf(text + L, sizeof text - L, "%s ", c->params.data[p]);
                if (c->params.count > 1 && p != c->params.count - 1 && L < sizeof text)
                    L += (size_t)snprintf(text + L, sizeof text - L, "& ");
            }
            if (a < r->conds.count - 1 && L < sizeof text) snprintf(text + L, sizeof text - L, "& ");
        } else {
            snprintf(tmp, sizeof tmp, "%s %s", c->name, text);   /* prefix condition, e.g. LONELY */
            snprintf(text, sizeof text, "%s", tmp);
        }
    }

    size_t L = strlen(text);
    snprintf(text + L, sizeof text - L, "%s %s", r->base.verb, r->base.effect);
    snprintf(out, n, "%s", text);
}

void writerules(const char *parent, const char *name, double basex, double basey) {
    (void)parent;
    const int linelimit = 12;
    int n = visualfeatures.count;

    if (n > 0) {
        char t[STRLEN + 2];
        langtext("rules", t, STRLEN);
        strcat(t, ":");
        writetext(t, 0, basex, basey, name, true, 2, true, NULL, 0);
    }

    MatchList texthide = {0};
    bool hidden = findfeature("text", "is", "hide", &texthide);
    ml_free(&texthide);
    if (hidden || n == 0) return;   /* n == 0: Lua would divide by zero below */

    int columns = (n - 1) / linelimit + 1;
    double columnwidth = fmin(screenw - tilesize * 2, columns * tilesize * 10) / columns;

    for (int i = 1; i <= n; i++) {
        Rule *r = visualfeatures.items[i - 1];
        double currcolumn = (i - 1) / linelimit - columns * 0.5;
        double x = basex + columnwidth * currcolumn + columnwidth * 0.5;
        double y = basey + (((i - 1) % linelimit) + 1) * tilesize * 0.8;

        char text[USTRLEN * 2];
        rule_text(r, text, sizeof text);
        writetext(text, 0, x, y, name, true, 2, true, NULL, 0);
    }
}