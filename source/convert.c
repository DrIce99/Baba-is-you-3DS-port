#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "baba.h"

bool doundo = true;
LevelToConvert level_to_convert;

typedef struct { char mat[STRLEN]; CondList conds; } LevelConv;
static struct { LevelConv *items; int count, cap; } levelconversions;

void levelconversions_add(const char *mat, const CondList *conds) {
    LevelConv lc;
    snprintf(lc.mat, STRLEN, "%s", mat);
    cl_copy(&lc.conds, conds);
    PUSH(&levelconversions, lc);
}

void levelconversions_clear(void) {
    for (int i = 0; i < levelconversions.count; i++) cl_free(&levelconversions.items[i].conds);
    free(levelconversions.items);
    memset(&levelconversions, 0, sizeof levelconversions);
}

static void ml_add(MatchList *m, const char *name, const CondList *conds) {
    Match x;
    snprintf(x.name, STRLEN, "%s", name);
    x.conds = conds;
    PUSH(m, x);
}

/* Lua: the target object exists under that name (taking editor renames into account) */
static bool object_matches_name(const char *mat2) {
    const char *object = sm_get(&unitreference, mat2);
    TileData *td = sm_get(&tileslist, object);
    ChangeData *ch = sm_get(&changes, object);

    if (td && streq(td->name, mat2) && (!ch || !ch->name[0])) return true;
    if (ch && ch->name[0] && streq(ch->name, mat2)) return true;
    return false;
}

static void word_updatecode_check(const Unit *newunit, int oldunitid) {
    if (streq(newunit->strings[UNITTYPE], "text")) { updatecode = 1; return; }
    if (wordunits.count == 0) return;

    RuleList *wi = sm_get(&featureindex, "word");
    if (!wi) return;
    for (int i = 0; i < wi->count; i++) {
        const char *t = wi->items[i]->base.target;
        if (streq(t, newunit->strings[UNITNAME])) updatecode = 1;
        else if (oldunitid != 2 && streq(t, MF_getunit(oldunitid)->strings[UNITNAME])) updatecode = 1;
    }
}

/* ---------------- conversion ---------------- */
void conversion(bool dolevels) {
    StrList alreadydone = {0};

    for (int i = 0; i < features.count; i++) {
        Rule *v = features.items[i];
        if (!streq(v->base.verb, "is")) continue;

        const char *name = v->base.target, *thing = v->base.effect;
        char notname[STRLEN + 8];
        snprintf(notname, sizeof notname, "not %s", name);

        if (!(getmat(thing) || streq(thing, notname) || streq(thing, "all") || streq(thing, "cursor"))) continue;

        MatchList output = {0};
        RuleList *idx = sm_get(&featureindex, name);

        if (idx && !sl_contains(&alreadydone, name)) {
            sl_push(&alreadydone, name);

            for (int a = 0; a < idx->count; a++) {
                Rule *b = idx->items[a];
                const char *object = b->base.effect;
                if (!streq(b->base.target, name) || !streq(b->base.verb, "is") ||
                    streq(object, name) || streq(object, "word"))
                    continue;

                if (!streq(object, "text")) {
                    if (streq(object, notname)) ml_add(&output, "error", &b->conds);
                    else if (!streq(object, "group") && sm_get(&objectlist, object)) ml_add(&output, object, &b->conds);
                } else if (!streq(name, object)) {
                    ml_add(&output, object, &b->conds);
                }
            }
        }

        if (output.count > 0) {
            MatchList conversions = {0};
            for (int k = 0; k < output.count; k++) {
                const char *object = output.items[k].name;
                if (!streq(object, "all") && !streq(object, "text") && !streq(object, "group") && !streq(object, "word")) {
                    ml_add(&conversions, object, output.items[k].conds);
                } else if (streq(object, "all")) {
                    addaction_createall(name, output.items[k].conds, dolevels);
                } else if (streq(object, "text")) {
                    char tn[STRLEN + 8];
                    snprintf(tn, sizeof tn, "text_%s", name);
                    ml_add(&conversions, tn, output.items[k].conds);
                }
            }
            if (conversions.count > 0) convert(name, &conversions, dolevels);
            ml_free(&conversions);
        }
        ml_free(&output);
    }
    sl_free(&alreadydone);
}

/* ---------------- convert ---------------- */
void convert(const char *mat1, const MatchList *mats, bool dolevels) {
    if (!streq(mat1, "empty") && !streq(mat1, "level")) {
        IntList targets = {0};

        if (!streq(mat1, "cursor")) {
            IntList *ul = sm_get(&unitlists, mat1);
            if (ul) il_append(&targets, ul);
        } else {
            MF_getmapcursor(&targets);
            editor->values[NAMEFLAG] = 0;
        }

        for (int i = 0; i < targets.count; i++) {
            Unit *unit = MF_getunit(targets.data[i]);
            int id = VI(unit, ID);
            if (unit->flags[CONVERTED]) continue;

            /* CONVERTED is set after the first match but the loop continues, as in Lua */
            for (int a = 0; a < mats->count; a++) {
                const char *mat2 = mats->items[a].name;
                bool objectfound = (sm_get(&unitreference, mat2) && !streq(mat2, "level"))
                                   ? object_matches_name(mat2) : true;

                if (testcond(mats->items[a].conds, unit->fixed, 0, 0) && objectfound) {
                    int ingameid = (a == 0) ? id : newid();
                    addaction_convert(unit->fixed, mat2, ingameid, id);
                    unit->flags[CONVERTED] = true;
                }
            }
        }
        il_free(&targets);
    } else if (streq(mat1, "empty")) {
        int n = roomsizex * roomsizey;

        for (int a = 0; a < mats->count; a++) {
            const char *mat2 = mats->items[a].name;
            bool objectfound = false;
            if (sm_get(&unitreference, mat2) && !streq(mat2, "level")) objectfound = object_matches_name(mat2);
            else if (streq(mat2, "level")) objectfound = true;

            if (streq(mat2, "empty") || !objectfound) continue;

            bool *occupied = calloc((size_t)(n > 0 ? n : 1), sizeof(bool));
            for (int u = 0; u < units.count; u++) {
                int t = VI(units.items[u], XPOS) + VI(units.items[u], YPOS) * roomsizex;
                if (t >= 0 && t < n) occupied[t] = true;
            }

            for (int i = 0; i < roomsizex; i++)
                for (int j = 0; j < roomsizey; j++) {
                    int tileid = i + j * roomsizex;
                    bool empty = !occupied[tileid] && MF_maptile(i, j) == 255;
                    if (empty && testcond(mats->items[a].conds, 2, i, j))
                        addaction_emptyconvert(mat2, i, j);
                }
            free(occupied);
        }
    } else if (streq(mat1, "level") && dolevels) {
        for (int a = 0; a < mats->count; a++) levelconversions_add(mats->items[a].name, mats->items[a].conds);
    }
}

/* ---------------- level conversions ---------------- */
/* LEVEL IS X: convert() only collects it when called with dolevels = true, but the only call
   in this port is movecommand() -> conversion(false), and the original caller of conversion(true)
   is not in the scripts. Calling conversion(true) again would redo the unit conversions
   (X IS ALL would create duplicates), so only the "level" rules are collected here, as convert()
   does in its level branch. Called by MF_update() once per turn. */
void levelconversion_check(void) {
    if (VI(editor, LEVELTYPE) == 1) return;   /* maps: no icon on a parent to convert */
    RuleList *lv = sm_get(&featureindex, "level");
    if (!lv) return;

    bool any = false;
    for (int i = 0; i < lv->count; i++) {
        Rule *r = lv->items[i];
        if (!streq(r->base.target, "level") || !streq(r->base.verb, "is")) continue;
        const char *e = r->base.effect;
        const char *mat = NULL;
        if (streq(e, "text")) mat = "text_level";
        else if (!streq(e, "level") && !streq(e, "group") && !streq(e, "all") && !streq(e, "empty") &&
                 sm_get(&unitreference, e))
            mat = e;
        if (!mat) continue;
        levelconversions_add(mat, &r->conds);
        any = true;
    }
    if (any) dolevelconversions();
}
void dolevelconversions(void) {
    if (features.count > 0 && VI(generaldata, WINTIMER) == 0) {
        StrList levelmats = {0};

        for (int i = 0; i < levelconversions.count; i++) {
            const char *mat2 = levelconversions.items[i].mat;
            bool objectfound = false;

            if (sm_get(&unitreference, mat2)) objectfound = object_matches_name(mat2);
            else if (streq(mat2, "error")) destroylevel();

            if (testcond(&levelconversions.items[i].conds, 1, 0, 0) && objectfound) sl_push(&levelmats, mat2);
        }

        if (levelmats.count > 0) {
            const char *world = generaldata->strings[WORLD];
            char currlevel[USTRLEN];
            snprintf(currlevel, sizeof currlevel, "%s", generaldata->strings[CURRLEVEL]);

            snprintf(level_to_convert.level, STRLEN, "%s", currlevel);
            sl_free(&level_to_convert.mats);
            char savestring[USTRLEN] = "";
            for (int a = 0; a < levelmats.count; a++) {
                sl_push(&level_to_convert.mats, levelmats.data[a]);
                size_t L = strlen(savestring);
                snprintf(savestring + L, sizeof savestring - L, "%s,", levelmats.data[a]);
            }

            const char *upperlevel = (leveltree.count >= 2) ? leveltree.data[leveltree.count - 2] : currlevel;
            char group[USTRLEN], totalgroup[USTRLEN], buf[USTRLEN];
            snprintf(group, sizeof group, "%s_%s_convert", world, upperlevel);
            snprintf(totalgroup, sizeof totalgroup, "%s_converts", world);

            int levelconverts = atoi(MF_read("save", group, "converts"));
            int idtostore = levelconverts;

            if (levelconverts == 0) {
                int totalconverts = atoi(MF_read("save", totalgroup, "total"));
                snprintf(buf, sizeof buf, "%d", totalconverts);
                MF_store("save", totalgroup, buf, group);
                totalconverts++;
                snprintf(buf, sizeof buf, "%d", totalconverts);
                MF_store("save", totalgroup, "total", buf);
            }

            for (int a = 1; a <= levelconverts; a++) {
                snprintf(buf, sizeof buf, "%d", a - 1);
                if (strstr(MF_read("save", group, buf), currlevel)) idtostore = a - 1;
            }

            char key[16], value[USTRLEN * 2];
            snprintf(key, sizeof key, "%d", idtostore);
            snprintf(value, sizeof value, "%s,%s", currlevel, savestring);
            MF_store("save", group, key, value);

            if (idtostore == levelconverts) {
                levelconverts++;
                snprintf(buf, sizeof buf, "%d", levelconverts);
                MF_store("save", group, "converts", buf);
            }

            uplevel();
            MF_levelconversion();
        }
        sl_free(&levelmats);
        levelconversions_clear();
    }
}

/* ---------------- doconvert ---------------- */
void doconvert_unit(int unitid, const char *mat2, int ingameid, int baseingameid) {
    Unit *unit = MF_getunit(unitid);
    int x = VI(unit, XPOS), y = VI(unit, YPOS), dir = VI(unit, DIR);
    int completed = VI(unit, COMPLETED);
    char name[STRLEN];
    snprintf(name, STRLEN, "%s", unit->strings[UNITNAME]);
    bool delthis = false;

    if (!streq(mat2, "empty") && !streq(mat2, "error")) {
        const char *unitname = sm_get(&unitreference, mat2);
        if (streq(mat2, "level")) unitname = "level";
        else if (streq(mat2, "cursor")) { editor->values[NAMEFLAG] = 0; unitname = "Editor_selector"; }

        if (!unitname) { babalog("no className found for %s!", mat2); return; }

        int newunitid;
        if (!streq(mat2, "cursor")) {
            newunitid = MF_emptycreate(unitname, 0, 0);
        } else {
            newunitid = MF_specialcreate(unitname);
            setundo(1);
        }

        Unit *nu = MF_getunit(newunitid);
        nu->values[ONLINE] = 1;
        nu->values[XPOS] = x;
        nu->values[YPOS] = y;
        nu->values[DIR] = dir;
        nu->values[POSITIONING] = 20;
        poscorrect(newunitid, generaldata2->values[ROOMROTATION], generaldata2->values[ZOOM], 0);

        nu->values[VISUALLEVEL] = unit->values[VISUALLEVEL];
        nu->values[VISUALSTYLE] = unit->values[VISUALSTYLE];
        nu->values[COMPLETED] = completed;

        if (streq(unitname, "level")) {
            nu->values[COMPLETED] = completed > 1 ? completed : 1;
            if (strlen(unit->strings[LEVELFILE]) > 0) nu->values[COMPLETED] = completed > 2 ? completed : 2;
            snprintf(nu->strings[COLOUR], USTRLEN, "1,2");
            snprintf(nu->strings[CLEARCOLOUR], USTRLEN, "1,3");
            MF_setcolour(newunitid, 1, 2);
            nu->visible = true;
        }

        nu->values[ID] = ingameid;
        snprintf(nu->strings[U_LEVELFILE], USTRLEN, "%s", unit->strings[U_LEVELFILE]);
        snprintf(nu->strings[U_LEVELNAME], USTRLEN, "%s", unit->strings[U_LEVELNAME]);
        nu->flags[MAPLEVEL] = unit->flags[MAPLEVEL];

        nu->values[EFFECT] = 1;
        nu->flags[9] = true;
        nu->flags[CONVERTED] = true;

        if (!streq(mat2, "cursor")) {
            addunit(newunitid);
            addunitmap(newunitid, x, y, nu->strings[UNITNAME]);
            dynamic(newunitid, NULL, 0);
        } else {
            MF_setcolour(newunitid, 4, 2);
            nu->visible = true;
            nu->layer = 2;
        }

        undo_create(nu->strings[UNITNAME], ingameid, baseingameid);
        word_updatecode_check(nu, unitid);
        delthis = true;
    } else if (streq(mat2, "error")) {
        if (unitid != 2) {
            double pmult = checkeffecthistory("paradox", NULL, NULL);
            int c1, c2;
            getcolour(unitid, NULL, &c1, &c2);
            MF_particles("unlock", x, y, 20 * pmult, c1, c2, 1, 1);
        }
        delthis = true;
    } else {
        /* Lua: testcond(conds, ...) with an undefined global conds -> always true */
        updateunitmap(unitid, x, y, x, y, unit->strings[UNITNAME]);
        delthis = true;
    }

    if (delthis && !unit->flags[DEAD]) {
        undo_remove(unit, baseingameid);
        if (!streq(name, "cursor")) {
            delunit(unitid);
            dynamic(unitid, NULL, 0);
            MF_specialremove(unitid, 2);
        } else {
            editor->values[NAMEFLAG] = 0;
            MF_cleanspecialremove(unitid);
        }
    }
}

void doconvert_empty(const char *mat2, int i, int j) {
    const char *unitname = sm_get(&unitreference, mat2);
    if (!unitname) { babalog("no className found for %s!", mat2); return; }

    int newunitid = MF_emptycreate(unitname, i, j);
    Unit *nu = MF_getunit(newunitid);
    int id = newid();

    nu->values[ONLINE] = 1;
    nu->values[XPOS] = i;
    nu->values[YPOS] = j;
    nu->values[DIR] = rnd(0, 3);
    nu->values[ID] = id;
    nu->values[EFFECT] = 1;
    nu->flags[9] = true;
    nu->flags[CONVERTED] = true;

    addunit(newunitid);
    addunitmap(newunitid, i, j, nu->strings[UNITNAME]);
    dynamic(newunitid, NULL, 0);

    undo_create(nu->strings[UNITNAME], id, -1);
    word_updatecode_check(nu, 2);
}

void handleconvertedlevels(const char *level, const StrList *mats) {
    if (mats->count == 0) return;
    snprintf(level_to_convert.level, STRLEN, "%s", level);
    sl_free(&level_to_convert.mats);
    for (int i = 0; i < mats->count; i++) sl_push(&level_to_convert.mats, mats->data[i]);
    convertlevel();
}

void convertlevel(void) {
    bool doundostate = doundo;
    doundo = false;

    /* snapshot: doconvert_unit adds and removes units */
    IntList levels = {0};
    for (int i = 0; i < units.count; i++) {
        Unit *u = units.items[i];
        if (streq(u->className, "level") && streq(u->strings[LEVELFILE], level_to_convert.level))
            il_push(&levels, u->fixed);
    }
    for (int i = 0; i < levels.count; i++) {
        int uid = levels.data[i];
        for (int a = 0; a < level_to_convert.mats.count; a++)
            doconvert_unit(uid, level_to_convert.mats.data[a], VI(MF_getunit(uid), ID), -1);
    }
    il_free(&levels);
    doundo = doundostate;
}