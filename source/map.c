#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "baba.h"

StrList leveltree, leveltree_id;
IntList paths, gatelist;
HiddenMap hiddenmap;
Matches matches;

/* ======================= helpers ======================= */
static void sl_set(StrList *l, int idx, const char *s) {        /* 0-based; idx == count appends */
    if (idx < l->count) { free(l->data[idx]); l->data[idx] = xstrdup(s); return; }
    while (l->count < idx) sl_push(l, "");
    sl_push(l, s);
}
static void sl_truncate(StrList *l, int n) { while (l->count > n) free(l->data[--l->count]); }
static void sl_remove_first(StrList *l) {
    if (l->count == 0) return;
    free(l->data[0]);
    memmove(&l->data[0], &l->data[1], (size_t)(l->count - 1) * sizeof(char *));
    l->count--;
}
static const char *nth(const StrList *l, int i1) {              /* 1-based, NULL = nil */
    return (i1 >= 1 && i1 <= l->count) ? l->data[i1 - 1] : NULL;
}
static void setstr(Unit *u, int idx, const char *s) { snprintf(u->strings[idx], USTRLEN, "%s", s ? s : ""); }

static void level_path(char *out, size_t n, const char *level) {
    snprintf(out, n, "Data/Worlds/%s/%s.ld", generaldata->strings[WORLD], level);
}

void paths_clear(void) { paths.count = 0; }

void hiddenmap_clear(void) {
    hiddenmap.active = false;
    hiddenmap.ids.count = hiddenmap.ux.count = hiddenmap.uy.count = 0;
}

static void hiddenmap_reset(int x, int y) {
    hiddenmap_clear();
    hiddenmap.active = true;
    hiddenmap.startx = x;
    hiddenmap.starty = y;
}

static void matches_clear(void) {
    matches.active = false;
    sl_free(&matches.list);
    matches.origin[0] = matches.previous[0] = 0;
}

static void spawn_prize(int x, int y, int direction) {
    int prizeid = MF_specialcreate("Prize");
    Unit *prize = MF_getunit(prizeid);
    prize->layer = 2;
    prize->values[ONLINE] = 1;
    prize->values[XPOS] = Xoffset + x * tilesize + tilesize * 0.5;
    prize->values[YPOS] = Yoffset + y * tilesize + tilesize * 0.5;
    prize->values[YVEL] = -20;
    prize->scaleX = 0.1;
    prize->scaleY = 0.1;
    if (direction >= 0) prize->direction = direction;
}

/* ======================= level tree ======================= */
void sublevel(const char *name_, int lnum, int ltype) {
    char name[USTRLEN];
    snprintf(name, sizeof name, "%s", name_);   /* name_ may point into leveltree */

    char msg[USTRLEN * 2];
    snprintf(msg, sizeof msg, "sublevel %s, %d, %d", name, lnum, ltype);
    MF_alert(msg);

    int id = leveltree.count + 1;
    int parentid = leveltree.count;
    char oldnum[USTRLEN] = "", oldparent[USTRLEN];
    snprintf(oldparent, sizeof oldparent, "%s", nth(&leveltree, parentid) ? nth(&leveltree, parentid) : "");

    setstr(generaldata2, PREVIOUSLEVEL, oldparent);
    MF_store("save", generaldata->strings[WORLD], "Previous", name);

    if (parentid > 0) {
        int delafterthis = 0;
        for (int i = 1; i <= leveltree.count; i++)
            if (streq(leveltree.data[i - 1], name)) {
                delafterthis = i;
                id = i;
                parentid = i - 1;
                snprintf(oldnum, sizeof oldnum, "%s", nth(&leveltree_id, i) ? nth(&leveltree_id, i) : "");
                break;
            }

        /* Lua removed with table.remove while iterating with pairs, which skipped every other
           element; here everything after the level is truncated, which is the evident intent. */
        if (delafterthis > 0 && leveltree.count > delafterthis) {
            sl_truncate(&leveltree, delafterthis);
            sl_truncate(&leveltree_id, delafterthis);
            MF_store("save", generaldata->strings[WORLD], "Previous", oldparent);
        }
    }

    setstr(generaldata, CURRLEVEL, name);
    sl_set(&leveltree, id - 1, name);

    char lid[USTRLEN];
    if (!oldnum[0]) {
        if (lnum != UNSET_INT) getlevelid(lnum, ltype, name, lid, sizeof lid);
        else snprintf(lid, sizeof lid, "dummy");
    } else {
        snprintf(lid, sizeof lid, "%s", oldnum);
    }
    sl_set(&leveltree_id, id - 1, lid);

    setstr(generaldata, PARENT, oldparent);

    char num[USTRLEN];
    getlevelnumber(num, sizeof num);
    setstr(generaldata, LEVELNUMBER_NAME, num);
}

const char *uplevel(void) {
    static char oldlevel[USTRLEN];
    int id = leveltree.count, parentid = leveltree.count - 1;

    snprintf(oldlevel, sizeof oldlevel, "%s", generaldata->strings[CURRLEVEL]);
    setstr(generaldata2, PREVIOUSLEVEL, oldlevel);
    MF_store("save", generaldata->strings[WORLD], "Previous", oldlevel);

    if (id == 0) MF_alert("Already at map root");

    setstr(generaldata, PARENT, parentid > 1 ? nth(&leveltree, parentid - 1) : "");
    setstr(generaldata, CURRLEVEL, id > 1 ? nth(&leveltree, parentid) : "");

    sl_truncate(&leveltree, id > 0 ? id - 1 : 0);
    sl_truncate(&leveltree_id, id > 0 ? id - 1 : 0);
    return oldlevel;
}

const char *changelevel(const char *newlevel_, int lnum, int ltype, bool resetleveltree) {
    static char oldlevel[USTRLEN];
    char newlevel[USTRLEN];
    snprintf(newlevel, sizeof newlevel, "%s", newlevel_);
    snprintf(oldlevel, sizeof oldlevel, "%s", generaldata->strings[CURRLEVEL]);

    int id = leveltree.count;
    if (resetleveltree) {
        sl_free(&leveltree);
        sl_free(&leveltree_id);
        id = 1;
    }
    if (id == 0) MF_alert("Already at map root");

    if (id > 0) {
        char lid[USTRLEN];
        sl_set(&leveltree, id - 1, newlevel);
        getlevelid(lnum, ltype, newlevel, lid, sizeof lid);
        sl_set(&leveltree_id, id - 1, lid);
    }
    setstr(generaldata, CURRLEVEL, newlevel);
    return oldlevel;
}

const char *handlecustomparent(const char *levelid) {
    if (leveltree.count > 1) uplevel();
    return changelevel(levelid, 0, 0, false);
}

void collapseleveltree(void) {
    char clevel[USTRLEN] = "", cname[USTRLEN] = "";
    if (leveltree.count > 0) snprintf(clevel, sizeof clevel, "%s", leveltree.data[leveltree.count - 1]);
    if (leveltree_id.count >= leveltree.count && leveltree.count > 0)
        snprintf(cname, sizeof cname, "%s", leveltree_id.data[leveltree.count - 1]);

    sl_free(&leveltree);
    sl_free(&leveltree_id);
    sl_push(&leveltree, clevel);
    sl_push(&leveltree_id, cname);

    setstr(generaldata, CURRLEVEL, clevel);
    setstr(generaldata, PARENT, "");
    setstr(generaldata, LEVELNUMBER_NAME, "");
}

void rebuildleveltree(const StrList *tree, const StrList *tree_id) {
    sl_free(&leveltree);
    sl_free(&leveltree_id);
    for (int i = 0; i < tree->count; i++) sl_push(&leveltree, tree->data[i]);
    for (int i = 0; i < tree_id->count; i++) sl_push(&leveltree_id, tree_id->data[i]);

    setstr(generaldata, CURRLEVEL, nth(&leveltree, leveltree.count));
    setstr(generaldata, PARENT, leveltree.count > 1 ? nth(&leveltree, leveltree.count - 1) : "");

    char num[USTRLEN];
    getlevelnumber(num, sizeof num);
    setstr(generaldata, LEVELNUMBER_NAME, num);
}

void storeleveltree(const StrList *tree, const StrList *tree_id) {
    sl_free(&leveltree);
    sl_free(&leveltree_id);

    for (int i = 0; i < tree->count; i++) {
        sl_push(&leveltree, tree->data[i]);
        char msg[USTRLEN];
        snprintf(msg, sizeof msg, "%d, %d, %s", tree->count, tree_id->count, i < tree_id->count ? tree_id->data[i] : "nil");
        MF_alert(msg);
        sl_push(&leveltree_id, i < tree_id->count ? tree_id->data[i] : "");
    }

    setstr(generaldata, CURRLEVEL, nth(&leveltree, leveltree.count));
    setstr(generaldata, PARENT, leveltree.count > 1 ? nth(&leveltree, leveltree.count - 1) : "");
    setstr(generaldata2, LEVELSURROUNDS, MF_read("save", generaldata->strings[WORLD], "levelsurrounds"));
}

void getlevelnumber(char *out, size_t n) {
    char lvl[STRLEN];
    langtext("level", lvl, sizeof lvl);
    int len = (int)snprintf(out, n, "%s ", lvl);

    const char *id  = nth(&leveltree_id, leveltree_id.count);
    const char *id2 = nth(&leveltree_id, leveltree_id.count - 1);
    if (!id2) id2 = "";

    if (leveltree_id.count == 1) {
        if (streq(id, "???") || streq(id, "baba")) snprintf(out + len, n - (size_t)len, "%s", id);
    } else if (leveltree_id.count == 2) {
        if (streq(id2, "???") || streq(id2, "baba")) len += snprintf(out + len, n - (size_t)len, "%s-", id2);
        snprintf(out + len, n - (size_t)len, "%s", id);
    } else if (id) {                      /* Lua would crash on an empty tree */
        snprintf(out + len, n - (size_t)len, "%s-%s", id2, id);
    }

    if (streq(id, "<empty>")) snprintf(out, n, " ");
}

void getlevelid(int lnum, int ltype, const char *level, char *out, size_t n) {
    char path[USTRLEN * 2], customid[USTRLEN];

    level_path(path, sizeof path, level);
    MF_setfile("level", path);
    snprintf(customid, sizeof customid, "%s", MF_read("level", "general", "mapid"));

    if (streq(generaldata->strings[WORLD], "baba") && !streq(generaldata->strings[LANG], "en")) {
        char key[USTRLEN + 8];
        snprintf(key, sizeof key, "%s_mapid", generaldata->strings[CURRLEVEL]);
        const char *lc = MF_read("lang", "texts", key);
        if (lc[0]) snprintf(customid, sizeof customid, "%s", lc);
    }

    if (!customid[0]) {
        if (ltype == 1) {
            static const char lookup[] = "abcdefghijklmnopqrstuvwxyz";
            if (lnum >= 0 && lnum < 26) snprintf(out, n, "%c", lookup[lnum]);
            else if (n > 0) out[0] = '\0';
        } else if (ltype == 2) {
            snprintf(out, n, "extra %d", lnum + 1);
        } else {
            snprintf(out, n, "%d", lnum);
        }
    } else {
        snprintf(out, n, "%s", customid);
    }

    level_path(path, sizeof path, generaldata->strings[CURRLEVEL]);
    MF_setfile("level", path);
}

static void join(const StrList *l, char *out, size_t n, const char *emptymsg) {
    out[0] = 0;
    if (l->count == 0) { MF_print(emptymsg); return; }
    size_t len = 0;
    for (int i = 0; i < l->count && len < n; i++)
        len += (size_t)snprintf(out + len, n - len, i < l->count - 1 ? "%s," : "%s", l->data[i]);
}

void getleveltree(char *out, size_t n)    { join(&leveltree, out, n, "Leveltree is empty?"); }
void getleveltree_id(char *out, size_t n) { join(&leveltree_id, out, n, "Leveltree_id is empty?"); }

/* ======================= unlocking ======================= */
static bool unlock_side(int x, int y) {
    IntList u = {0};
    bool found = false;
    findallhere(x, y, 0, false, &u);
    for (int i = 0; i < u.count; i++) {
        Unit *unit = MF_getunit(u.data[i]);
        if (VI(unit, COMPLETED) == 1) { unit->values[COMPLETED] = 2; found = true; }
    }
    il_free(&u);
    return found;
}

void unlockeffect(int dataid, int cursorid) {
    Unit *data = MF_getunit(dataid);
    Unit *cursor = MF_getunit(cursorid);

    if (!hiddenmap.active) hiddenmap_reset(VI(cursor, XPOS), VI(cursor, YPOS));

    int x = hiddenmap.startx, y = hiddenmap.starty;
    data->values[UNLOCKTIMER] += 1;
    int timer = VI(data, UNLOCKTIMER);
    int unlock = VI(data, UNLOCK);

    if (unlock == 2) {
        if (timer == 10) MF_playsound("roll");
        if (timer > 10 && timer < 80 && timer % 2 == 0) particles("unlock", x, y, 2, 2, 4, 1, 1);

        if (timer == 70) {
            generaldata->values[SHAKE] = 15;
            if (VI(data, MAPCLEAR) == 0) generaldata->values[IGNORE] = 0;
            particles("smoke", x, y, 20, 0, 3, 1, 1);
            spawn_prize(x, y, -1);

            MF_playsound(VI(data, MAPCLEAR) == 1 ? "clear" : "winnery_fast");
            MF_playsound("pop3");
            MF_stopsound("roll");

            if (VI(data, MAPCLEAR) == 1) {
                int winid1 = MF_specialcreate("Victorytext");
                int winid2 = MF_specialcreate("Victorytext_back");
                Unit *w1 = MF_getunit(winid1), *w2 = MF_getunit(winid2);
                w1->layer = 2;
                w2->layer = 2;
                MF_setcolour(winid1, 0, 3);
                MF_setcolour(winid2, 1, 1);
                w1->x = screenw * 0.5; w1->y = screenh * 0.5; w1->direction = 1;
                w2->x = screenw * 0.5; w2->y = screenh * 0.5 + 4; w2->direction = 1;
            }
        }

        if (timer == 110) {
            IntList res = {0};
            if (checkhidden(x, y, &res)) {
                hiddenmap_reset(x, y);
                il_append(&hiddenmap.ids, &res);
                data->values[UNLOCK] = 3;
                data->values[UNLOCKTIMER] = -25;
                il_free(&res);
                return;
            }
            il_free(&res);
        }

        int upoint = 130;
        char opensound[STRLEN];
        if (!matches.active) snprintf(opensound, sizeof opensound, "whoosh_alt%d", rnd(1, 5));
        else snprintf(opensound, sizeof opensound, "intro_flower_%d", rnd(1, 7));

        /* a side with nothing to unlock skips ahead in the same frame (local timer, as in Lua) */
        static const int sides[4][2] = { {0, -1}, {-1, 0}, {0, 1}, {1, 0} };
        for (int s = 0; s < 4; s++) {
            if (timer != upoint + s * 15) continue;
            int ox = sides[s][0], oy = sides[s][1];
            if (unlock_side(x + ox, y + oy)) {
                particles("hot", x + ox, y + oy, 10, 0, 3, 1, 1);
                MF_playsound(opensound);
            } else if (s < 3) {
                timer += 15;
            }
        }

        if (timer == upoint + 50) {
            if (!matches.active) {
                if (VI(data, MAPCLEAR) == 0) {
                    data->values[UNLOCK] = 0;
                    data->values[UNLOCKTIMER] = 0;
                    generaldata->values[IGNORE] = 0;
                    hiddenmap_clear();
                } else {
                    data->values[MAPCLEAR] = 0;
                    data->values[UNLOCK] = 4;
                    data->values[UNLOCKTIMER] = -30;
                }
            } else {
                data->values[UNLOCK] = 5;
                data->values[UNLOCKTIMER] = 0;
            }
        }
    } else if (unlock == 3) {
        if (timer % 10 == 0 && timer > 0) {
            IntList newstuff = {0}, ux = {0}, uy = {0};

            for (int i = 0; i < hiddenmap.ids.count; i++) {
                int v = hiddenmap.ids.data[i];
                Unit *unit = MF_getunit(v);
                if (VI(unit, COMPLETED) < 1) unit->values[COMPLETED] = 1;
                int px = VI(unit, XPOS), py = VI(unit, YPOS);
                int currtype;

                if (!streq(unit->strings[UNITNAME], "path")) {
                    currtype = 0;
                } else {
                    il_push(&ux, px);
                    il_push(&uy, py);
                    currtype = 1;
                }

                char snd[STRLEN];
                snprintf(snd, sizeof snd, "whoosh_quiet%d", rnd(1, 5));
                MF_playsound(snd);
                particles("glow", px, py, 5, 1, 2, 1, 1);

                IntList things = {0};
                if (checkhidden(px, py, &things))
                    for (int c = 0; c < things.count; c++) {
                        int d = things.data[c];
                        Unit *dunit = MF_getunit(d);
                        bool dpath = streq(dunit->strings[UNITNAME], "path");
                        bool addthis = false;

                        if ((!dpath && currtype == 0) || (px == x && py == y)) {
                            addthis = true;
                        } else if (dpath && currtype == 1) {
                            addthis = true;
                            if (streq(unit->strings[UNITNAME], "path") && VI(unit, PATH_GATE) > 0) addthis = false;
                        }
                        if (addthis) il_push(&newstuff, d);
                    }
                il_free(&things);
            }

            for (int i = 0; i < hiddenmap.ux.count; i++)
                unlocklevels(hiddenmap.ux.data[i], hiddenmap.uy.data[i], true, false);

            hiddenmap_reset(x, y);
            il_append(&hiddenmap.ids, &newstuff);
            il_append(&hiddenmap.ux, &ux);
            il_append(&hiddenmap.uy, &uy);

            if (newstuff.count == 0 && ux.count == 0) {
                hiddenmap_reset(x, y);
                data->values[UNLOCK] = 2;
                data->values[UNLOCKTIMER] = 110;
            }
            il_free(&newstuff); il_free(&ux); il_free(&uy);
        }
    }
}

void unlocklevels(int x, int y, bool visuals, bool reveal) {
    for (int a = 0; a < 4; a++) {
        int ox = ndirs[a][0], oy = ndirs[a][1];
        IntList levels = {0};
        findallhere(x + ox, y + oy, 0, false, &levels);

        for (int i = 0; i < levels.count; i++) {
            int v = levels.data[i];
            Unit *unit = MF_getunit(v);
            if (VI(unit, COMPLETED) >= 2 || strlen(unit->strings[LEVELFILE]) == 0) continue;

            bool ispath = streq(unit->strings[UNITNAME], "path");
            if (!visuals) {
                if (!ispath) MF_savelevel(v, 2);
                else MF_savepath(v, VI(unit, PATH_GATE) == 0 ? 3 : 1);
            }

            if (visuals || reveal) {
                unit->values[COMPLETED] = 2;
                if (ispath && VI(unit, PATH_GATE) > 0) unit->values[COMPLETED] = 1;
            }

            if (visuals) {
                particles("hot", x + ox, y + oy, 10, 0, 3, 1, 1);
                char snd[STRLEN];
                if (!matches.active) snprintf(snd, sizeof snd, "whoosh_alt%d", rnd(1, 5));
                else snprintf(snd, sizeof snd, "intro_flower_%d", rnd(1, 7));
                MF_playsound(snd);
            }
        }
        il_free(&levels);
    }
}

bool checkhidden(int x, int y, IntList *out) {
    bool hidden = false;
    for (int a = 0; a < 4; a++) {
        IntList levels = {0};
        findallhere(x + ndirs[a][0], y + ndirs[a][1], 0, true, &levels);
        for (int i = 0; i < levels.count; i++) {
            Unit *unit = MF_getunit(levels.data[i]);
            if (VI(unit, COMPLETED) == 0 && strlen(unit->strings[LEVELFILE]) > 0) {
                il_push(out, levels.data[i]);
                hidden = true;
            }
        }
        il_free(&levels);
    }
    return hidden;
}

void prizeget(int id) {
    Unit *unit = MF_getunit(id);
    double x = (unit->x - Xoffset) / tilesize;
    double y = (unit->y - Yoffset) / tilesize;
    particles("glow", x, y, 20, 0, 3, 1, 1);
    MF_playsound("rule");
}

void hiddendata(int x, int y, bool reveal) {
    IntList hid = {0}, hidtype = {0};       /* queue of {unitid, currtype} */
    int n = roomsizex * roomsizey;
    bool *alreadydone = calloc((size_t)(n > 0 ? n : 1), sizeof(bool));
    int cx = x, cy = y, currtype = 0;

    for (;;) {
        int id = cx + cy * roomsizex;
        bool inrange = id >= 0 && id < n;

        if (!inrange || !alreadydone[id]) {
            IntList current = {0};
            bool current_gate = false;
            findallhere(cx, cy, 0, true, &current);

            for (int i = 0; i < current.count; i++) {
                Unit *unit = MF_getunit(current.data[i]);
                if (streq(unit->strings[UNITNAME], "path")) {
                    currtype = 1;
                    if (VI(unit, PATH_GATE) > 0) current_gate = true;
                    if (cx == x && cy == y) current_gate = false;
                } else {
                    currtype = 0;
                }
            }
            il_free(&current);

            if (cx == x && cy == y) currtype = -1;

            IntList result = {0};
            checkhidden(cx, cy, &result);
            if (result.count > 0 && !current_gate)
                for (int i = 0; i < result.count; i++) { il_push(&hid, result.data[i]); il_push(&hidtype, currtype); }
            il_free(&result);
        }
        if (inrange) alreadydone[id] = true;

        if (hid.count == 0) break;

        int unitid = hid.data[0];
        currtype = hidtype.data[0];
        il_remove_at(&hid, 0);
        il_remove_at(&hidtype, 0);
        Unit *unit = MF_getunit(unitid);

        if (!streq(unit->strings[UNITNAME], "path")) {
            if (currtype == 0 || currtype == -1) {
                MF_savelevel(unitid, 1);
                cx = VI(unit, XPOS); cy = VI(unit, YPOS);
                if (reveal) unit->values[COMPLETED] = 1;
            }
        } else if (currtype == 1 || currtype == -1) {
            MF_savepath(unitid, VI(unit, PATH_GATE) == 0 ? 3 : 1);
            cx = VI(unit, XPOS); cy = VI(unit, YPOS);
            unlocklevels(cx, cy, false, reveal);
            if (reveal) unit->values[COMPLETED] = 1;
        }
    }

    free(alreadydone);
    il_free(&hid);
    il_free(&hidtype);
}

void openlevels(void) {
    IntList levels = {0}, gates = {0};
    for (int i = 0; i < units.count; i++)
        if (strlen(units.items[i]->strings[U_LEVELFILE]) > 1) il_push(&levels, units.items[i]->fixed);
    MF_findgates(&gates);
    il_append(&levels, &gates);

    for (int i = 0; i < levels.count; i++) {
        Unit *unit = MF_getunit(levels.data[i]);
        if (VI(unit, COMPLETED) == 3) {
            int x = VI(unit, XPOS), y = VI(unit, YPOS);
            unlocklevels(x, y, false, true);
            hiddendata(x, y, true);
        }
    }
    il_free(&levels);
    il_free(&gates);
}

/* ======================= paths and specials ======================= */
static int read_int(const char *file, const char *group, const char *prefix, const char *field) {
    char key[STRLEN * 2];
    snprintf(key, sizeof key, "%s%s", prefix, field);
    return atoi(MF_read(file, group, key));
}

void addpath(int id) {
    int unitid = MF_create("path");
    Unit *unit = MF_getunit(unitid);
    char i[16];
    snprintf(i, sizeof i, "%d", id);

    unit->values[ONLINE] = 1;
    unit->values[XPOS] = read_int("level", "paths", i, "X");
    unit->values[YPOS] = read_int("level", "paths", i, "Y");
    unit->values[DIR] = read_int("level", "paths", i, "dir");
    unit->values[PATH_STYLE] = read_int("level", "paths", i, "style");
    unit->values[PATH_GATE] = read_int("level", "paths", i, "gate");
    unit->values[PATH_REQUIREMENT] = read_int("level", "paths", i, "requirement");

    char pathid[USTRLEN];
    snprintf(pathid, sizeof pathid, "%s,%d,%d", generaldata->strings[CURRLEVEL], VI(unit, XPOS), VI(unit, YPOS));
    int completed_save = atoi(MF_read("save", generaldata->strings[WORLD], pathid));

    if (completed_save > VI(unit, COMPLETED)) unit->values[COMPLETED] = completed_save;
    if (VI(unit, PATH_STYLE) > 0 && VI(unit, COMPLETED) < 2) unit->values[COMPLETED] = 2;

    char key[STRLEN];
    snprintf(key, sizeof key, "%sobject", i);
    setstr(unit, PATH_OBJECT, MF_read("level", "paths", key));

    unit->x = Xoffset + unit->values[XPOS] * tilesize + tilesize * 0.5;
    unit->y = Yoffset + unit->values[YPOS] * tilesize + tilesize * 0.5;

    il_push(&paths, unitid);
}

void addspecial(int id) {
    int unitid = MF_create("specialobject");
    Unit *unit = MF_getunit(unitid);
    char i[16], key[STRLEN];
    snprintf(i, sizeof i, "%d", id);
    double tm = spritedata->values[TILEMULT];

    unit->values[ONLINE] = 1;
    unit->values[XPOS] = read_int("level", "specials", i, "X");
    unit->values[YPOS] = read_int("level", "specials", i, "Y");
    snprintf(key, sizeof key, "%sdata", i);
    setstr(unit, PATH_OBJECT, MF_read("level", "specials", key));

    unit->x = Xoffset + unit->values[XPOS] * tilesize * tm + tilesize * 0.5 * tm;
    unit->y = Yoffset + unit->values[YPOS] * tilesize * tm + tilesize * 0.5 * tm;
}

void loadlevelcompletion(void) {
    const char *world = generaldata->strings[WORLD];

    for (int i = 0; i < units.count; i++) {
        Unit *u = units.items[i];
        if (!u->strings[LEVELFILE][0]) continue;
        int completion = atoi(MF_read("save", world, u->strings[LEVELFILE]));
        if (completion > 0) u->values[COMPLETED] = completion;
    }

    for (int i = 0; i < paths.count; i++) {
        Unit *u = MF_getunit(paths.data[i]);
        if (!u->strings[LEVELFILE][0]) continue;
        char key[USTRLEN + 32];
        snprintf(key, sizeof key, "%s,%d,%d", u->strings[LEVELFILE], VI(u, XPOS), VI(u, YPOS));
        int completion = atoi(MF_read("save", world, key));
        if (completion > 0) u->values[COMPLETED] = completion;
    }
}

void revealpaths(int dataid) {
    (void)dataid;
    const char *world = generaldata->strings[WORLD];
    double tm = spritedata->values[TILEMULT];
    char group[USTRLEN];

    snprintf(group, sizeof group, "%s_prize", world);  int prizes = atoi(MF_read("save", group, "total"));
    snprintf(group, sizeof group, "%s_clears", world); int clears = atoi(MF_read("save", group, "total"));
    snprintf(group, sizeof group, "%s_bonus", world);  int bonus  = atoi(MF_read("save", group, "total"));

    IntList snapshot = {0};
    il_append(&snapshot, &paths);

    for (int p = 0; p < snapshot.count; p++) {
        int unitid = snapshot.data[p];
        Unit *unit = MF_getunit(unitid);
        int status = VI(unit, COMPLETED);
        if (status <= 0 || VI(unit, PATH_TARGET) != 0) continue;

        int newid = MF_create(unit->strings[PATH_OBJECT]);
        Unit *nu = MF_getunit(newid);
        int gate = VI(unit, PATH_GATE), req = VI(unit, PATH_REQUIREMENT);

        nu->values[ONLINE] = 1;
        nu->values[XPOS] = unit->values[XPOS];
        nu->values[YPOS] = unit->values[YPOS];
        nu->x = Xoffset + nu->values[XPOS] * tilesize * tm + tilesize * 0.5 * tm;
        nu->y = Yoffset + nu->values[YPOS] * tilesize * tm + tilesize * 0.5 * tm;
        nu->values[DIR] = unit->values[DIR];
        nu->values[COMPLETED] = 3 - (gate < 1 ? gate : 1) * 2;
        setstr(nu, LEVELFILE, "");

        addunit(newid);
        unit->values[PATH_TARGET] = newid;

        int have = (gate == 1) ? prizes : (gate == 2) ? clears : (gate == 3) ? bonus : -1;
        if (gate >= 1 && gate <= 3 && have >= req) {
            if (status < 3) {
                nu->values[COMPLETED] = -(gate + 1);          /* -2 / -3 / -4 */
                nu->values[VAL_A] = req;
                unit->values[COMPLETED] = 3;
            } else {
                nu->values[COMPLETED] = 3;
                opengate(newid);
            }
        }

        if (gate == 0) {
            unit->flags[DEAD] = true;
            MF_cleanremove(unitid);
        }

        if (VI(nu, TILING) == 1) dynamic(newid, NULL, 0);
        il_remove_value(&paths, unitid);
    }
    il_free(&snapshot);
}

void opengate(int unitid) {
    Unit *unit = MF_getunit(unitid);
    double tm = spritedata->values[TILEMULT];
    int newid = MF_create(editor->strings[PATH_OBJECT]);
    Unit *nu = MF_getunit(newid);

    nu->values[ONLINE] = 1;
    nu->values[XPOS] = unit->values[XPOS];
    nu->values[YPOS] = unit->values[YPOS];
    nu->x = Xoffset + nu->values[XPOS] * tilesize * tm + tilesize * 0.5 * tm;
    nu->y = Yoffset + nu->values[YPOS] * tilesize * tm + tilesize * 0.5 * tm;
    nu->values[DIR] = unit->values[DIR];
    nu->values[COMPLETED] = 3;
    setstr(nu, LEVELFILE, "");

    addunit(newid);
    if (VI(nu, TILING) == 1) dynamic(newid, NULL, 0);

    delunit(unitid);
    MF_cleanremove(unitid);
}

/* ======================= map unlock sequence ======================= */
static bool ingame_map(void) {
    return VI(generaldata, MODE) == 0 && VI(editor, INEDITOR) == 0;
}

void mapunlock(int dataid, int cursorid) {
    Unit *data = MF_getunit(dataid);
    Unit *cursor = MF_getunit(cursorid);
    char level[USTRLEN];
    snprintf(level, sizeof level, "%s", generaldata->strings[CURRLEVEL]);

    data->values[UNLOCKTIMER] += 1;
    int timer = VI(data, UNLOCKTIMER);
    int unlock = VI(data, UNLOCK);

    if (unlock == 4) {
        if (timer == 5) {
            StrList levels = {0};
            MF_parsestring(MF_read("level", "general", "unlocklevels"), &levels);

            matches_clear();
            matches.active = true;
            snprintf(matches.origin, USTRLEN, "%s", level);
            snprintf(matches.previous, USTRLEN, "%s", data->strings[1]);
            for (int i = 0; i < levels.count; i++) if (levels.data[i][0]) sl_push(&matches.list, levels.data[i]);
            sl_free(&levels);
        }

        if (timer == 10 && matches.active && matches.list.count == 0) {
            generaldata->values[IGNORE] = 0;
            data->values[MAPCLEAR] = 0;
            data->values[UNLOCK] = 0;
            data->values[UNLOCKTIMER] = 0;
            /* Lua: `hiddemap = nil` (typo) never cleared hiddenmap; kept as-is */
            matches_clear();
        }
    }

    if ((unlock == 4 || unlock == 5) && matches.active && timer == 10 && matches.list.count > 0) {
        data->values[UNLOCK] = 5;
        unlock = 5;
    }

    if (unlock == 5) {
        if (timer == -80 && ingame_map()) MF_playsound("roll");

        if (timer > -80 && timer < -20 && timer % 2 == 0 && ingame_map())
            for (int i = 0; i < units.count; i++)
                if (streq(units.items[i]->strings[LEVELFILE], matches.origin))
                    particles("unlock", VI(units.items[i], XPOS), VI(units.items[i], YPOS), 2, 2, 4, 1, 1);

        if (timer == -20 && ingame_map())
            for (int i = 0; i < units.count; i++) {
                Unit *unit = units.items[i];
                if (!streq(unit->strings[LEVELFILE], matches.origin)) continue;

                if (!hiddenmap.active) hiddenmap_reset(0, 0);
                hiddenmap.startx = VI(unit, XPOS);
                hiddenmap.starty = VI(unit, YPOS);

                generaldata->values[SHAKE] = 15;
                data->values[UNLOCK] = 2;
                data->values[UNLOCKTIMER] = 71;
                unit->direction = 16;
                unit->values[COMPLETED] = 3;

                spawn_prize(VI(unit, XPOS), VI(unit, YPOS), 1);
                MF_playsound_freq("winnery_fast", 38000);
                MF_playsound("pop3");
                MF_stopsound("roll");
                particles("smoke", VI(unit, XPOS), VI(unit, YPOS), 20, 0, 3, 1, 1);
            }

        if (timer == 10 && matches.active && matches.list.count == 0) {
            data->values[UNLOCK] = 6;
            unlock = 6;
        }

        if (timer == 60) {
            generaldata->values[TRANSITIONREASON] = 10;
            generaldata->values[TRANSITIONED] = 0;
            MF_loop("transition", 1);
        }
    }

    if (unlock == 6 && timer == 80) {
        generaldata->values[TRANSITIONREASON] = 10;
        generaldata->values[TRANSITIONED] = 0;
        MF_loop("transition", 1);
    }

    if ((unlock == 5 || unlock == 6) && VI(generaldata, TRANSITIONED) == 1 &&
        VI(generaldata, TRANSITIONREASON) == 10 && ingame_map()) {
        cursor->visible = false;
        mapunlock_transition(dataid, cursorid);
    }
}

void mapunlock_transition(int dataid, int cursorid) {
    Unit *data = MF_getunit(dataid);
    Unit *cursor = MF_getunit(cursorid);
    int unlock = VI(data, UNLOCK);
    cursor->visible = false;

    if (unlock == 5) {
        generaldata->values[TRANSITIONED] = 0;
        generaldata->values[TRANSITIONREASON] = 0;

        setstr(generaldata, CURRLEVEL, nth(&matches.list, 1));
        sl_remove_first(&matches.list);
        data->values[UNLOCKTIMER] = -90;

        clearunits();
        MF_loop("clear", 1);
        MF_loop("new", 1);

        for (int i = 0; i < units.count; i++)
            if (streq(units.items[i]->strings[LEVELFILE], matches.origin)) {
                units.items[i]->direction = 0;
                units.items[i]->values[COMPLETED] = 2;
            }
    } else if (unlock == 6) {
        generaldata->values[TRANSITIONED] = 0;
        generaldata->values[TRANSITIONREASON] = 0;
        generaldata->values[IGNORE] = 0;

        setstr(generaldata, CURRLEVEL, matches.origin);
        cursor->visible = true;
        setstr(data, PREVIOUSLEVEL, matches.previous);

        clearunits();
        MF_loop("clear", 1);
        MF_loop("new", 1);

        data->values[UNLOCK] = 0;
        data->values[UNLOCKTIMER] = 0;
        data->values[MAPCLEAR] = 0;
        matches_clear();
    }
}

/* ======================= gates ======================= */
void getgates(void) {
    gatelist.count = 0;
    char world[USTRLEN], level[USTRLEN];
    snprintf(world, sizeof world, "%s", generaldata->strings[WORLD]);
    snprintf(level, sizeof level, "%s", generaldata->strings[CURRLEVEL]);

    generaldata->values[IGNORE] = 1;

    for (int i = 0; i < units.count; i++) {
        Unit *u = units.items[i];
        if (VI(u, COMPLETED) >= -1) continue;
        il_push(&gatelist, u->fixed);
        char key[USTRLEN + 32];
        snprintf(key, sizeof key, "%s,%d,%d", level, VI(u, XPOS), VI(u, YPOS));
        MF_store("save", world, key, "3");
        hiddendata(VI(u, XPOS), VI(u, YPOS), false);
    }
}

static void gate_particles(int completed, int x, int y, int count) {
    if (completed == -2)      particles("bonus", x, y, count, 2, 4, 1, 1);
    else if (completed == -3) particles("bonus", x, y, count, 4, 2, 1, 1);
    else if (completed == -4) particles("bonus", x, y, count, 0, 3, 1, 1);
}

void gateunlock(int dataid, int cursorid) {
    (void)cursorid;
    Unit *data = MF_getunit(dataid);
    data->values[UNLOCKTIMER] += 1;
    int timer = VI(data, UNLOCKTIMER);
    if (VI(data, UNLOCK) != 7) return;

    IntList snapshot = {0};
    il_append(&snapshot, &gatelist);

    for (int g = 0; g < snapshot.count; g++) {
        int unitid = snapshot.data[g];
        Unit *unit = MF_getunit(unitid);
        int x = VI(unit, XPOS), y = VI(unit, YPOS);

        if (timer == 10) {
            IntList gateobjs = {0};
            int gatetype = -1;
            MF_findgates(&gateobjs);
            for (int i = 0; i < gateobjs.count; i++) {
                Unit *v = MF_getunit(gateobjs.data[i]);
                if (VI(v, PATH_TARGET) == unitid) gatetype = VI(v, PATH_GATE);
            }
            il_free(&gateobjs);

            char msg[16];
            snprintf(msg, sizeof msg, "%d", gatetype);
            MF_alert(msg);
            MF_gateeffect(unitid, unit->values[VAL_A], gatetype);
            MF_playsound("roll");
        }

        if (timer > 10 && timer < 130) {
            if (timer % 20 == 0) gate_particles(VI(unit, COMPLETED), x, y, 2);
        } else if (timer == 130) {
            generaldata->values[SHAKE] = 20;
            generaldata->values[IGNORE] = 0;
            gate_particles(VI(unit, COMPLETED), x, y, 40);

            data->values[UNLOCK] = 0;
            data->values[UNLOCKTIMER] = 0;
            setstr(unit, U_LEVELFILE, "");

            particles("unlock", x, y, 20, 0, 3, 1, 1);
            MF_playsound("gate");
            MF_stopsound("roll");

            IntList hid = {0};
            if (checkhidden(x, y, &hid)) {
                data->values[UNLOCKTIMER] = 109;
                data->values[UNLOCK] = 2;
                hiddenmap_reset(x, y);
            }
            il_free(&hid);

            opengate(unitid);
        }
    }
    il_free(&snapshot);
}

/* ======================= special objects ======================= */
void handlespecial(int unitid, const char *type, const StrList *data) {
    Unit *unit = MF_getunit(unitid);
    const char *d1 = nth(data, 1), *d2 = nth(data, 2), *d3 = nth(data, 3), *d4 = nth(data, 4);
    double tm = spritedata->values[TILEMULT];

    if (streq(type, "controls")) {
        const char *subtype = d1 ? d1 : "";
        bool gamepad = MF_profilefound();

        if (!gamepad || (!streq(subtype, "right") && !streq(subtype, "left") && !streq(subtype, "up"))) {
            double x = Xoffset + unit->values[XPOS] * tilesize * tm + tilesize * tm * 0.5;
            double y = Yoffset + unit->values[YPOS] * tilesize * tm + tilesize * tm * 0.5;
            if (!gamepad || !streq(subtype, "down")) createcontrolicon(subtype, gamepad, x, y, "InGame", 0, 1);
            else createcontrolicon("move", gamepad, x, y, "InGame", 0, 1);
        }
    } else if (streq(type, "level")) {
        const char *levelfile = d1 ? d1 : "";
        char path[USTRLEN * 2], levelname[USTRLEN];

        level_path(path, sizeof path, levelfile);
        MF_setfile("level", path);
        snprintf(levelname, sizeof levelname, "%s", MF_read("level", "general", "name"));
        int leveltype = atoi(MF_read("level", "general", "leveltype"));
        level_path(path, sizeof path, generaldata->strings[CURRLEVEL]);
        MF_setfile("level", path);

        bool leveltype_bool = false;
        if (leveltype == 1)
            for (int i = 0; i < leveltree.count; i++)
                if (!streq(leveltree.data[i], generaldata->strings[LEVELFILE]) && streq(leveltree.data[i], levelfile))
                    leveltype_bool = true;

        unit->flags[MAPLEVEL] = leveltype_bool;

        IntList things = {0};
        findallhere(VI(unit, XPOS), VI(unit, YPOS), 0, false, &things);
        for (int i = 0; i < things.count; i++) {
            Unit *level = MF_getunit(things.data[i]);
            setstr(level, U_LEVELFILE, levelfile);
            setstr(level, U_LEVELNAME, levelname);
            level->values[VISUALLEVEL] = d3 ? atoi(d3) : 0;
            level->values[VISUALSTYLE] = d2 ? atoi(d2) : 0;
            level->flags[MAPLEVEL] = leveltype_bool;
            if (d4 && d4[0]) level->values[COMPLETED] = atoi(d4);
        }
        il_free(&things);
    } else if (streq(type, "flower")) {
        int flowerid = MF_specialcreate("Flower_center");
        Unit *flower = MF_getunit(flowerid);
        setstr(flower, 2, "flower");
        flower->values[10] = 2;
        flower->values[6] = 1;
        flower->values[8] = d3 ? atoi(d3) : 0;
        flower->x = unit->x;
        flower->y = unit->y;
        char col[USTRLEN];
        snprintf(col, sizeof col, "%s, %s", d1 ? d1 : "", d2 ? d2 : "");
        setstr(flower, 1, col);
    } else if (streq(type, "art")) {
        int artid = MF_specialcreate("Secret_art");
        Unit *art = MF_getunit(artid);
        art->x = unit->x + tilesize * 0.5;
        art->y = unit->y - tilesize * 0.5;
    }
}

void checkmaplevel(int unitid) {
    Unit *unit = MF_getunit(unitid);
    for (int i = 0; i < leveltree.count; i++)
        if (!streq(leveltree.data[i], generaldata->strings[LEVELFILE]) && streq(leveltree.data[i], unit->strings[U_LEVELFILE]))
            unit->flags[MAPLEVEL] = true;
}