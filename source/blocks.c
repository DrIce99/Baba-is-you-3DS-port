#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "baba.h"

/* ---------------- helpers ---------------- */
static void handledels(IntList *delthese, bool *doremovalsound) {
    for (int i = 0; i < delthese->count; i++) {
        *doremovalsound = true;
        int uid = delthese->data[i];
        if (!il_contains(&deleted, uid)) delete_unit(uid, 0, 0, false);
    }
    delthese->count = 0;
}

static void collect_yous(IntList *out) {
    IntList y2 = {0};
    getunitswitheffect("you", out);
    getunitswitheffect("you2", &y2);
    il_append(out, &y2);
    il_free(&y2);
}

static void follow_direction(int x, int y, int self, const StrList *targets, bool strict_x, int *targetdir) {
    int distance = 9999;
    *targetdir = -1;
    for (int c = 0; c < targets->count; c++) {
        IntList these = {0};
        findall(targets->data[c], NULL, &these);
        for (int a = 0; a < these.count; a++) {
            int b = these.data[a];
            if (b == self) continue;
            Unit *f = MF_getunit(b);
            int xdir = VI(f, XPOS) - x, ydir = VI(f, YPOS) - y;
            int dist = abs(xdir) + abs(ydir), fdir;
            if (abs(xdir) <= abs(ydir)) fdir = (ydir >= 0) ? 3 : 1;
            else fdir = (strict_x ? xdir > 0 : xdir >= 0) ? 0 : 2;   /* moveblock uses >, startblock >= */
            if (dist < distance) { distance = dist; *targetdir = fdir; }
        }
        il_free(&these);
    }
}

/* ---------------- statusblock ---------------- */
void statusblock(const IntList *ids, bool undoing) {
    IntList all = {0};
    const IntList *checkthese = ids;
    if (!ids) {
        for (int i = 0; i < units.count; i++) il_push(&all, units.items[i]->fixed);
        checkthese = &all;
    }

    for (int i = 0; i < checkthese->count; i++) {
        Unit *unit = MF_getunit(checkthese->data[i]);
        const char *name = getname(unit);
        int id = unit->fixed;

        if (!undoing) {
            if (VI(unit, FLOAT) < 2) unit->values[FLOAT] = 0;
            if (hasfeature(name, "is", "float", id, 0, 0)) unit->values[FLOAT] = 1;

            if (!issleep(id)) {
                if (hasfeature(name, "is", "right", id, 0, 0)) updatedir(id, 0);
                if (hasfeature(name, "is", "up",    id, 0, 0)) updatedir(id, 1);
                if (hasfeature(name, "is", "left",  id, 0, 0)) updatedir(id, 2);
                if (hasfeature(name, "is", "down",  id, 0, 0)) updatedir(id, 3);
            }
        }

        if (!unit->visible && VI(generaldata2, ENDINGGOING) == 0) {
            if (!hasfeature(name, "is", "hide", id, 0, 0) && !streq(name, "level")) {
                unit->visible = true;
                if (!undoing) undo_visibility(name, VI(unit, ID), 1);
            }
        }

        if (VI(unit, VAL_A) == 1 || VI(unit, VAL_A) == 2) {
            bool red = hasfeature(name, "is", "red", id, 0, 0);
            bool blue = hasfeature(name, "is", "blue", id, 0, 0);
            if (!red && !blue && !streq(unit->strings[UNITTYPE], "text") && !streq(unit->className, "level")) {
                setcolour(id, NULL);
                if (VI(unit, VAL_A) == 1) undo_colour(VI(unit, ID), 2, 2, 1);
                else undo_colour(VI(unit, ID), 1, 3, 2);
                unit->values[VAL_A] = 0;
            }
        }
    }
    il_free(&all);
}

/* ---------------- moveblock ---------------- */
void moveblock(void) {
    IntList isshift = {0}, istele = {0};
    findallfeature(NULL, "is", "shift", &isshift);
    findallfeature(NULL, "is", "tele", &istele);

    MatchList isfollow = {0};
    if (findfeature(NULL, "follow", NULL, &isfollow)) {
        for (int h = 0; h < isfollow.count; h++) {
            IntList allfollows = {0};
            findall(isfollow.items[h].name, isfollow.items[h].conds, &allfollows);

            for (int k = 0; k < allfollows.count; k++) {
                int l = allfollows.data[k];
                if (issleep(l)) continue;
                Unit *unit = MF_getunit(l);
                const char *name = getname(unit);

                RuleList unitrules = {0};
                RuleList *idx = sm_get(&featureindex, name);
                if (idx)
                    for (int a = 0; a < idx->count; a++)
                        if (streq(idx->items[a]->base.verb, "follow") && testcond(&idx->items[a]->conds, l, 0, 0))
                            PUSH(&unitrules, idx->items[a]);

                StrList follow = {0};
                xthis(&unitrules, name, "follow", &follow);
                if (follow.count > 0) {
                    int targetdir;
                    follow_direction(VI(unit, XPOS), VI(unit, YPOS), l, &follow, true, &targetdir);
                    if (targetdir >= 0) updatedir(l, targetdir);
                }
                sl_free(&follow);
                free(unitrules.items);
            }
            il_free(&allfollows);
        }
    }
    ml_free(&isfollow);

    doupdate();

    for (int i = 0; i < istele.count; i++) {
        int unitid = istele.data[i];
        if (unitid == 2 || isgone(unitid)) continue;   /* EMPTY IS TELE would crash in Lua */

        Unit *unit = MF_getunit(unitid);
        const char *name = getname(unit);
        IntList targets = {0};
        findallhere(VI(unit, XPOS), VI(unit, YPOS), 0, false, &targets);

        for (int t = 0; t < targets.count; t++) {
            int v = targets.data[t];
            Unit *vunit = MF_getunit(v);
            if (!floating(v, unitid) || il_contains(&teled, v)) continue;
            if (streq(vunit->strings[UNITNAME], name) || v == unitid) continue;
            if (istele.count <= 1) continue;

            IntList teletargets = {0};
            for (int a = 0; a < istele.count; a++) if (istele.data[a] != unitid) il_push(&teletargets, istele.data[a]);

            if (teletargets.count > 0) {
                int targettele = teletargets.data[rand() % teletargets.count];
                for (int limit = 0; targettele == unitid && limit < 10; limit++)
                    targettele = teletargets.data[rand() % teletargets.count];

                il_push(&teled, v);
                Unit *tele = MF_getunit(targettele);
                int tx = VI(tele, XPOS), ty = VI(tele, YPOS);
                int vx = VI(vunit, XPOS), vy = VI(vunit, YPOS);

                update(v, tx, ty, -1);

                const char *sound;
                double pmult = checkeffecthistory("tele", &sound, NULL);
                MF_particles("glow", vx, vy, 5 * pmult, 1, 4, 1, 1);
                MF_particles("glow", tx, ty, 5 * pmult, 1, 4, 1, 1);
                setsoundname("turn", 6, sound);
            }
            il_free(&teletargets);
        }
        il_free(&targets);
    }

    for (int a = 0; a < isshift.count; a++) {
        int unitid = isshift.data[a];
        if (unitid == 2) continue;
        Unit *unit = MF_getunit(unitid);
        int x = VI(unit, XPOS), y = VI(unit, YPOS);

        IntList things = {0};
        findallhere(x, y, unitid, false, &things);
        if (things.count > 0 && !isgone(unitid))
            for (int e = 0; e < things.count; e++) {
                int f = things.data[e];
                if (!floating(unitid, f)) continue;
                Unit *nu = MF_getunit(f);
                undo_update(nu->strings[UNITNAME], x, y, VI(nu, DIR), x, y, VI(unit, DIR), VI(nu, ID));
                nu->values[DIR] = unit->values[DIR];
            }
        il_free(&things);
    }

    doupdate();
    il_free(&isshift);
    il_free(&istele);
}

/* ---------------- fallblock ---------------- */
void fallblock(const IntList *things) {
    IntList checks = {0};
    if (!things) findallfeature(NULL, "is", "fall", &checks);
    else il_append(&checks, things);

    bool done = false;
    while (!done) {
        bool settled = true;
        if (checks.count == 0) break;

        IntList removeidx = {0};
        for (int a = 0; a < checks.count; a++) {
            int unitid = checks.data[a];
            if (unitid == 2) continue;
            Unit *unit = MF_getunit(unitid);
            int x = VI(unit, XPOS), y = VI(unit, YPOS), dir = VI(unit, DIR);
            bool onground = false;

            while (!onground) {
                IntList below = {0}, below_ = {0};
                SpecialList specials = {0};
                check_public(unitid, x, y, 3, false, "fall", &below, &below_, &specials);

                int result = 0;
                for (int c = 0; c < below.count; c++) {
                    int d = below.data[c];
                    if (d != 0) result = 1;
                    else if (below_.data[c] != 0 && result != 1) {
                        if (result != 0) result = 2;
                        else for (int e = 0; e < specials.count; e++)
                            if (specials.items[e].id == below_.data[c]) result = 2;
                    }
                }

                if (result != 1) {
                    bool gone = false;
                    if (result == 0) update(unitid, x, y + 1, -1);
                    else gone = move(unitid, 0, 1, dir, &specials, true, true);

                    if (!gone) {
                        y++;
                        settled = false;
                        if (unit->flags[DEAD]) { onground = true; il_push(&removeidx, a); }
                    } else {
                        onground = true;
                        settled = true;
                    }
                } else {
                    onground = true;
                }

                il_free(&below); il_free(&below_);
                free(specials.items);
            }
        }
        /* Lua removed entries while iterating with pairs (skipping the next one); removal is deferred here */
        for (int r = removeidx.count - 1; r >= 0; r--) il_remove_at(&checks, removeidx.data[r]);
        il_free(&removeidx);

        if (settled) done = true;
    }
    il_free(&checks);
}

/* ---------------- block ---------------- */
void block(bool small) {
    IntList delthese = {0}, doned = {0};
    int removalsound = 1;
    const char *removalshort = "";
    bool doremovalsound = false;

    if (!small) {
        if (VI(generaldata2, ENDINGGOING) == 0) {
            getunitswitheffect("done", &doned);
            if (doned.count > 0) setsoundname("turn", 10, NULL);
        }

        IntList isblue = {0}, isred = {0};
        getunitswitheffect("blue", &isblue);
        getunitswitheffect("red", &isred);

        for (int i = 0; i < isred.count; i++) {
            Unit *u = MF_getunit(isred.data[i]);
            MF_setcolour(u->fixed, 2, 2);
            if (VI(u, VAL_A) != 1) {
                int c1 = 0, c2 = 0;
                if (VI(u, VAL_A) == 0) getcolour(u->fixed, NULL, &c1, &c2);
                else if (VI(u, VAL_A) == 2) { c1 = 1; c2 = 3; }
                undo_colour(VI(u, ID), c1, c2, VI(u, VAL_A));
                u->values[VAL_A] = 1;
            }
        }
        for (int i = 0; i < isblue.count; i++) {
            Unit *u = MF_getunit(isblue.data[i]);
            MF_setcolour(u->fixed, 1, 3);
            if (VI(u, VAL_A) != 2) {
                int c1 = 0, c2 = 0;
                if (VI(u, VAL_A) == 0) getcolour(u->fixed, NULL, &c1, &c2);
                else if (VI(u, VAL_A) == 1) { c1 = 2; c2 = 2; }
                undo_colour(VI(u, ID), c1, c2, VI(u, VAL_A));
                u->values[VAL_A] = 2;
            }
        }
        il_free(&isblue); il_free(&isred);

        IntList ismore = {0};
        getunitswitheffect("more", &ismore);
        for (int i = 0; i < ismore.count; i++) {
            Unit *u = MF_getunit(ismore.data[i]);
            int x = VI(u, XPOS), y = VI(u, YPOS);
            const char *name = u->strings[UNITNAME];

            for (int d = 0; d < 4; d++) {
                int ox = ndirs[d][0], oy = ndirs[d][1];
                bool valid = true;
                IntList obs = {0};
                findobstacle(x + ox, y + oy, &obs);
                for (int a = 0; a < obs.count; a++) {
                    int b = obs.data[a];
                    if (b == -1) { valid = false; continue; }
                    if (b == 0) continue;
                    Unit *bu = MF_getunit(b);
                    const char *obsname = getname(bu);
                    if (hasfeature(obsname, "is", "stop", b, x + ox, y + oy) ||
                        hasfeature(obsname, "is", "push", b, x + ox, y + oy) ||
                        hasfeature(obsname, "is", "pull", b, x + ox, y + oy) ||
                        streq(obsname, name) || streq(bu->strings[UNITTYPE], "text"))
                        valid = false;
                }
                il_free(&obs);
                if (valid) copy(u->fixed, x + ox, y + oy);
            }
        }
        il_free(&ismore);
    }

    /* SINK */
    IntList issink = {0};
    getunitswitheffect("sink", &issink);
    for (int i = 0; i < issink.count; i++) {
        Unit *u = MF_getunit(issink.data[i]);
        int x = VI(u, XPOS), y = VI(u, YPOS);
        IntList *tile = tile_at(x + y * roomsizex);
        if (!tile) continue;

        IntList water = {0};
        findallhere(x, y, 0, false, &water);
        bool sunk = false;
        for (int a = 0; a < water.count; a++) {
            int b = water.data[a];
            if (!floating(b, u->fixed) || issafe(b, 0, 0) || b == u->fixed) continue;
            if (il_contains(&delthese, u->fixed) || il_contains(&delthese, b)) continue;

            generaldata->values[SHAKE] = 3;
            il_push(&delthese, b);
            double pmult = checkeffecthistory("sink", &removalshort, NULL);
            removalsound = 3;
            int c1, c2;
            getcolour(u->fixed, NULL, &c1, &c2);
            MF_particles("destroy", x, y, 15 * pmult, c1, c2, 1, 1);
            if (!issafe(u->fixed, 0, 0)) sunk = true;
        }
        il_free(&water);
        if (sunk) il_push(&delthese, u->fixed);
    }
    il_free(&issink);
    handledels(&delthese, &doremovalsound);

    /* WEAK */
    IntList isweak = {0};
    getunitswitheffect("weak", &isweak);
    for (int i = 0; i < isweak.count; i++) {
        Unit *u = MF_getunit(isweak.data[i]);
        if (issafe(u->fixed, 0, 0)) continue;
        int x = VI(u, XPOS), y = VI(u, YPOS);
        IntList stuff = {0};
        findallhere(x, y, 0, false, &stuff);
        for (int a = 0; a < stuff.count; a++) {
            int v = stuff.data[a];
            if (floating(v, u->fixed) && v != u->fixed) {
                double pmult = checkeffecthistory("weak", &removalshort, NULL);
                MF_particles("destroy", x, y, 5 * pmult, 0, 3, 1, 1);
                removalsound = 1;
                generaldata->values[SHAKE] = 4;
                il_push(&delthese, u->fixed);
                break;
            }
        }
        il_free(&stuff);
    }
    il_free(&isweak);
    handledels(&delthese, &doremovalsound);

    /* MELT / HOT */
    IntList ismelt = {0};
    getunitswitheffect("melt", &ismelt);
    for (int i = 0; i < ismelt.count; i++) {
        Unit *u = MF_getunit(ismelt.data[i]);
        int x = VI(u, XPOS), y = VI(u, YPOS);
        MatchList hot = {0};
        if (findfeature(NULL, "is", "hot", &hot))
            for (int a = 0; a < hot.count; a++) {
                IntList lava = {0};
                findtype(hot.items[a].name, hot.items[a].conds, x, y, 0, &lava);
                if (lava.count > 0 && !issafe(u->fixed, 0, 0))
                    for (int c = 0; c < lava.count; c++)
                        if (floating(lava.data[c], u->fixed)) {
                            double pmult = checkeffecthistory("hot", &removalshort, NULL);
                            MF_particles("smoke", x, y, 5 * pmult, 0, 1, 1, 1);
                            generaldata->values[SHAKE] = 5;
                            removalsound = 9;
                            il_push(&delthese, u->fixed);
                            break;
                        }
                il_free(&lava);
            }
        ml_free(&hot);
    }
    il_free(&ismelt);
    handledels(&delthese, &doremovalsound);

    /* YOU / DEFEAT */
    IntList isyou = {0};
    collect_yous(&isyou);
    for (int i = 0; i < isyou.count; i++) {
        Unit *u = MF_getunit(isyou.data[i]);
        int x = VI(u, XPOS), y = VI(u, YPOS);
        MatchList defeat = {0};
        if (findfeature(NULL, "is", "defeat", &defeat))
            for (int a = 0; a < defeat.count; a++) {
                if (streq(defeat.items[a].name, "empty")) continue;
                IntList skull = {0};
                findtype(defeat.items[a].name, defeat.items[a].conds, x, y, 0, &skull);
                if (skull.count > 0 && !issafe(u->fixed, 0, 0))
                    for (int c = 0; c < skull.count; c++) {
                        int d = skull.data[c];
                        bool doit = false;
                        if (d != u->fixed) {
                            if (floating(d, u->fixed)) {
                                const char *kname = getname(MF_getunit(d));
                                bool weakskull = hasfeature(kname, "is", "weak", d, 0, 0);
                                if (!weakskull || issafe(d, 0, 0)) doit = true;
                            }
                        } else {
                            doit = true;
                        }
                        if (doit) {
                            double pmult = checkeffecthistory("defeat", &removalshort, NULL);
                            MF_particles("destroy", x, y, 5 * pmult, 0, 3, 1, 1);
                            generaldata->values[SHAKE] = 5;
                            removalsound = 1;
                            il_push(&delthese, u->fixed);
                        }
                    }
                il_free(&skull);
            }
        ml_free(&defeat);
    }
    il_free(&isyou);
    handledels(&delthese, &doremovalsound);

    /* SHUT / OPEN */
    IntList isshut = {0};
    getunitswitheffect("shut", &isshut);
    for (int i = 0; i < isshut.count; i++) {
        Unit *u = MF_getunit(isshut.data[i]);
        int x = VI(u, XPOS), y = VI(u, YPOS);
        MatchList open = {0};
        if (findfeature(NULL, "is", "open", &open))
            for (int a = 0; a < open.count; a++) {
                IntList key = {0};
                findtype(open.items[a].name, open.items[a].conds, x, y, 0, &key);
                for (int c = 0; c < key.count; c++) {
                    int b = key.data[c];
                    if (b == 0 || !floating(b, u->fixed)) continue;
                    bool doparts = false;
                    if (!issafe(u->fixed, 0, 0)) {
                        generaldata->values[SHAKE] = 8;
                        il_push(&delthese, u->fixed);
                        doparts = true;
                    }
                    if (b != u->fixed && !issafe(b, 0, 0)) { il_push(&delthese, b); doparts = true; }
                    if (doparts) {
                        const char *sound;
                        double pmult = checkeffecthistory("unlock", &sound, NULL);
                        setsoundname("turn", 7, sound);
                        MF_particles("unlock", x, y, 15 * pmult, 2, 4, 1, 1);
                    }
                    break;
                }
                il_free(&key);
            }
        ml_free(&open);
    }
    il_free(&isshut);
    handledels(&delthese, &doremovalsound);

    /* EAT */
    VerbGroupList iseat = {0};
    getunitswithverb("eat", &iseat);
    for (int g = 0; g < iseat.count; g++) {
        const char *v = iseat.items[g].object;
        for (int a = 0; a < iseat.items[g].units.count; a++) {
            Unit *u = MF_getunit(iseat.items[g].units.data[a]);
            int x = VI(u, XPOS), y = VI(u, YPOS);
            IntList things = {0};
            findtype(v, NULL, x, y, u->fixed, &things);
            for (int c = 0; c < things.count; c++) {
                int b = things.data[c];
                if (!issafe(b, 0, 0) && floating(b, u->fixed) && b != u->fixed) {
                    generaldata->values[SHAKE] = 4;
                    il_push(&delthese, b);
                    double pmult = checkeffecthistory("eat", &removalshort, NULL);
                    MF_particles("eat", x, y, 5 * pmult, 0, 3, 1, 1);
                    removalsound = 1;
                }
            }
            il_free(&things);
        }
    }
    vgl_free(&iseat);
    handledels(&delthese, &doremovalsound);

    /* WIN / BONUS / END */
    collect_yous(&isyou);
    for (int i = 0; i < isyou.count; i++) {
        Unit *u = MF_getunit(isyou.data[i]);
        if (u->flags[DEAD] || il_contains(&delthese, u->fixed)) continue;
        int x = VI(u, XPOS), y = VI(u, YPOS);

        MatchList win = {0};
        if (findfeature(NULL, "is", "win", &win))
            for (int a = 0; a < win.count; a++) {
                if (streq(win.items[a].name, "empty")) continue;
                IntList flag = {0};
                findtype(win.items[a].name, win.items[a].conds, x, y, 0, &flag);
                for (int c = 0; c < flag.count; c++) {
                    if (floating(flag.data[c], u->fixed)) {
                        double pmult = checkeffecthistory("win", NULL, NULL);
                        MF_particles("win", x, y, 10 * pmult, 2, 4, 1, 1);
                        MF_win();
                        break;
                    }
                    /* DIAG: remove when map flow is verified */
                    babalog("DIAG win blocked: %s on %s at %d,%d, float %d vs %d", u->strings[UNITNAME],
                            win.items[a].name, x, y, VI(u, FLOAT), VI(MF_getunit(flag.data[c]), FLOAT));
                }
                il_free(&flag);
            }
        ml_free(&win);

        if (!small) {
            MatchList bonus = {0};
            if (findfeature(NULL, "is", "bonus", &bonus))
                for (int a = 0; a < bonus.count; a++) {
                    if (streq(bonus.items[a].name, "empty")) continue;
                    IntList flag = {0};
                    findtype(bonus.items[a].name, bonus.items[a].conds, x, y, 0, &flag);
                    for (int c = 0; c < flag.count; c++)
                        if (floating(flag.data[c], u->fixed)) {
                            double pmult = checkeffecthistory("bonus", &removalshort, NULL);
                            MF_particles("bonus", x, y, 10 * pmult, 4, 1, 1, 1);
                            removalsound = 2;
                            MF_playsound("bonus");
                            MF_bonus();
                            generaldata->values[SHAKE] = 5;
                            il_push(&delthese, flag.data[c]);
                        }
                    il_free(&flag);
                }
            ml_free(&bonus);

            MatchList ending = {0};
            if (findfeature(NULL, "is", "end", &ending))
                for (int a = 0; a < ending.count; a++) {
                    if (streq(ending.items[a].name, "empty")) continue;
                    IntList flag = {0};
                    findtype(ending.items[a].name, ending.items[a].conds, x, y, 0, &flag);
                    for (int c = 0; c < flag.count; c++)
                        if (floating(flag.data[c], u->fixed) && VI(generaldata, MODE) == 0) {
                            MF_particles("unlock", x, y, 10, 1, 4, 1, 1);
                            MF_end(u->fixed, flag.data[c]);
                            break;
                        }
                    il_free(&flag);
                }
            ml_free(&ending);
        }
    }
    il_free(&isyou);
    handledels(&delthese, &doremovalsound);

    if (!small) {
        /* MAKE */
        VerbGroupList ismake = {0};
        getunitswithverb("make", &ismake);
        for (int g = 0; g < ismake.count; g++) {
            const char *v = ismake.items[g].object;
            for (int a = 0; a < ismake.items[g].units.count; a++) {
                Unit *u = MF_getunit(ismake.items[g].units.data[a]);
                int x = VI(u, XPOS), y = VI(u, YPOS), dir = VI(u, DIR);
                char name[STRLEN];
                snprintf(name, STRLEN, "%s", u->strings[UNITNAME]);

                bool exists = (!streq(v, "text") && !streq(v, "all")) ? sm_get(&objectlist, v) != NULL : true;
                if (!exists) continue;

                bool domake = true;
                IntList here = {0};
                findallhere(x, y, 0, false, &here);
                for (int c = 0; c < here.count; c++) {
                    Unit *t = MF_getunit(here.data[c]);
                    if (streq(t->strings[UNITNAME], v) || (streq(t->strings[UNITTYPE], "text") && streq(v, "text")))
                        domake = false;
                }
                il_free(&here);
                if (!domake) continue;

                if (!streq(v, "empty") && !streq(v, "all") && !streq(v, "text")) {
                    create(v, x, y, dir, x, y, 0);
                } else if (streq(v, "all")) {
                    /* Lua: findtype(b, ...) with a string b always returned {}, so everything is created.
                       Names without a className (empty/all/group/...) are skipped instead of crashing. */
                    StrList objs = {0};
                    SMIter it = sm_iter(&objectlist);
                    const char *k;
                    while (sm_next(&it, &k, NULL)) sl_push(&objs, k);
                    for (int o = 0; o < objs.count; o++)
                        if (sm_get(&unitreference, objs.data[o])) create(objs.data[o], x, y, dir, x, y, 0);
                    sl_free(&objs);
                } else if (!streq(name, "empty") && !streq(name, "text") && !streq(name, "all")) {
                    char tn[STRLEN + 8];
                    snprintf(tn, sizeof tn, "text_%s", name);
                    create(tn, x, y, dir, x, y, 0);
                    updatecode = 1;
                }
            }
        }
        vgl_free(&ismake);

        /* DONE */
        for (int i = 0; i < doned.count; i++) {
            Unit *u = MF_getunit(doned.data[i]);
            undo_done(u);
            u->values[FLOAT] = 2;
            u->values[EFFECTCOUNT] = rnd(-10, 10);
            u->values[POSITIONING] = 7;
            u->flags[DEAD] = true;
            delunit(u->fixed);
        }
    }
    il_free(&doned);
    handledels(&delthese, &doremovalsound);

    if (!small) {
        IntList ishide = {0};
        getunitswitheffect("hide", &ishide);
        for (int i = 0; i < ishide.count; i++) {
            Unit *u = MF_getunit(ishide.data[i]);
            if (u->visible) {
                u->visible = false;
                undo_visibility(u->strings[UNITNAME], VI(u, ID), 0);
            }
        }
        il_free(&ishide);
    }

    if (doremovalsound) setsoundname("removal", removalsound, removalshort);
    il_free(&delthese);
}

/* ---------------- startblock ---------------- */
static void apply_level_rotation(bool animate_undo) {
    (void)animate_undo;
    RuleList *lv = sm_get(&featureindex, "level");
    if (!lv) return;
    for (int i = 0; i < lv->count; i++) {
        Rule *r = lv->items[i];
        if (!testcond(&r->conds, 1, 0, 0) || !streq(r->base.target, "level") || !streq(r->base.verb, "is")) continue;
        const char *e = r->base.effect;
        if (streq(e, "down"))       { maprotation = 0;   mapdir = 3; MF_levelrotation(0); }
        else if (streq(e, "right")) { maprotation = 90;  mapdir = 0; MF_levelrotation(90); }
        else if (streq(e, "up"))    { maprotation = 180; mapdir = 1; MF_levelrotation(180); }
        else if (streq(e, "left"))  { maprotation = 270; mapdir = 2; MF_levelrotation(270); }
    }
}

void startblock(bool light) {
    if (!light && sm_get(&featureindex, "level")) {
        MF_levelrotation(0);
        maprotation = 0;
        apply_level_rotation(false);
    }

    /* index loop: units created by MAKE are processed too, as with ipairs in Lua */
    for (int i = 0; i < units.count; i++) {
        Unit *unit = units.items[i];
        int unitid = unit->fixed;
        const char *name = getname(unit);
        RuleList *idx = sm_get(&featureindex, name);
        if (!idx) continue;

        RuleList unitrules = {0};
        for (int a = 0; a < idx->count; a++)
            if (testcond(&idx->items[a]->conds, unitid, 0, 0)) PUSH(&unitrules, idx->items[a]);

        StrList isfollow = {0}, ismake = {0};
        xthis(&unitrules, name, "follow", &isfollow);
        xthis(&unitrules, name, "make", &ismake);

        if (isthis(&unitrules, "hide") && unit->visible) unit->visible = false;
        if (isthis(&unitrules, "float")) unit->values[FLOAT] = 1;
        if (isthis(&unitrules, "sleep") && (VI(unit, TILING) == 2 || VI(unit, TILING) == 3)) {
            unit->values[VISUALDIR] = -1;
            unit->direction = (VI(unit, DIR) * 8 + VI(unit, VISUALDIR) + 32) % 32;
        }
        if (isthis(&unitrules, "blue")) { MF_setcolour(unitid, 1, 3); unit->values[VAL_A] = 2; }
        if (isthis(&unitrules, "red"))  { MF_setcolour(unitid, 2, 2); unit->values[VAL_A] = 1; }

        if (!light && isfollow.count > 0) {
            int targetdir;
            follow_direction(VI(unit, XPOS), VI(unit, YPOS), unitid, &isfollow, false, &targetdir);
            if (targetdir >= 0) updatedir(unitid, targetdir);
        }

        if (!light && ismake.count > 0 && !isgone(unitid)) {
            int x = VI(unit, XPOS), y = VI(unit, YPOS);
            int dir = VI(unit, DIR);   /* Lua used an undefined global `dir` here */
            char uname[STRLEN];
            snprintf(uname, STRLEN, "%s", name);
            IntList here = {0};
            findallhere(x, y, 0, false, &here);

            for (int c = 0; c < ismake.count; c++) {
                const char *v = ismake.data[c];
                bool exists = (!streq(v, "text") && !streq(v, "all")) ? sm_get(&objectlist, v) != NULL : true;
                if (!exists) continue;

                bool domake = true;
                for (int a = 0; a < here.count; a++) {
                    Unit *t = MF_getunit(here.data[a]);
                    if (streq(t->strings[UNITNAME], v) || (streq(t->strings[UNITTYPE], "text") && streq(v, "text")))
                        domake = false;
                }
                if (!domake) continue;

                if (!streq(v, "empty") && !streq(v, "all") && !streq(v, "text")) {
                    create(v, x, y, dir, x, y, 0);
                } else if (streq(v, "all")) {
                    StrList objs = {0};
                    SMIter it = sm_iter(&objectlist);
                    const char *k;
                    while (sm_next(&it, &k, NULL)) sl_push(&objs, k);
                    for (int o = 0; o < objs.count; o++)
                        if (sm_get(&unitreference, objs.data[o])) create(objs.data[o], x, y, dir, x, y, 0);
                    sl_free(&objs);
                } else if (!streq(uname, "empty") && !streq(uname, "text") && !streq(uname, "all")) {
                    char tn[STRLEN + 8];
                    snprintf(tn, sizeof tn, "text_%s", uname);
                    create(tn, x, y, dir, x, y, 0);
                    updatecode = 1;
                }
            }
            il_free(&here);
        }

        sl_free(&isfollow); sl_free(&ismake);
        free(unitrules.items);
    }
}

/* ---------------- levelblock ---------------- */
static void collect_you_matches(MatchList *out) {
    MatchList y2 = {0};
    findfeature(NULL, "is", "you", out);
    if (findfeature(NULL, "is", "you2", &y2))
        for (int i = 0; i < y2.count; i++) PUSH(out, y2.items[i]);
    ml_free(&y2);
}

static bool any_floating_level(const char *name, const CondList *conds) {
    IntList all = {0};
    findall(name, conds, &all);
    bool r = false;
    for (int i = 0; i < all.count; i++) if (floating_level(all.data[i])) r = true;
    il_free(&all);
    return r;
}

static void level_vs(const char *effect) {      /* level is melt/open/shut vs hot/shut/open */
    MatchList m = {0};
    if (findfeature(NULL, "is", effect, &m))
        for (int a = 0; a < m.count; a++)
            if (streq(m.items[a].name, "level") || any_floating_level(m.items[a].name, m.items[a].conds))
                destroylevel();
    ml_free(&m);
}

void levelblock(void) {
    RuleList things = {0};
    RuleList *lv = sm_get(&featureindex, "level");
    if (lv) for (int i = 0; i < lv->count; i++) PUSH(&things, lv->items[i]);

    for (int i = 0; i < things.count; i++) {
        Rule *r = things.items[i];
        if (!testcond(&r->conds, 1, 0, 0) || !streq(r->base.verb, "is")) continue;
        const char *action = r->base.effect;

        if (streq(action, "win")) {
            MatchList yous = {0};
            collect_you_matches(&yous);
            bool canwin = false;
            for (int a = 0; a < yous.count; a++) {
                IntList allyous = {0};
                findall(yous.items[a].name, yous.items[a].conds, &allyous);
                bool doit = false;
                for (int c = 0; c < allyous.count; c++) if (floating_level(allyous.data[c])) doit = true;
                if (doit) {
                    canwin = true;
                    for (int c = 0; c < allyous.count; c++) {
                        Unit *u = MF_getunit(allyous.data[c]);
                        double pmult = checkeffecthistory("win", NULL, NULL);
                        MF_particles("win", VI(u, XPOS), VI(u, YPOS), 10 * pmult, 2, 4, 1, 1);
                    }
                }
                il_free(&allyous);
            }
            ml_free(&yous);
            if (canwin) MF_win();
        } else if (streq(action, "defeat")) {
            MatchList yous = {0};
            collect_you_matches(&yous);
            for (int a = 0; a < yous.count; a++) {
                if (streq(yous.items[a].name, "level")) { destroylevel(); continue; }
                IntList allyous = {0};
                findall(yous.items[a].name, yous.items[a].conds, &allyous);
                for (int c = 0; c < allyous.count; c++) {
                    int d = allyous.data[c];
                    if (issafe(d, 0, 0) || !floating_level(d)) continue;
                    Unit *u = MF_getunit(d);
                    const char *sound;
                    double pmult = checkeffecthistory("defeat", &sound, NULL);
                    MF_particles("destroy", VI(u, XPOS), VI(u, YPOS), 5 * pmult, 0, 3, 1, 1);
                    setsoundname("removal", 1, sound);
                    generaldata->values[SHAKE] = 2;
                    delete_unit(d, 0, 0, false);
                }
                il_free(&allyous);
            }
            ml_free(&yous);
        } else if (streq(action, "weak")) {
            for (int a = 0; a < units.count; a++)
                if (floating_level(units.items[a]->fixed) && !issafe(units.items[a]->fixed, 0, 0)) { destroylevel(); break; }
        } else if (streq(action, "hot")) {
            MatchList melts = {0};
            if (findfeature(NULL, "is", "melt", &melts))
                for (int a = 0; a < melts.count; a++) {
                    IntList all = {0};
                    findall(melts.items[a].name, melts.items[a].conds, &all);
                    for (int c = 0; c < all.count; c++) {
                        int d = all.data[c];
                        if (issafe(d, 0, 0) || !floating_level(d)) continue;
                        Unit *u = MF_getunit(d);
                        const char *sound;
                        double pmult = checkeffecthistory("hot", &sound, NULL);
                        MF_particles("smoke", VI(u, XPOS), VI(u, YPOS), 5 * pmult, 0, 1, 1, 1);
                        generaldata->values[SHAKE] = 2;
                        setsoundname("removal", 9, sound);
                        delete_unit(d, 0, 0, false);
                    }
                    il_free(&all);
                }
            ml_free(&melts);
        } else if (streq(action, "melt")) {
            level_vs("hot");
        } else if (streq(action, "open")) {
            level_vs("shut");
        } else if (streq(action, "shut")) {
            level_vs("open");
        } else if (streq(action, "sink")) {
            for (int a = 0; a < units.count; a++)
                if (floating_level(units.items[a]->fixed)) { destroylevel(); break; }
        } else if (streq(action, "tele")) {
            for (int a = 0; a < units.count; a++) {
                Unit *u = units.items[a];
                int x = VI(u, XPOS), y = VI(u, YPOS);
                int tx = rnd(1, roomsizex - 2), ty = rnd(1, roomsizey - 2);
                if (issafe(u->fixed, 0, 0) || !floating_level(u->fixed)) continue;
                update(u->fixed, tx, ty, -1);
                const char *sound;
                double pmult = checkeffecthistory("tele", &sound, NULL);
                MF_particles("glow", x, y, 5 * pmult, 1, 4, 1, 1);
                MF_particles("glow", tx, ty, 5 * pmult, 1, 4, 1, 1);
                setsoundname("turn", 6, sound);
            }
        } else if (streq(action, "move")) {
            int ox = ndirs[mapdir][0], oy = ndirs[mapdir][1];
            undo_levelupdate(Xoffset, Yoffset, Xoffset + ox * tilesize, Yoffset + oy * tilesize, mapdir, mapdir);
            MF_scrollroom(ox * tilesize, oy * tilesize);
            updateundo = true;
        } else if (streq(action, "fall")) {
            int drop = 20;
            undo_levelupdate(Xoffset, Yoffset, Xoffset, Yoffset + tilesize * drop, mapdir, mapdir);
            MF_scrollroom(0, tilesize * drop);
            updateundo = true;
        }
    }
    free(things.items);

    RuleList *dn = sm_get(&featureindex, "done");
    if (dn)
        for (int i = 0; i < dn->count; i++) {
            Rule *r = dn->items[i];
            if (r->conds.count == 0 && streq(r->base.target, "all") && streq(r->base.verb, "is") && streq(r->base.effect, "done")) {
                MF_playsound("doneall_c");
                MF_allisdone();
            }
        }

    if (streq(generaldata->strings[WORLD], "baba") && streq(generaldata->strings[CURRLEVEL], "305level")) {
        static const struct { const char *word; int num; const char *text; } nums[] = {
            { "one", 1, "a very early version of the game." },
            { "two", 2, "mockups made while figuring out the artstyle." },
            { "three", 3, "early tests for different palettes." },
            { "four", 4, "a very early version of the map." },
            { "five", 5, "how the map was supposed to be laid out." },
            { "six", 6, "first iterations of a non-abstract world map." },
            { "seven", 7, "trying to figure out the pulling mechanic." },
            { "eight", 8, "watercolour - title" },
            { "nine", 9, "watercolour - space" },
            { "ten", 10, "watercolour - keke" },
            { "fourteen", 11, "sudden inspiration led to a three-eyed baba." },
            { "sixteen", 12, "the pushing system was very hard to construct." },
            { "minusone", 13, "some to-do notes, in finnish!" },
            { "minustwo", 14, "a mockup of the map." },
            { "minusthree", 15, "trying to plot out the 'default' objects." },
            { "minusten", 16, "a flowchart for seeing which levels are 'related'." },
            { "win", 0, "win" },
        };
        bool numfound = false;
        RuleList *img = sm_get(&featureindex, "image");

        if (img)
            for (int i = 0; i < img->count; i++) {
                Rule *r = img->items[i];
                if (!streq(r->base.target, "image") || !streq(r->base.verb, "is") || r->conds.count != 0) continue;

                for (size_t n = 0; n < sizeof nums / sizeof nums[0]; n++) {
                    if (!streq(nums[n].word, r->base.effect)) continue;
                    if (!streq(nums[n].text, "win")) {
                        MF_setart(nums[n].num, nums[n].text);
                        numfound = true;
                    } else {
                        IntList yous = {0}, y2 = {0};
                        findallfeature(NULL, "is", "you", &yous);
                        findallfeature(NULL, "is", "you2", &y2);
                        il_append(&yous, &y2);
                        for (int a = 0; a < yous.count; a++) {
                            if (yous.data[a] == 2) continue;
                            Unit *u = MF_getunit(yous.data[a]);
                            if (VI(u, XPOS) > roomsizex - 16) {
                                double pmult = checkeffecthistory("win", NULL, NULL);
                                MF_particles("win", VI(u, XPOS), VI(u, YPOS), 10 * pmult, 2, 4, 1, 1);
                                MF_win();
                                break;
                            }
                        }
                        il_free(&yous); il_free(&y2);
                    }
                }
            }
        if (!numfound) MF_setart(0, "");
    }
}

/* ---------------- findplayer / findfears ---------------- */
void findplayer(void) {
    bool playerfound = false;
    MatchList players = {0};
    if (!findfeature(NULL, "is", "you", &players)) findfeature(NULL, "is", "you2", &players);

    for (int i = 0; i < players.count; i++) {
        const char *n = players.items[i].name;
        if (!streq(n, "level") && !streq(n, "empty")) {
            IntList all = {0};
            findall(n, players.items[i].conds, &all);
            if (all.count > 0) playerfound = true;
            il_free(&all);
        } else {
            playerfound = true;
        }
    }
    ml_free(&players);

    MF_musicstate(playerfound ? 0 : 1);
    generaldata2->values[NOPLAYER] = playerfound ? 0 : 1;
}

bool findfears(int unitid, int *resultdir) {
    Unit *unit = MF_getunit(unitid);
    int x = VI(unit, XPOS), y = VI(unit, YPOS);
    const char *name = getname(unit);
    bool result = false;
    *resultdir = 4;

    StrList feartargets = {0};
    RuleList *idx = sm_get(&featureindex, name);
    if (idx)
        for (int i = 0; i < idx->count; i++)
            if (streq(idx->items[i]->base.verb, "fear") && testcond(&idx->items[i]->conds, unitid, 0, 0))
                sl_push(&feartargets, idx->items[i]->base.effect);

    for (int i = 0; i < 4; i++) {
        int ox = ndirs[i][0], oy = ndirs[i][1];
        for (int j = 0; j < feartargets.count; j++) {
            IntList found = {0};
            findtype(feartargets.data[j], NULL, x + ox, y + oy, unitid, &found);
            if (found.count > 0) { result = true; *resultdir = rotate(i); }
            il_free(&found);
        }
    }
    sl_free(&feartargets);
    return result;
}