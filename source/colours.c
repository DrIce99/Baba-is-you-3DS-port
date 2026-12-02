#include <stdio.h>
#include <stdlib.h>
#include "baba.h"

static const ColourPair *tile_colour(const TileData *t, const char *which) {
    if (!t || !which) return NULL;
    if (streq(which, "colour")) return t->colour.set ? &t->colour : NULL;
    if (streq(which, "active")) return t->active.set ? &t->active : NULL;
    return NULL;
}

static const ColourPair *obj_colour(const ObjectColour *c, const char *which) {
    if (!c || !which) return NULL;
    if (streq(which, "colour")) return c->colour.set ? &c->colour : NULL;
    if (streq(which, "active")) return c->active.set ? &c->active : NULL;
    return NULL;
}

void setcolour(int unitid, const char *value_) {
    Unit *unit = MF_getunit(unitid);
    const char *name = unit->className;
    int dir = VI(unit, DIR);
    TileData *unitinfo = sm_get(&tileslist, name);
    int cc1 = -1, cc2 = -1;

    if (streq(name, "level") || streq(name, "path")) return;

    ObjectColour *c = sm_get(&objectcolours, name);
    if (c) {
        const ColourPair *cc = value_ ? obj_colour(c, value_) : NULL;
        if (!cc) cc = obj_colour(c, "colour");
        if (cc) { cc1 = cc->c1; cc2 = cc->c2; }
        if (dir >= 0 && dir < 4 && c->dir[dir].set) { cc1 = c->dir[dir].c1; cc2 = c->dir[dir].c2; }
    }

    if (cc1 == -1 || cc2 == -1) {
        const ColourPair *col = tile_colour(unitinfo, value_ ? value_ : "colour");
        if (!col) MF_defaultcolour(unitid);
        else MF_setcolour(unitid, col->c1, col->c2);
    } else {
        MF_setcolour(unitid, cc1, cc2);
    }
}

void getuicolour(const char *which, const char *subwhich, int *c1, int *c2) {
    char key[2 * STRLEN];
    if (!subwhich || !subwhich[0]) snprintf(key, sizeof key, "%s", which);
    else snprintf(key, sizeof key, "%s.%s", which, subwhich);

    const ColourPair *b = sm_get(&uicolours, key);
    if (!b) b = sm_get(&uicolours, "default");
    *c1 = b ? b->c1 : 0;
    *c2 = b ? b->c2 : 3;
}

void getcolour(int unitid, const char *value_, int *c1, int *c2) {
    Unit *unit = MF_getunit(unitid);
    TileData *unitinfo = sm_get(&tileslist, unit->className);
    const char *value = value_ ? value_ : "colour";

    ObjectColour *c = sm_get(&objectcolours, unit->className);
    if (c) {
        const ColourPair *cc = value_ ? obj_colour(c, value_) : NULL;
        if (!cc) cc = obj_colour(c, "colour");
        if (cc) { *c1 = cc->c1; *c2 = cc->c2; return; }
        /* Lua's c[dir] branch read an undefined global 'dir' and never matched; omitted */
    }

    const ColourPair *col = tile_colour(unitinfo, value);
    if (!col) col = tile_colour(unitinfo, "colour");
    if (col) { *c1 = col->c1; *c2 = col->c2; return; }

    getuicolour("default", NULL, c1, c2);
}

void updateunitcolour(int unitid, bool edit) {
    Unit *unit = MF_getunit(unitid);
    if (streq(unit->strings[UNITNAME], "level")) return;

    if (!streq(unit->strings[UNITTYPE], "text")) setcolour(unitid, NULL);
    else setcolour(unitid, edit ? "active" : NULL);
}

void updatecolours(bool edit) {
    MF_setbackcolour();
    for (int i = 0; i < units.count; i++) updateunitcolour(units.items[i]->fixed, edit);
    updatecode = 1;
    code();
}

void addobjectcolour(const char *name, const char *which, int c1, int c2) {
    ObjectColour *oc = sm_get(&objectcolours, name);
    if (!oc) { oc = calloc(1, sizeof *oc); sm_set(&objectcolours, name, oc); }

    ColourPair p = { c1, c2, true };
    if (streq(which, "colour")) oc->colour = p;
    else if (streq(which, "active")) oc->active = p;
    else if (which[0] >= '0' && which[0] <= '3' && which[1] == 0) oc->dir[which[0] - '0'] = p;
}

void getobjectcolour(int unitid, const char *which, int *c1, int *c2) {
    Unit *unit = MF_getunit(unitid);
    *c1 = -1; *c2 = -1;

    const ColourPair *p = obj_colour(sm_get(&objectcolours, unit->className), which);
    if (!p) p = tile_colour(sm_get(&tileslist, unit->className), which);
    if (p) { *c1 = p->c1; *c2 = p->c2; }
}

void updateallcolours(void) {
    for (int i = 0; i < units.count; i++) {
        Unit *u = units.items[i];
        updateunitcolour(u->fixed, true);
        TileData *data = sm_get(&tileslist, u->className);
        if (data) u->values[ZLAYER] = data->layer;
    }
}

void setthisuicolour(int unitid, const char *id, const char *id2) {
    int c1, c2;
    getuicolour(id, id2, &c1, &c2);
    MF_setcolour(unitid, c1, c2);
}

void setbackcolour(void) { MF_setbackcolour(); }