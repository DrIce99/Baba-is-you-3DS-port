#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "baba.h"

/* ---- globals (syntax.lua: init / clearunits) ---- */
int roomsizex, roomsizey, tilesize;
double Xoffset, Yoffset;
Unit *generaldata, *generaldata2, *spritedata, *editor;
UnitList units;
IntList codeunits, tiledunits, animunits, deleted;
IntList *unitmap;
TypeCountList *unittypeshere;
StrMap unitlists, objectlist, featureindex, conditions, effecthistory;
RuleList features;
WordUnitList wordunits;
int updatecode = 1;

/* From values.lua (not in the files provided); index = dir (0=right,1=up,2=left,3=down,4=none).
   Verify against your copy of values.lua. */
const int ndirs[5][2] = { {1, 0}, {0, -1}, {-1, 0}, {0, 1}, {0, 0} };

static int unitmap_size = 0;

void babalog(const char *fmt, ...) {
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    MF_print(buf);
}

/* ---- unit map storage ---- */
void unitmap_free(void) {
    for (int i = 0; i < unitmap_size; i++) {
        il_free(&unitmap[i]);
        free(unittypeshere[i].items);
    }
    free(unitmap); free(unittypeshere);
    unitmap = NULL; unittypeshere = NULL; unitmap_size = 0;
}

void unitmap_init(void) {
    unitmap_free();
    unitmap_size = roomsizex * roomsizey;
    unitmap = calloc((size_t)unitmap_size, sizeof(IntList));
    unittypeshere = calloc((size_t)unitmap_size, sizeof(TypeCountList));
}

/* Lua indexed unitmap[tileid] freely; out-of-range ids were simply nil. */
IntList *tile_at(int tileid) {
    if (!unitmap || tileid < 0 || tileid >= unitmap_size) return NULL;
    return &unitmap[tileid];
}

static TypeCount *uth_find(TypeCountList *l, const char *name) {
    for (int i = 0; i < l->count; i++)
        if (strcmp(l->items[i].name, name) == 0) return &l->items[i];
    return NULL;
}

int uth_get(int tileid, const char *name) {
    if (!unittypeshere || tileid < 0 || tileid >= unitmap_size) return 0;
    TypeCount *t = uth_find(&unittypeshere[tileid], name);
    return t ? t->count : 0;
}

void uth_add(int tileid, const char *name, int delta) {
    if (!unittypeshere || tileid < 0 || tileid >= unitmap_size) return;
    TypeCountList *l = &unittypeshere[tileid];
    TypeCount *t = uth_find(l, name);
    if (!t) {
        if (delta <= 0) return;
        if (l->count == l->cap) {
            l->cap = l->cap ? l->cap * 2 : 4;
            l->items = realloc(l->items, (size_t)l->cap * sizeof(TypeCount));
        }
        t = &l->items[l->count++];
        snprintf(t->name, STRLEN, "%s", name);
        t->count = 0;
    }
    t->count += delta;
    if (t->count <= 0) *t = l->items[--l->count];  /* uth[name] = nil */
}

/* ---- tools.lua ---- */
int rotate(int dir) {
    static const int rot[4] = { 2, 3, 0, 1 };
    return (dir >= 0 && dir < 4) ? rot[dir] : dir;
}

const char *getname(const Unit *u) {
    return streq(u->strings[UNITTYPE], "text") ? "text" : u->strings[UNITNAME];
}

bool stringintable(const char *s, const StrList *data) {
    return sl_contains(data, s);
}

void findall(const char *name, const CondList *conds, IntList *out) {
    const IntList *checklist = streq(name, "text") ? &codeunits : sm_get(&unitlists, name);
    if (!checklist) return;

    for (int i = 0; i < checklist->count; i++) {
        int id = checklist->data[i];
        Unit *u = MF_getunit(id);
        if (streq(getname(u), name) && testcond(conds, id, 0, 0))
            il_push(out, id);
    }
}

void delunit(int unitid) {
    Unit *unit = MF_getunit(unitid);
    const char *name = getname(unit);
    int x = VI(unit, XPOS), y = VI(unit, YPOS);
    bool istext = streq(unit->strings[UNITTYPE], "text");

    if (istext) updatecode = 1;

    IntList *unitlist = sm_get(&unitlists, name);
    if (unitlist) il_remove_value(unitlist, unitid);

    int tileid = x + y * roomsizex;
    IntList *tile = tile_at(tileid);
    if (tile) il_remove_value(tile, unitid);
    uth_add(tileid, unit->strings[UNITNAME], -1);

    if (istext) il_remove_value(&codeunits, unitid);
    if (VI(unit, TILING) > 1) il_remove_value(&animunits, unitid);
    if (VI(unit, TILING) == 1) il_remove_value(&tiledunits, unitid);

    if (wordunits.count > 0 && VI(unit, TYPE) == 0 && !istext) {
        for (int i = wordunits.count - 1; i >= 0; i--) {
            if (wordunits.items[i].unitid == unitid) {
                updatecode = 1;
                cl_free(&wordunits.items[i].conds);   /* WordUnit owns its conds */
                memmove(&wordunits.items[i], &wordunits.items[i + 1],
                        (size_t)(wordunits.count - i - 1) * sizeof(WordUnit));
                wordunits.count--;
            }
        }
    }

    for (int i = 0; i < units.count; i++) {
        if (units.items[i]->fixed == unitid) {
            memmove(&units.items[i], &units.items[i + 1],
                    (size_t)(units.count - i - 1) * sizeof(Unit *));
            units.count--;
            break;
        }
    }

    updatelist_mark_deleted(unitid);
}

void findtype(const char *name, const CondList *conds, int x, int y, int exclude, IntList *out) {
    IntList *tile = tile_at(x + y * roomsizex);
    if (!tile) return;

    for (int i = 0; i < tile->count; i++) {
        int v = tile->data[i];
        if (v == exclude) continue;
        Unit *u = MF_getunit(v);
        if (streq(u->strings[UNITNAME], name) ||
            (streq(u->strings[UNITTYPE], "text") && streq(name, "text"))) {
            if (testcond(conds, v, 0, 0)) il_push(out, v);
        }
    }
}

void findobstacle(int x, int y, IntList *out) {
    if (MF_maptile(x, y) != 255) il_push(out, -1);

    IntList *tile = tile_at(x + y * roomsizex);
    if (!tile) return;
    for (int i = 0; i < tile->count; i++) {
        Unit *u = MF_getunit(tile->data[i]);
        if (!u->flags[DEAD]) il_push(out, tile->data[i]);
        else babalog("Unitmap: found removed unit %s", u->strings[UNITNAME]);
    }
}

void findtext(int x, int y, IntList *out) {
    IntList *tile = tile_at(x + y * roomsizex);
    if (!tile) return;
    for (int i = 0; i < tile->count; i++)
        if (streq(MF_getunit(tile->data[i])->strings[UNITTYPE], "text"))
            il_push(out, tile->data[i]);
}

void findallhere(int x, int y, int exclude, bool paths, IntList *out) {
    IntList *tile = tile_at(x + y * roomsizex);
    if (tile)
        for (int i = 0; i < tile->count; i++)
            if (tile->data[i] != exclude) il_push(out, tile->data[i]);

    if (paths) MF_findpaths(x, y, out);
}

void findempty(IntList *out) {
    int n = roomsizex * roomsizey;
    bool *occupied = calloc((size_t)n, sizeof(bool));

    for (int i = 0; i < units.count; i++) {
        int id = VI(units.items[i], XPOS) + VI(units.items[i], YPOS) * roomsizex;
        if (id >= 0 && id < n) occupied[id] = true;
    }
    for (int i = 0; i < roomsizex; i++)
        for (int j = 0; j < roomsizey; j++) {
            int id = i + j * roomsizex;
            if (MF_maptile(i, j) == 255 && !occupied[id]) il_push(out, id);
        }
    free(occupied);
}

void addunitmap(int id, int x, int y, const char *name) {
    int tileid = x + y * roomsizex;
    IntList *tile = tile_at(tileid);
    if (!tile) return;
    if (!il_contains(tile, id)) {
        il_push(tile, id);
        uth_add(tileid, name, 1);
    }
}

void updateunitmap(int id, int oldx, int oldy, int x, int y, const char *name) {
    int oldtileid = oldx + oldy * roomsizex;
    IntList *oldtile = tile_at(oldtileid);
    if (oldtile) il_remove_value(oldtile, id);
    uth_add(oldtileid, name, -1);
    addunitmap(id, x, y, name);
}

int newid(void) {
    int result = VI(generaldata, CURRID);
    generaldata->values[CURRID] += 1;
    return result;
}

int getunitid(int id) {
    for (int i = 0; i < units.count; i++)
        if (VI(units.items[i], ID) == id) return units.items[i]->fixed;
    babalog("No valid unitid found for this ID: %d", id);
    return 0;
}

bool floating(int id1, int id2) {
    return MF_getunit(id1)->values[FLOAT] == MF_getunit(id2)->values[FLOAT];
}

bool issafe(int unitid, int x, int y) {
    const char *name = (unitid != 2) ? getname(MF_getunit(unitid)) : "empty";
    return hasfeature(name, "is", "safe", unitid, x, y);
}

bool issleep(int unitid) {
    Unit *u = MF_getunit(unitid);
    return hasfeature(getname(u), "is", "sleep", unitid, 0, 0);
}

const char *getmat(const char *m) {
    return sm_get(&objectlist, m) ? m : NULL;
}

void findunitat(const char *name, int x, int y, IntList *out) {
    IntList *tile = tile_at(x + y * roomsizex);
    if (!tile) return;
    for (int i = 0; i < tile->count; i++) {
        Unit *u = MF_getunit(tile->data[i]);
        if (name == NULL || streq(u->strings[UNITNAME], name)) il_push(out, tile->data[i]);
    }
}

void getemptytiles(IntList *out) {
    for (int i = 1; i <= roomsizex - 2; i++)
        for (int j = 1; j <= roomsizey - 2; j++) {
            int id = i + j * roomsizex;
            IntList *tile = tile_at(id);
            if (!tile || tile->count == 0) il_push(out, id);
        }
}

int mapcells(void) {
    int count = 0;
    for (int i = 0; i < unitmap_size; i++) if (unitmap[i].count > 0) count++;
    return count;
}

double checkeffecthistory(const char *id, const char **sound, bool *existed) {
    double mult = 1.0;
    double *h = sm_get(&effecthistory, id);
    if (sound) *sound = "";

    if (h) {
        if (existed) *existed = true;
        mult = 0.5;
        *h += 1.0;
        if (sound && fmod(*h, 1.0) > 0) *sound = "_short";
        if (*h > 5) mult = 0.2;
    } else {
        if (existed) *existed = false;
        h = malloc(sizeof *h);
        *h = 2.0;
        sm_set(&effecthistory, id, h);
    }
    return mult;
}

void updateeffecthistory(void) {
    StrList toremove = {0};
    SMIter it = sm_iter(&effecthistory);
    const char *key; void *val;

    while (sm_next(&it, &key, &val)) {
        double *h = val;
        if (*h > 1.5) *h = 1.5;
        else sl_push(&toremove, key);
    }
    for (int i = 0; i < toremove.count; i++) free(sm_remove(&effecthistory, toremove.data[i]));
    sl_free(&toremove);
}

void reseteffecthistory(void) {
    sm_clear(&effecthistory, free);
}

static const char *DIRIDS[SUR_COUNT] = { "r", "u", "l", "d", "dr", "ur", "ul", "dl", "o" };

void parsesurrounds(Surrounds *s) {
    memset(s, 0, sizeof *s);
    s->dir = 4;

    StrList tok = {0};
    MF_parsestring(generaldata2->strings[LEVELSURROUNDS], &tok);

    int stage = 0;
    for (int i = 0; i < tok.count; i++) {
        const char *v = tok.data[i];
        if (i == 0) { s->dir = atoi(v); continue; }
        if (stage < SUR_COUNT && streq(v, DIRIDS[stage])) stage++;
        else if (stage > 0) sl_push(&s->d[stage - 1], v);
    }
    sl_free(&tok);
}

void surrounds_free(Surrounds *s) {
    for (int i = 0; i < SUR_COUNT; i++) sl_free(&s->d[i]);
}