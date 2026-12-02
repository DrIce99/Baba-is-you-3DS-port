#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "baba.h"

int mapdir = 3, maprotation = 0;
MoveList movelist;
IntList teled;
bool updateundo = true;

/* values.lua (not provided): r,u,l,d,dr,ur,ul,dl,o. Verify. */
const int dirs_diagonals[9][2] = { {1,0},{0,-1},{-1,0},{0,1},{1,1},{1,-1},{-1,-1},{-1,1},{0,0} };

void *grow_array(void *p, int *cap, int count, size_t sz) {
    if (count < *cap) return p;
    *cap = *cap ? *cap * 2 : 8;
    void *q = realloc(p, (size_t)*cap * sz);
    if (!q) abort();
    return q;
}

static void free_intlist(void *p) { IntList *l = p; il_free(l); free(l); }

void movelist_clear(void) {
    for (int i = 0; i < movelist.count; i++) free(movelist.items[i].specials.items);
    movelist.count = 0;
}

/* ======================= syntax.lua ======================= */
void addunit(int id) { addunit_ex(id, false); }

/* undoing = true when undo() recreates a unit: statusblock must keep the restored FLOAT and
   direction and must not record new undo lines while a frame is being replayed */
void addunit_ex(int id, bool undoing) {
    Unit *unit = MF_getunit(id);
    PUSH(&units, unit);
    getmetadata(unit);

    if (sm_get(&changes, unit->className)) dochanges(id);
    if (VI(unit, ID) == -1) unit->values[ID] = newid();

    if (VI(unit, XPOS) > 0 && VI(unit, YPOS) > 0)
        addunitmap(id, VI(unit, XPOS), VI(unit, YPOS), unit->strings[UNITNAME]);

    if (VI(unit, TILING) == 1) il_push(&tiledunits, id);
    if (VI(unit, TILING) > 1)  il_push(&animunits, id);

    const char *name = getname(unit);
    IntList *ul = sm_get(&unitlists, name);
    if (!ul) { ul = calloc(1, sizeof *ul); sm_set(&unitlists, name, ul); }
    il_push(ul, id);

    bool istext = streq(unit->strings[UNITTYPE], "text");
    if (!istext || VI(unit, TYPE) == 0) sm_set(&objectlist, unit->strings[NAME], (void *)1);

    if (istext) {
        il_push(&codeunits, id);
        updatecode = 1;
        if (VI(unit, TYPE) == 0) {
            const char *un = unit->strings[UNITNAME];
            const char *matname = strlen(un) > 5 ? un + 5 : "";
            if (!sm_get(&unitlists, matname)) sm_set(&unitlists, matname, calloc(1, sizeof(IntList)));
        }
    }

    if (!streq(unit->strings[UNITNAME], "level")) setcolour(id, NULL);

    if (!streq(unit->className, "path")) {
        IntList one = {0};
        il_push(&one, id);
        statusblock(&one, undoing);
        il_free(&one);
        MF_animframe(id, rnd(0, 2));
    }
}

void clearunits(void) {
    units.count = 0;
    tiledunits.count = codeunits.count = animunits.count = 0;
    sm_clear(&unitlists, free_intlist);
    unitmap_init();
    il_free(&ruleids);
    sm_clear(&objectlist, NULL);
    updatelist_clear();
    sm_clear(&objectcolours, free);
    wordunits_clear(&wordunits);
    paths_clear();
    movelist_clear();
    il_free(&deleted);
    reseteffecthistory();

    generaldata->values[CURRID] = 0;
    updateundo = true;
    hiddenmap_clear();
    levelconversions_clear();

    undo_reset();   /* Lua: undobuffer = {} — otherwise undo replays frames of the previous level */
    newundo();
    MF_print("clearunits");
    restoredefaults();
}

void smallclear(void) {
    il_free(&teled);
    il_free(&deleted);
    updatelist_clear();
    movelist_clear();
}

void clear(void) {
    features_clear();
    il_free(&teled);
    il_free(&deleted);
    il_free(&ruleids);
    updatelist_clear();
    wordunits_clear(&wordunits);
    movelist_clear();
    reseteffecthistory();

    updatecode = 1;
    updateundo = false;
    hiddenmap_clear();
    levelconversions_clear();
    maprotation = 0;
    mapdir = 3;
    MF_print("clear");
}

/* keyid comes from the keys table in values.lua (-1 = unknown key) */
void command(int keyid, const char *key, int player) {
    if (keyid < 0) { MF_print("no such key"); return; }
    if (player <= 0) player = 1;

    if (keyid <= 4) {
        movecommand(ndirs[keyid][0], ndirs[keyid][1], keyid, player);
        MF_update();
    }
    if (keyid == 5) MF_restart();
    MF_log(key);
}

void createall(const char *matname, const CondList *conds, bool hasxy, int x_, int y_, int id_, bool dolevels) {
    IntList all = {0}, test = {0};
    bool empty = false;

    if (!hasxy) {
        if (!streq(matname, "empty") && !streq(matname, "level") && !streq(matname, "group"))
            findall(matname, conds, &all);
        else if (streq(matname, "empty")) {
            findempty(&all);
            empty = true;
        }
    } else {
        IntList check = {0};
        findtype(matname, conds, x_, y_, id_, &check);
        for (int i = 0; i < check.count; i++) if (check.data[i] != 0) il_push(&test, check.data[i]);
        il_free(&check);
    }
    il_append(&test, &all);

    /* snapshot of objectlist: create() may touch it */
    StrList objs = {0};
    { SMIter it = sm_iter(&objectlist); const char *k; while (sm_next(&it, &k, NULL)) sl_push(&objs, k); }

    for (int i = 0; i < test.count; i++) {
        int v = test.data[i];
        if (!empty) {
            Unit *vunit = MF_getunit(v);
            int x = VI(vunit, XPOS), y = VI(vunit, YPOS), dir = VI(vunit, DIR);

            for (int o = 0; o < objs.count; o++) {
                const char *b = objs.data[o];
                if (streq(b, "empty") || streq(b, "all") || streq(b, "level") || streq(b, "group") || streq(b, matname))
                    continue;

                char notb[STRLEN + 8];
                snprintf(notb, sizeof notb, "not %s", b);
                if (hasfeature(matname, "is", notb, v, x, y)) continue;

                IntList mat = {0}, tmat = {0};
                findtype(b, NULL, x, y, v, &mat);
                findtext(x, y, &tmat);

                if (mat.count == 0) {
                    create(b, x, y, dir, x, y, 0);
                    if (streq(matname, "text"))
                        for (int c = 0; c < tmat.count; c++) {
                            char tn[STRLEN + 8];
                            snprintf(tn, sizeof tn, "text_%s", b);
                            if (streq(MF_getunit(tmat.data[c])->strings[UNITNAME], tn)) delete_unit(tmat.data[c], 0, 0, false);
                        }
                }
                il_free(&mat); il_free(&tmat);
            }
        } else {
            int x = v % roomsizex, y = v / roomsizex;
            for (int o = 0; o < objs.count; o++) {
                const char *b = objs.data[o];
                if (streq(b, "empty") || streq(b, "all") || streq(b, "level") || streq(b, "group")) continue;
                char notb[STRLEN + 8];
                snprintf(notb, sizeof notb, "not %s", b);
                if (!hasfeature(matname, "is", notb, 2, x, y)) create(b, x, y, 4, x, y, 0);
            }
        }
    }

    if (streq(matname, "level") && dolevels) {
        /* Lua used undefined v/x/y here (would crash on conditions); unitid 1 = level is used instead.
           Lua also inserted the whole list as one entry; here each material is added separately. */
        bool any = false;
        for (int o = 0; o < objs.count; o++) {
            const char *b = objs.data[o];
            if (streq(b, "empty") || streq(b, "all") || streq(b, "level") || streq(b, "group")) continue;
            char notb[STRLEN + 8];
            snprintf(notb, sizeof notb, "not %s", b);
            if (!hasfeature("level", "is", notb, 1, 0, 0)) { levelconversions_add(b, NULL); any = true; }
        }
        if (any) dolevelconversions();
    }

    sl_free(&objs);
    il_free(&all);
    il_free(&test);
}

void setunitmap(void) {
    unitmap_init();
    IntList delthese = {0};

    for (int i = 0; i < units.count; i++) {
        Unit *u = units.items[i];
        int tileid = VI(u, XPOS) + VI(u, YPOS) * roomsizex;
        const char *name = u->strings[UNITNAME];
        bool valid = true;

        if (uth_get(tileid, name) < 15) {
            uth_add(tileid, name, 1);
        } else if (strlen(u->strings[U_LEVELFILE]) == 0) {
            il_push(&delthese, u->fixed);
            valid = false;
        }

        IntList *tile = tile_at(tileid);
        if (valid && tile) il_push(tile, u->fixed);
    }

    for (int i = 0; i < delthese.count; i++) {
        Unit *u = MF_getunit(delthese.data[i]);
        undo_remove(u, VI(u, ID));
        delunit(u->fixed);
        MF_remove(u->fixed);
    }
    il_free(&delthese);
}

void setundo(int v) {
    if (v == 1) updateundo = true;
    else if (v == 0) updateundo = false;
}

void victory(void) { MF_win(); }

void poscorrect(int unitid, double rotation, double zoom, double offset) {
    Unit *unit = MF_getunit(unitid);
    double tm = spritedata->values[TILEMULT];

    double midpointx = roomsizex * tilesize * 0.5 * tm;
    double midtilex = (roomsizex % 2 == 1) ? floor(roomsizex * 0.5) : floor(roomsizex * 0.5) - 0.5;
    double midpointy = roomsizey * tilesize * 0.5 * tm;
    double midtiley = (roomsizey % 2 == 1) ? floor(roomsizey * 0.5) : floor(roomsizey * 0.5) - 0.5;

    double dx = unit->values[XPOS] - midtilex;
    double dy = unit->values[YPOS] - midtiley;
    double dir = -atan2(dy, dx) + rotation * M_PI / 180.0;
    double dist = sqrt(dx * dx + dy * dy);

    double newx = Xoffset + midpointx + cos(dir) * dist * zoom * tilesize * tm;
    double newy = Yoffset + midpointy - sin(dir) * dist * zoom * tilesize * tm;

    if (VI(unit, FLOAT) == 0) {
        unit->x = newx;
        unit->y = newy + offset * tm;
    } else if (VI(unit, FLOAT) == 1) {
        unit->x = newx;
    }
}

void levelborder(bool absolute, double ox_, double oy_) {
    IntList edges = {0};
    double ox = absolute ? ox_ : Xoffset, oy = absolute ? oy_ : Yoffset;
    double tm = spritedata->values[TILEMULT];

    for (int i = 0; i < roomsizex; i++)
        for (int j = 0; j < roomsizey; j++) {
            if (!(i == 0 || j == 0 || i == roomsizex - 1 || j == roomsizey - 1)) continue;
            int id = MF_create("edge");
            Unit *u = MF_getunit(id);
            il_push(&edges, id);
            u->layer = 1;
            u->values[ONLINE] = 1;
            u->values[XPOS] = i;
            u->values[YPOS] = j;
            u->values[POSITIONING] = 20;
            u->x = ox + i * tilesize * tm + tilesize * 0.5 * tm;
            u->y = oy + j * tilesize * tm + tilesize * 0.5 * tm;
            u->scaleX = spritedata->values[SPRITEMULT] * tm;
            u->scaleY = spritedata->values[SPRITEMULT] * tm;
            MF_setmaptile(i, j, 0, 0);
        }

    int c1, c2;
    getuicolour("edge", NULL, &c1, &c2);
    for (int i = 0; i < edges.count; i++) {
        Unit *u = MF_getunit(edges.data[i]);
        u->direction = dynamictile(u->fixed, VI(u, XPOS), VI(u, YPOS), "edge", NULL, 0);
        MF_setcolour(u->fixed, c1, c2);
    }
    il_free(&edges);
}

void updatescreen(double x, double y) { Xoffset = x; Yoffset = y; }

void updateroomsize(int tilesize_, int rx, int ry) {
    tilesize = tilesize_;
    roomsizex = rx;
    roomsizey = ry;

    IntList delthese = {0};
    for (int i = 0; i < units.count; i++) {
        Unit *u = units.items[i];
        if (VI(u, XPOS) >= roomsizex - 1 || VI(u, YPOS) >= roomsizey - 1) il_push(&delthese, u->fixed);
    }
    for (int i = 0; i < delthese.count; i++) {
        Unit *u = MF_getunit(delthese.data[i]);
        if (VI(generaldata, MODE) == 5) removetile(u->fixed, VI(u, XPOS), VI(u, YPOS));
        else delunit(u->fixed);
    }
    il_free(&delthese);
    setunitmap();
}

/* ======================= tools.lua (rest) ======================= */
bool isthis(const RuleList *lookup, const char *rule) {
    for (int i = 0; i < lookup->count; i++)
        if (streq(lookup->items[i]->base.effect, rule) && streq(lookup->items[i]->base.verb, "is")) return true;
    return false;
}

void xthis(const RuleList *lookup, const char *name, const char *verb, StrList *out) {
    for (int i = 0; i < lookup->count; i++) {
        const BaseRule *b = &lookup->items[i]->base;
        if (streq(b->target, name) && streq(b->verb, verb)) sl_push(out, b->effect);
    }
}

void delete_unit(int unitid, int x_, int y_, bool total) {
    if (il_contains(&deleted, unitid)) { MF_print("already deleted"); return; }

    Unit *unit = NULL;
    int x, y, dir = 4;
    const char *insidename;

    if (unitid != 2) {
        unit = MF_getunit(unitid);
        x = VI(unit, XPOS); y = VI(unit, YPOS); dir = VI(unit, DIR);
        insidename = getname(unit);
    } else {
        x = x_; y = y_;
        insidename = "empty";
    }

    char namebuf[STRLEN];
    snprintf(namebuf, STRLEN, "%s", insidename);   /* unit may be gone after inside() creates things */

    if (!total) inside(namebuf, x, y, dir, unitid);

    if (unitid != 2) {
        undo_remove(unit, VI(unit, ID));
        delunit(unitid);
        MF_remove(unitid);
        dynamicat(x, y);
    }
    il_push(&deleted, unitid);
}

void update(int unitid, int x, int y, int dir_) {
    Unit *unit = MF_getunit(unitid);
    int olddir = VI(unit, DIR);
    int dir = dir_ >= 0 ? dir_ : olddir;
    int oldx = VI(unit, XPOS), oldy = VI(unit, YPOS);

    if (x == oldx && y == oldy && dir == olddir) return;

    updateundo = true;
    undo_update(unit->strings[UNITNAME], oldx, oldy, olddir, x, y, dir, VI(unit, ID));

    unit->values[XPOS] = x;
    unit->values[YPOS] = y;
    unit->values[DIR] = dir;
    unit->values[MOVED] = 1;
    unit->values[POSITIONING] = 0;

    updateunitmap(unitid, oldx, oldy, x, y, unit->strings[UNITNAME]);

    if (VI(unit, TILING) == 1) {
        dynamic(unitid, NULL, 0);
        dynamicat(oldx, oldy);
    }
    if (streq(unit->strings[UNITTYPE], "text")) updatecode = 1;
    if (sm_get(&featureindex, "word")) checkwordchanges(unitid);
}

void updatedir(int unitid, int dir) {
    Unit *unit = MF_getunit(unitid);
    int olddir = VI(unit, DIR);
    if (dir == olddir) return;

    updateundo = true;
    undo_update(unit->strings[UNITNAME], VI(unit, XPOS), VI(unit, YPOS), olddir,
                VI(unit, XPOS), VI(unit, YPOS), dir, VI(unit, ID));
    unit->values[DIR] = dir;
    if (streq(unit->strings[UNITTYPE], "text")) updatecode = 1;
}

int copy(int unitid, int x, int y) {
    for (int i = 0; i < units.count; i++) {
        Unit *u = units.items[i];
        if (u->fixed == unitid)
            return create(u->strings[UNITNAME], x, y, VI(u, DIR), VI(u, XPOS), VI(u, YPOS), VI(u, FLOAT));
    }
    return 0;
}

int create(const char *name, int x, int y, int dir, int oldx, int oldy, int floatv) {
    const char *unitname = sm_get(&unitreference, name);
    if (!unitname) { babalog("create: no className for %s", name); return 0; }

    int newunitid = MF_emptycreate(unitname, oldx, oldy);
    Unit *nu = MF_getunit(newunitid);
    int id = newid();

    nu->values[ONLINE] = 1;
    nu->values[XPOS] = x;
    nu->values[YPOS] = y;
    nu->values[DIR] = dir;
    nu->values[ID] = id;
    nu->values[FLOAT] = floatv;
    nu->flags[CONVERTED] = true;
    nu->flags[9] = true;

    undo_create(name, id, -1);
    addunit(newunitid);
    addunitmap(newunitid, x, y, nu->strings[UNITNAME]);
    dynamic(newunitid, NULL, 0);
    return nu->fixed;
}

void inside(const char *name, int x, int y, int dir, int unitid) {
    RuleList *idx = sm_get(&featureindex, name);
    if (!idx) return;

    IntList *tile = tile_at(x + y * roomsizex);
    RuleList ins = {0};

    for (int i = 0; i < idx->count; i++) {
        Rule *r = idx->items[i];
        if (!streq(r->base.target, name) || !streq(r->base.verb, "has")) continue;

        bool valid = true;
        if (tile)
            for (int a = 0; a < tile->count; a++) {
                const char *bname = MF_getunit(tile->data[a])->strings[UNITNAME];
                char tn[STRLEN + 8];
                snprintf(tn, sizeof tn, "text_%s", name);
                if (streq(r->base.effect, "text") && streq(bname, tn) && !streq(bname, name)) valid = false;
            }
        if (valid) PUSH(&ins, r);
    }

    for (int i = 0; i < ins.count; i++) {
        const char *object = ins.items[i]->base.effect;
        if (!testcond(&ins.items[i]->conds, unitid, x, y)) continue;

        if (!streq(object, "text")) {
            if (sm_get(&objectlist, object) && !streq(object, "empty") && !streq(object, "group")) {
                if (!streq(object, "all")) create(object, x, y, dir, x, y, 0);
                else createall(object, &ins.items[i]->conds, true, x, y, unitid, false);
            }
        } else {
            char tn[STRLEN + 8];
            snprintf(tn, sizeof tn, "text_%s", name);
            create(tn, x, y, dir, x, y, 0);
        }
    }
    free(ins.items);
}

void animate(void) {
    for (int i = 0; i < animunits.count; i++) {
        Unit *u = MF_getunit(animunits.data[i]);
        bool sleep = hasfeature(u->strings[UNITNAME], "is", "sleep", u->fixed, 0, 0);
        int tiling = VI(u, TILING);

        if (tiling == 4 || tiling == 3) {
            if (!sleep) {
                if (VI(u, VISUALDIR) != -1) u->values[VISUALDIR] = (VI(u, VISUALDIR) + 1) % 4;
                else {
                    MF_particles("destroy", VI(u, XPOS), VI(u, YPOS), 1, 3, 1, 3, 1);
                    u->values[VISUALDIR] = 0;
                }
                u->direction = (tiling == 4)
                    ? (VI(u, VISUALDIR) + 32) % 32
                    : (VI(u, DIR) * 8 + VI(u, VISUALDIR) + 32) % 32;
            } else {
                u->values[VISUALDIR] = -1;
                u->direction = (VI(u, DIR) * 8 + VI(u, VISUALDIR) + 32) % 32;
            }
        }

        if (tiling == 2) {
            if (!sleep) {
                if (VI(u, VISUALDIR) == -1) {
                    MF_particles("destroy", VI(u, XPOS), VI(u, YPOS), 1, 3, 1, 3, 1);
                    u->values[VISUALDIR] = 0;
                }
            } else {
                u->values[VISUALDIR] = -1;
            }
            u->direction = (VI(u, DIR) * 8 + VI(u, VISUALDIR) + 32) % 32;
        }
    }
}

bool issolid(int unitid) {
    Unit *u = MF_getunit(unitid);
    const char *name = getname(u);
    return hasfeature(name, "is", "push", unitid, 0, 0) || hasfeature(name, "is", "pull", unitid, 0, 0) ||
           hasfeature(name, "is", "move", unitid, 0, 0) || hasfeature(name, "is", "you", unitid, 0, 0) ||
           hasfeature(name, "is", "you2", unitid, 0, 0);
}

static bool any_floating_at(const char *r1, const char *r2, const char *r3, int x, int y, int unitid, bool excludeself) {
    IntList at = {0};
    bool r = false;
    if (findfeatureat(r1, r2, r3, x, y, &at))
        for (int i = 0; i < at.count && !r; i++)
            if ((!excludeself || at.data[i] != unitid) && floating(at.data[i], unitid)) r = true;
    il_free(&at);
    return r;
}

bool isgone(int unitid) {
    if (issafe(unitid, 0, 0)) return false;

    Unit *u = MF_getunit(unitid);
    int x = VI(u, XPOS), y = VI(u, YPOS);
    const char *name = getname(u);

    bool isyou  = hasfeature(name, "is", "you", unitid, x, y) || hasfeature(name, "is", "you2", unitid, x, y);
    bool ismelt = hasfeature(name, "is", "melt", unitid, x, y);
    bool isweak = hasfeature(name, "is", "weak", unitid, x, y);
    bool isshut = hasfeature(name, "is", "shut", unitid, x, y);
    bool isopen = hasfeature(name, "is", "open", unitid, x, y);

    IntList eat = {0};
    if (findfeatureat(NULL, "eat", name, x, y, &eat))
        for (int i = 0; i < eat.count; i++) if (eat.data[i] != unitid) { il_free(&eat); return true; }
    il_free(&eat);

    if (any_floating_at(NULL, "is", "sink", x, y, unitid, true)) return true;
    if (isyou  && any_floating_at(NULL, "is", "defeat", x, y, unitid, false)) return true;
    if (ismelt && any_floating_at(NULL, "is", "hot", x, y, unitid, false)) return true;
    if (isshut && any_floating_at(NULL, "is", "open", x, y, unitid, false)) return true;
    if (isopen && any_floating_at(NULL, "is", "shut", x, y, unitid, false)) return true;

    if (isweak) {
        IntList things = {0};
        findallhere(x, y, 0, false, &things);
        for (int i = 0; i < things.count; i++)
            if (things.data[i] != unitid && floating(things.data[i], unitid)) { il_free(&things); return true; }
        il_free(&things);
    }
    return false;
}

bool floating_level(int id) {
    MatchList lf = {0};
    int valid = 0;
    if (findfeature("level", "is", "float", &lf))
        for (int i = 0; i < lf.count; i++) if (testcond(lf.items[i].conds, 1, 0, 0)) valid = 1;
    ml_free(&lf);
    return VI(MF_getunit(id), FLOAT) == valid;
}

void destroylevel(void) {
    IntList dellist = {0};
    for (int i = 0; i < units.count; i++) il_push(&dellist, units.items[i]->fixed);

    for (int i = 0; i < dellist.count; i++) {
        int id = dellist.data[i];
        Unit *u = MF_getunit(id);
        int c1, c2;
        getcolour(id, NULL, &c1, &c2);
        double pmult = checkeffecthistory("destroylevel", NULL, NULL);
        MF_particles("bling", VI(u, XPOS), VI(u, YPOS), 10 * pmult, c1, c2, 1, 1);
        setsoundname("removal", 1, NULL);
        delete_unit(id, 0, 0, true);
    }
    il_free(&dellist);

    updatecode = 1;
    features_clear();
}

void checkwordchanges(int unitid) {
    for (int i = 0; i < wordunits.count; i++)
        if (wordunits.items[i].unitid == unitid) updatecode = 1;
}

void setsoundname(const char *type, int id, const char *shortsuffix) {
    char result[STRLEN] = "";
    const char *name;
    int count;

    if (id > 0 && soundname_lookup(id, &name, &count)) {
        if (count > 0) snprintf(result, STRLEN, "%s%d", name, rnd(1, count));
        else snprintf(result, STRLEN, "%s", name);
    }
    if (shortsuffix) strncat(result, shortsuffix, STRLEN - strlen(result) - 1);

    if (streq(type, "removal")) snprintf(generaldata2->strings[REMOVALSOUND], USTRLEN, "%s", result);
    else if (streq(type, "turn")) snprintf(generaldata2->strings[TURNSOUND], USTRLEN, "%s", result);
}

void checkturnsound(void) {
    if (generaldata2->strings[TURNSOUND][0] == 0 && streq(editor->strings[MENU], "ingame") && updateundo)
        setsoundname("turn", 8, NULL);
}

void getlevelsurrounds(int levelid) {
    static const char *dirids[9] = { "r", "u", "l", "d", "dr", "ur", "ul", "dl", "o" };
    Unit *level = MF_getunit(levelid);
    int x = VI(level, XPOS), y = VI(level, YPOS);
    char result[USTRLEN];
    size_t len = (size_t)snprintf(result, sizeof result, "%d,", VI(level, DIR));

    #define APPEND(s) do { if (len < sizeof result) len += (size_t)snprintf(result + len, sizeof result - len, "%s,", (s)); } while (0)

    for (int i = 0; i < 9; i++) {
        APPEND(dirids[i]);
        IntList *tile = tile_at((x + dirs_diagonals[i][0]) + (y + dirs_diagonals[i][1]) * roomsizex);
        if (tile && tile->count > 0) {
            for (int a = 0; a < tile->count; a++)
                if (tile->data[a] != levelid) APPEND(getname(MF_getunit(tile->data[a])));
        } else {
            APPEND("-");
        }
    }
    #undef APPEND
    snprintf(generaldata2->strings[LEVELSURROUNDS], USTRLEN, "%s", result);
}