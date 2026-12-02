#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "baba.h"

typedef struct { int unitid; char reason[8]; int state, moves, dir, xpos, ypos; } MovingUnit;
typedef struct { MovingUnit *items; int count, cap; } MovingList;

typedef struct { IntList result, results; SpecialList specials; } CheckResult;

static void cr_free(CheckResult *c) {
    il_free(&c->result); il_free(&c->results);
    free(c->specials.items);
    memset(c, 0, sizeof *c);
}
static void spl_add(SpecialList *l, int id, const char *reason) {
    Special s; s.id = id; snprintf(s.reason, sizeof s.reason, "%s", reason); PUSH(l, s);
}
static void movelist_push(int unitid, int ox, int oy, int dir, const SpecialList *sp) {
    MoveEntry e = { unitid, ox, oy, dir, {0} };
    if (sp) for (int i = 0; i < sp->count; i++) PUSH(&e.specials, sp->items[i]);
    PUSH(&movelist, e);
}
static void mu_add(MovingList *l, int unitid, const char *reason, int state, int moves, int dir, int x, int y) {
    MovingUnit m;
    m.unitid = unitid; snprintf(m.reason, sizeof m.reason, "%s", reason);
    m.state = state; m.moves = moves; m.dir = dir; m.xpos = x; m.ypos = y;
    PUSH(l, m);
}
static int mu_find(const MovingList *l, int unitid) {
    for (int i = 0; i < l->count; i++) if (l->items[i].unitid == unitid) return i;
    return -1;
}
static int imax(int a, int b) { return a > b ? a : b; }

static bool level_rule_active(const char *effect) {
    MatchList m = {0};
    bool r = false;
    if (findfeature("level", "is", effect, &m))
        for (int i = 0; i < m.count; i++) if (testcond(m.items[i].conds, 1, 0, 0)) r = true;
    ml_free(&m);
    return r;
}

static void check(int unitid, int x, int y, int dir, bool pulling, const char *reason, CheckResult *out);

static void add_moving_units(const char *rule, const IntList *newdata, MovingList *mu) {
    for (int i = 0; i < newdata->count; i++) {
        int v = newdata->data[i];
        if (v != 2) {
            Unit *u = MF_getunit(v);
            if (hasfeature(getname(u), "is", "sleep", v, 0, 0)) continue;
        }
        int seen = mu_find(mu, v);
        if (seen < 0) {
            int x = -1, y = -1;
            if (v != 2) { Unit *u = MF_getunit(v); x = VI(u, XPOS); y = VI(u, YPOS); }
            mu_add(mu, v, rule, 0, 1, rnd(0, 3), x, y);   /* dir only matters for empty */
        } else {
            mu->items[seen].moves++;
        }
    }
}

void movecommand(int ox_unused, int oy_unused, int dir_, int playerid) {
    (void)ox_unused; (void)oy_unused;
    statusblock(NULL, false);
    movelist_clear();

    int take = 1, takecount = 3;
    bool finaltake = false;
    MovingList still_moving = {0};
    int levelpush = -1, levelpull = -1;
    bool abort_all = false;

    MatchList levelmove = {0};
    if (findfeature("level", "is", "you", &levelmove)) {
        int ox = ndirs[dir_][0], oy = ndirs[dir_][1];
        undo_levelupdate(Xoffset, Yoffset, Xoffset + ox * tilesize, Yoffset + oy * tilesize, mapdir, dir_);
        MF_scrollroom(ox * tilesize, oy * tilesize);
        mapdir = dir_;
        updateundo = true;
    }
    ml_free(&levelmove);

    while ((take <= takecount || finaltake) && !abort_all) {
        MovingList mu = {0};

        if (!finaltake) {
            if (dir_ != 4 && take == 1) {
                IntList players = {0};
                if (playerid == 2) {
                    findallfeature(NULL, "is", "you2", &players);
                    if (players.count == 0) findallfeature(NULL, "is", "you", &players);
                } else {
                    findallfeature(NULL, "is", "you", &players);
                }

                for (int i = 0; i < players.count; i++) {
                    int v = players.data[i];
                    bool sleeping = false;
                    if (v != 2) {
                        Unit *u = MF_getunit(v);
                        if (hasfeature(getname(u), "is", "sleep", v, 0, 0)) sleeping = true;
                        else updatedir(v, dir_);
                    }
                    if (!sleeping && mu_find(&mu, v) < 0) {
                        int x = -1, y = -1;
                        if (v != 2) { Unit *u = MF_getunit(v); x = VI(u, XPOS); y = VI(u, YPOS); }
                        mu_add(&mu, v, "you", 0, 1, dir_, x, y);
                    }
                }
                il_free(&players);
            }

            if (take == 2) {
                IntList movers = {0}, chillers = {0}, fears = {0};
                findallfeature(NULL, "is", "move", &movers);
                add_moving_units("move", &movers, &mu);
                findallfeature(NULL, "is", "chill", &chillers);
                add_moving_units("chill", &chillers, &mu);

                findallfeature(NULL, "fear", NULL, &fears);
                for (int i = 0; i < fears.count; i++) {
                    int v = fears.data[i], feardir = 4;
                    if (!findfears(v, &feardir)) continue;

                    bool sleeping = false;
                    if (v != 2) {
                        Unit *u = MF_getunit(v);
                        if (hasfeature(getname(u), "is", "sleep", v, 0, 0)) sleeping = true;
                        else updatedir(v, feardir);
                    }
                    if (sleeping) continue;

                    int seen = mu_find(&mu, v);
                    if (seen < 0) {
                        int x = -1, y = -1;
                        if (v != 2) { Unit *u = MF_getunit(v); x = VI(u, XPOS); y = VI(u, YPOS); }
                        mu_add(&mu, v, "you", 0, 1, feardir, x, y);
                    } else {
                        mu.items[seen].moves++;
                    }
                }
                il_free(&movers); il_free(&chillers); il_free(&fears);
            } else if (take == 3) {
                IntList shifts = {0};
                findallfeature(NULL, "is", "shift", &shifts);
                for (int i = 0; i < shifts.count; i++) {
                    int v = shifts.data[i];
                    if (v == 2) continue;
                    Unit *u = MF_getunit(v);
                    int x = VI(u, XPOS), y = VI(u, YPOS);
                    IntList *tile = tile_at(x + y * roomsizex);
                    if (!tile || tile->count <= 1) continue;

                    for (int a = 0; a < tile->count; a++) {
                        int b = tile->data[a];
                        if (b == v || !floating(b, v)) continue;
                        updatedir(b, VI(u, DIR));
                        int seen = mu_find(&mu, b);
                        if (seen < 0) mu_add(&mu, b, "shift", 0, 1, VI(u, DIR), x, y);
                        else mu.items[seen].moves++;
                    }
                }
                il_free(&shifts);

                MatchList levelshift = {0};
                if (findfeature("level", "is", "shift", &levelshift)) {
                    for (int a = 0; a < units.count; a++) {
                        Unit *u = units.items[a];
                        if (floating_level(u->fixed)) {
                            updatedir(u->fixed, mapdir);
                            mu_add(&mu, u->fixed, "shift", 0, 1, VI(u, DIR), VI(u, XPOS), VI(u, YPOS));
                        }
                    }
                }
                ml_free(&levelshift);
            }
        } else {
            for (int i = 0; i < still_moving.count; i++) {
                MovingUnit *d = &still_moving.items[i];
                if (d->unitid != 2) {
                    Unit *u = MF_getunit(d->unitid);
                    mu_add(&mu, d->unitid, d->reason, d->state, d->moves, VI(u, DIR), VI(u, XPOS), VI(u, YPOS));
                } else {
                    mu_add(&mu, d->unitid, d->reason, d->state, d->moves, d->dir, -1, -1);
                }
            }
            still_moving.count = 0;
        }

        /* expand EMPTY into one entry per empty tile */
        int unitcount = mu.count;
        for (int i = 0; i < unitcount; i++) {
            MovingUnit d = mu.items[i];
            if (d.unitid == 2 && d.xpos == -1 && d.ypos == -1) {
                IntList pos = {0};
                getemptytiles(&pos);
                for (int a = 0; a < pos.count; a++)
                    mu_add(&mu, 2, d.reason, d.state, d.moves, d.dir, pos.data[a] % roomsizex, pos.data[a] / roomsizex);
                il_free(&pos);
            }
        }

        bool done = false;
        int state = 0;

        while (!done && !abort_all) {
            int smallest_state = 99;
            IntList delete_mu = {0};

            for (int i = 0; i < mu.count && !abort_all; i++) {
                MovingUnit *data = &mu.items[i];
                bool solved = false;
                if (data->state < smallest_state) smallest_state = data->state;
                if (data->unitid == 0) solved = true;

                if (data->state == state && data->moves > 0 && data->unitid != 0) {
                    int dir, x = data->xpos, y = data->ypos;
                    const char *name;
                    if (data->unitid != 2) {
                        Unit *u = MF_getunit(data->unitid);
                        dir = VI(u, DIR);
                        name = getname(u);
                        x = VI(u, XPOS); y = VI(u, YPOS);
                    } else {
                        dir = data->dir;
                        name = "empty";
                    }

                    if (x != -1 && y != -1) {
                        int result = -1;
                        bool ismove = streq(data->reason, "move"), ischill = streq(data->reason, "chill");

                        if (state == 0) {
                            if (ischill) {
                                dir = rnd(0, 3);
                                if (data->unitid != 2) updatedir(data->unitid, dir);
                            }
                            if (ismove && data->unitid == 2) dir = rnd(0, 3);
                        } else if (state == 3 && (ismove || ischill)) {
                            dir = rotate(dir);
                            if (data->unitid != 2) updatedir(data->unitid, dir);
                        }

                        int ox = ndirs[dir][0], oy = ndirs[dir][1];
                        IntList pushobslist = {0};
                        CheckResult obs = {0}, pull = {0};
                        check(data->unitid, x, y, dir, false, data->reason, &obs);
                        check(data->unitid, x, y, dir, true, data->reason, &pull);
                        bool swap = hasfeature(name, "is", "swap", data->unitid, x, y);

                        for (int c = 0; c < obs.result.count; c++) {
                            int o = obs.result.data[c];
                            if (o == 0) {
                                result = imax(result, 0);
                            } else if (o == -1) {
                                result = imax(result, 2);
                                if (level_rule_active("push")) levelpush = dir;
                            } else if (!swap) {
                                if (obs.results.count == 0) o = 0;
                                if (o == 1) {
                                    int thisobs = obs.results.data[c];
                                    bool solid = true;
                                    for (int f = 0; f < obs.specials.count; f++)
                                        if (obs.specials.items[f].id == thisobs && streq(obs.specials.items[f].reason, "weak")) {
                                            solid = false;
                                            result = imax(result, 0);
                                        }
                                    if (solid) {
                                        if (state < 2) data->state = imax(data->state, 2);
                                        result = imax(result, 2);
                                    }
                                } else {
                                    if (state < 1) data->state = imax(data->state, 1);
                                    else il_push(&pushobslist, o);
                                    result = imax(result, 1);
                                }
                            } else {
                                result = imax(result, 0);
                            }
                        }

                        bool result_check = false;
                        while (!result_check && !solved) {
                            if (result == 0) {
                                if (state > 0)
                                    for (int j = 0; j < mu.count; j++) if (mu.items[j].state >= 2) mu.items[j].state = 0;

                                movelist_push(data->unitid, ox, oy, dir, &obs.specials);

                                IntList swapped = {0};
                                if (swap)
                                    for (int a = 0; a < obs.results.count; a++) {
                                        int b = obs.results.data[a];
                                        if (b != -1 && b != 2 && b != 0) { addaction_update(b, x, y, -1); il_push(&swapped, b); }
                                    }
                                IntList swaps = {0};
                                if (findfeatureat(NULL, "is", "swap", x + ox, y + oy, &swaps))
                                    for (int a = 0; a < swaps.count; a++)
                                        if (!il_contains(&swapped, swaps.data[a])) addaction_update(swaps.data[a], x, y, -1);
                                il_free(&swaps); il_free(&swapped);

                                IntList finalpullobs = {0};
                                for (int c = 0; c < pull.result.count; c++) {
                                    int pobs = pull.result.data[c];
                                    if (pobs < -1 || pobs > 1) {
                                        int paobs = pull.results.data[c];
                                        if (trypush(paobs, ox, oy, dir, true, x, y, data->reason, data->unitid) == 0)
                                            il_push(&finalpullobs, paobs);
                                    } else if (pobs == -1) {
                                        if (level_rule_active("pull")) levelpull = dir;
                                    }
                                }
                                for (int c = 0; c < finalpullobs.count; c++)
                                    dopush(finalpullobs.data[c], ox, oy, dir, true, x, y, data->reason, data->unitid);
                                il_free(&finalpullobs);
                                solved = true;
                            } else if (result == 1) {
                                if (state < 1) {
                                    data->state = imax(data->state, 1);
                                    result_check = true;
                                } else {
                                    IntList finalpushobs = {0};
                                    for (int c = 0; c < pushobslist.count && !abort_all; c++) {
                                        int hm = trypush(pushobslist.data[c], ox, oy, dir, false, x, y, data->reason, 0);
                                        if (hm == 0) il_push(&finalpushobs, pushobslist.data[c]);
                                        else if (hm == 1 || hm == -1) result = imax(result, 2);
                                        else { MF_alert("HOO HAH"); abort_all = true; }
                                    }
                                    if (!abort_all && result == 1) {
                                        for (int c = 0; c < finalpushobs.count; c++)
                                            dopush(finalpushobs.data[c], ox, oy, dir, false, x, y, data->reason, 0);
                                        result = 0;
                                    }
                                    il_free(&finalpushobs);
                                    if (abort_all) break;
                                }
                            } else if (result == 2) {
                                if (state < 2) { data->state = imax(data->state, 2); result_check = true; }
                                else if (state < 3) { data->state = imax(data->state, 3); result_check = true; }
                                else if ((ismove || ischill) && state < 4) { data->state = imax(data->state, 4); result_check = true; }
                                else {
                                    if (hasfeature(name, "is", "weak", data->unitid, x, y)) {
                                        delete_unit(data->unitid, x, y, false);
                                        generaldata->values[SHAKE] = 3;
                                        const char *sound;
                                        double pmult = checkeffecthistory("weak", &sound, NULL);
                                        MF_particles("destroy", x, y, 5 * pmult, 0, 3, 1, 1);
                                        setsoundname("removal", 1, sound);
                                        data->moves = 1;
                                    }
                                    solved = true;
                                }
                            } else {
                                result_check = true;
                            }
                        }

                        il_free(&pushobslist);
                        cr_free(&obs); cr_free(&pull);
                    } else {
                        solved = true;
                    }
                }

                if (solved && !abort_all) {
                    data->moves--;
                    data->state = 10;
                    if (data->moves > 0 && (data->unitid != 2 || (data->xpos == -1 && data->ypos == -1)))
                        mu_add(&still_moving, data->unitid, data->reason, data->state, data->moves, data->dir, data->xpos, data->ypos);
                    il_push(&delete_mu, i);
                }
            }

            for (int d = delete_mu.count - 1; d >= 0; d--) {
                int at = delete_mu.data[d];
                memmove(&mu.items[at], &mu.items[at + 1], (size_t)(mu.count - at - 1) * sizeof(MovingUnit));
                mu.count--;
            }
            il_free(&delete_mu);

            if (abort_all) break;

            for (int i = 0; i < movelist.count; i++) {
                MoveEntry *e = &movelist.items[i];
                move(e->unitid, e->ox, e->oy, e->dir, &e->specials, false, false);
            }
            movelist_clear();

            if (smallest_state > state) state++;
            else state = smallest_state;

            if (mu.count == 0) { doupdate(); done = true; }
        }

        free(mu.items);
        finaltake = still_moving.count > 0;
        if (!finaltake) take++;
    }

    free(still_moving.items);
    if (abort_all) return;   /* Lua: `return` on "HOO HAH" */

    if (levelpush >= 0) {
        int ox = ndirs[levelpush][0], oy = ndirs[levelpush][1];
        mapdir = levelpush;
        undo_levelupdate(Xoffset, Yoffset, Xoffset + ox * tilesize, Yoffset + oy * tilesize, mapdir, levelpush);
        MF_scrollroom(ox * tilesize, oy * tilesize);
        updateundo = true;
    }
    if (levelpull >= 0) {
        int ox = ndirs[levelpull][0], oy = ndirs[levelpull][1];
        mapdir = levelpush;   /* sic: the Lua assigns levelpush here */
        undo_levelupdate(Xoffset, Yoffset, Xoffset + ox * tilesize, Yoffset + oy * tilesize, mapdir, levelpull);
        MF_scrollroom(ox * tilesize, oy * tilesize);
        updateundo = true;
    }

    doupdate();
    code();
    conversion(false);
    doupdate();
    code();
    moveblock();

    MF_mapcursor(ndirs[dir_][0], ndirs[dir_][1], dir_);
}

static void check(int unitid, int x, int y, int dir, bool pulling, const char *reason, CheckResult *out) {
    int dir_ = pulling ? rotate(dir) : dir;
    int ox = ndirs[dir_][0], oy = ndirs[dir_][1];

    bool emptystop = hasfeature("empty", "is", "stop", 2, x + ox, y + oy);
    bool emptypush = hasfeature("empty", "is", "push", 2, x + ox, y + oy);
    bool emptypull = hasfeature("empty", "is", "pull", 2, x + ox, y + oy);
    bool emptyswap = hasfeature("empty", "is", "swap", 2, x + ox, y + oy);

    const char *name = (unitid != 2) ? getname(MF_getunit(unitid)) : "empty";

    const char *lockpartner = "";
    bool open = hasfeature(name, "is", "open", unitid, x, y);
    bool shut = hasfeature(name, "is", "shut", unitid, x, y);
    bool eat  = hasfeature(name, "eat", NULL, unitid, x, y);
    if (open) lockpartner = "shut";
    else if (shut) lockpartner = "open";

    IntList obs = {0};
    findobstacle(x + ox, y + oy, &obs);

    if (obs.count > 0) {
        for (int i = 0; i < obs.count; i++) {
            int id = obs.data[i];
            if (id == -1) { il_push(&out->result, -1); il_push(&out->results, -1); continue; }

            Unit *obsunit = MF_getunit(id);
            const char *obsname = getname(obsunit);
            bool valid = true;
            int localresult = 0;

            PendingUpdate pu[32];
            int npu = findupdate(id, pu, 32);
            for (int a = 0; a < npu; a++) {
                int nx = pu[a].x, ny = pu[a].y;
                if ((nx != x && ny != y) && streq(reason, "shift") && !pulling) valid = false;
                if ((nx == x && ny == y + oy * 2) || (ny == y && nx == x + ox * 2)) valid = false;
            }

            if (lockpartner[0] && !pulling) {
                bool partner = hasfeature(obsname, "is", lockpartner, id, 0, 0);
                if (partner && (!issafe(id, 0, 0) || !issafe(unitid, 0, 0)) && floating(id, unitid)) {
                    valid = false;
                    spl_add(&out->specials, id, "lock");
                }
            }

            if (eat && !pulling && hasfeature(name, "eat", obsname, unitid, 0, 0) && !issafe(id, 0, 0)) {
                valid = false;
                spl_add(&out->specials, id, "eat");
            }

            bool weak = hasfeature(obsname, "is", "weak", id, 0, 0);
            if (weak && !pulling && !issafe(id, 0, 0)) spl_add(&out->specials, id, "weak");

            bool added = false;
            if (valid) {
                bool isstop = hasfeature(obsname, "is", "stop", id, 0, 0);
                bool ispush = hasfeature(obsname, "is", "push", id, 0, 0);
                bool ispull = hasfeature(obsname, "is", "pull", id, 0, 0);
                bool isswap = hasfeature(obsname, "is", "swap", id, 0, 0);

                if (isstop && streq(obsname, "level") && !obsunit->visible) isstop = false;

                if (((isstop && !ispush && (!ispull || !pulling)) || (ispull && !pulling && !ispush)) && !isswap) {
                    if (!weak) {
                        il_push(&out->result, 1); il_push(&out->results, id);
                        localresult = 1;
                        added = true;
                    }
                }
                if (localresult != 1 && localresult != -1) {
                    if (ispush && !pulling && !isswap) { il_push(&out->result, id); il_push(&out->results, id); added = true; }
                    if (ispull && pulling)             { il_push(&out->result, id); il_push(&out->results, id); added = true; }
                }
            }
            if (!added) { il_push(&out->result, 0); il_push(&out->results, id); }
        }
    } else {
        int localresult = 0;
        bool valid = true;

        if (eat && !pulling && hasfeature(name, "eat", "empty", unitid, x + ox, y + oy) && !issafe(2, x + ox, y + oy)) {
            valid = false;
            spl_add(&out->specials, 2, "eat");
        }
        if (lockpartner[0] && !pulling) {
            bool partner = hasfeature("empty", "is", lockpartner, 2, x + ox, y + oy);
            if (partner && (!issafe(2, x + ox, y + oy) || !issafe(unitid, 0, 0))) {
                valid = false;
                spl_add(&out->specials, 2, "lock");
            }
        }
        if (hasfeature("empty", "is", "weak", 2, x + ox, y + oy) && !pulling && !issafe(2, x + ox, y + oy))
            spl_add(&out->specials, 2, "weak");

        bool added = false;
        if (valid && !emptyswap) {
            if (emptystop || (emptypull && !pulling)) {
                localresult = 1;
                il_push(&out->result, 1); il_push(&out->results, 2);
                added = true;
            }
            if (localresult != 1) {
                if (emptypush || (emptypull && pulling)) { il_push(&out->result, 2); il_push(&out->results, 2); }
                added = true;
            }
        }
        if (!added) { il_push(&out->result, 0); il_push(&out->results, 2); }
    }
    il_free(&obs);

    if (out->results.count == 0) {
        il_push(&out->result, 0);
        il_push(&out->results, 0);
    }
}

int trypush(int unitid, int ox, int oy, int dir, bool pulling, int x_, int y_, const char *reason, int pusherid) {
    int x, y;
    const char *name;
    if (unitid != 2) {
        Unit *u = MF_getunit(unitid);
        x = VI(u, XPOS); y = VI(u, YPOS);
        name = getname(u);
    } else {
        x = x_; y = y_;
        name = "empty";
    }

    if (hasfeature(name, "is", "weak", unitid, x_, y_) && !pulling) return 0;

    CheckResult c = {0};
    check(unitid, x, y, dir, false, reason, &c);
    int result = 0;

    for (int i = 0; i < c.result.count; i++) {
        int hm = c.result.data[i];
        for (;;) {
            if (hm == 0) { result = imax(0, result); break; }
            if (hm == 1 || hm == -1) {
                if (!pulling || c.results.data[i] != pusherid) result = imax(1, result);
                break;
            }
            if (!pulling) hm = trypush(hm, ox, oy, dir, pulling, x + ox, y + oy, reason, unitid);
            else break;
        }
    }
    cr_free(&c);
    return result;
}

int dopush(int unitid, int ox, int oy, int dir, bool pulling, int x_, int y_, const char *reason, int pusherid) {
    int x, y;
    const char *name;
    bool pushsound = false;

    if (unitid != 2) {
        Unit *u = MF_getunit(unitid);
        x = VI(u, XPOS); y = VI(u, YPOS);
        name = getname(u);
    } else {
        x = x_; y = y_;
        name = "empty";
    }

    IntList swaps = {0};
    if (findfeatureat(NULL, "is", "swap", x + ox, y + oy, &swaps) && (unitid != 2 || !pulling))
        for (int a = 0; a < swaps.count; a++) {
            int b = swaps.data[a];
            if (pulling && b == pusherid) continue;
            PendingUpdate pu[1];
            if (findupdate(b, pu, 1) == 0) addaction_update(b, x, y, -1);
        }
    il_free(&swaps);

    if (pulling && hasfeature(name, "is", "swap", unitid, x, y)) {
        IntList swapthese = {0};
        findallhere(x + ox, y + oy, 0, false, &swapthese);
        for (int a = 0; a < swapthese.count; a++) {
            PendingUpdate pu[1];
            if (findupdate(swapthese.data[a], pu, 1) == 0) {
                addaction_update(swapthese.data[a], x, y, -1);
                pushsound = true;
            }
        }
        il_free(&swapthese);
    }

    int hm = 0, result = 0;
    CheckResult c = {0}, pc = {0};
    check(unitid, x, y, dir, false, reason, &c);
    check(unitid, x, y, dir, true, reason, &pc);
    bool weak = hasfeature(name, "is", "weak", unitid, x_, y_);

    for (int i = 0; i < c.result.count; i++) {
        int obs = c.result.data[i];
        bool notpusher = !pulling || c.results.data[i] != pusherid;
        if (obs == 0) result = imax(0, result);
        else if (obs == 1 || obs == -1) result = notpusher ? imax(2, result) : imax(0, result);
        else result = notpusher ? imax(1, result) : imax(0, result);
    }

    bool finaldone = false;
    while (!finaldone) {
        if (result == 0) {
            movelist_push(unitid, ox, oy, dir, &c.specials);
            pushsound = true;
            finaldone = true;
            hm = 0;

            if (!pulling)
                for (int i = 0; i < pc.result.count; i++) {
                    int obs = pc.result.data[i];
                    if (obs < -1 || obs > 1) {
                        if (obs != 2) { movelist_push(obs, ox, oy, dir, &pc.specials); pushsound = true; }
                        hm = dopush(obs, ox, oy, dir, true, x - ox, y - oy, reason, unitid);
                    }
                }
        } else if (result == 1) {
            for (int i = 0; i < c.result.count; i++) {
                int v = c.result.data[i];
                if (v != -1 && v != 0 && v != 1 && (!pulling || c.results.data[i] != pusherid))
                    hm = dopush(v, ox, oy, dir, false, x + ox, y + oy, reason, unitid);
            }
            result = (hm == 0) ? 0 : 2;
        } else {
            hm = 1;
            if (weak) {
                delete_unit(unitid, x, y, false);
                const char *sound;
                double pmult = checkeffecthistory("weak", &sound, NULL);
                setsoundname("removal", 1, sound);
                generaldata->values[SHAKE] = 3;
                MF_particles("destroy", x, y, 5 * pmult, 0, 3, 1, 1);
                result = 0;
                hm = 0;
            }
            finaldone = true;
        }
    }

    if (pulling) {
        CheckResult p2 = {0};
        check(unitid, x, y, dir, pulling, reason, &p2);
        hm = 0;
        for (int i = 0; i < p2.result.count; i++) {
            int obs = p2.result.data[i];
            if (obs < -1 || obs > 1) {
                if (obs != 2) { movelist_push(obs, ox, oy, dir, &p2.specials); pushsound = true; }
                hm = dopush(obs, ox, oy, dir, pulling, x - ox, y - oy, reason, unitid);
            }
        }
        cr_free(&p2);
    }

    if (pushsound && generaldata2->strings[TURNSOUND][0] == 0) setsoundname("turn", 5, NULL);

    cr_free(&c);
    cr_free(&pc);
    return hm;
}

bool move(int unitid, int ox, int oy, int dir, const SpecialList *specials, bool instant, bool simulate) {
    if (unitid == 2) return false;

    Unit *unit = MF_getunit(unitid);
    int x = VI(unit, XPOS), y = VI(unit, YPOS);
    bool gone = false;

    for (int i = 0; specials && i < specials->count && !gone; i++) {
        int b = specials->items[i].id;
        const char *reason = specials->items[i].reason;
        bool dodge = false;
        int bx, by;

        if (b != 2) {
            Unit *bunit = MF_getunit(b);
            bx = VI(bunit, XPOS); by = VI(bunit, YPOS);
            if (bx != x + ox || by != y + oy) {
                dodge = true;
            } else {
                for (int c = 0; c < movelist.count; c++)
                    /* sic: the Lua compares movelist offsets with absolute coordinates */
                    if (movelist.items[c].unitid == b && (movelist.items[c].ox != x + ox || movelist.items[c].oy != y + oy))
                        dodge = true;
            }
        } else {
            bx = x + ox; by = y + oy;
        }

        if (dodge) continue;

        if (streq(reason, "lock")) {
            bool unlocked = false, valid = true;
            const char *soundshort = "";
            if (b != 2 && MF_getunit(b)->flags[DEAD]) valid = false;
            if (unit->flags[DEAD]) valid = false;

            if (valid) {
                bool effect1 = false, effect2 = false;
                if (!issafe(b, bx, by)) { delete_unit(b, bx, by, false); unlocked = true; effect1 = true; }
                if (!issafe(unitid, 0, 0)) { delete_unit(unitid, x, y, false); unlocked = true; gone = true; effect2 = true; }
                if (effect1 || effect2) checkeffecthistory("unlock", &soundshort, NULL);
                /* sic: the Lua shadows pmult, so particle counts stay at 15 * 1.0 */
                if (effect1) { MF_particles("unlock", bx, by, 15, 2, 4, 1, 1); generaldata->values[SHAKE] = 8; }
                if (effect2) { MF_particles("unlock", x, y, 15, 2, 4, 1, 1); generaldata->values[SHAKE] = 8; }
            }
            if (unlocked) setsoundname("turn", 7, soundshort);
        } else if (streq(reason, "eat")) {
            const char *sound;
            double pmult = checkeffecthistory("eat", &sound, NULL);
            MF_particles("eat", bx, by, 10 * pmult, 0, 3, 1, 1);
            generaldata->values[SHAKE] = 3;
            delete_unit(b, bx, by, false);
            setsoundname("removal", 1, sound);
        }
        /* "weak": no-op in the Lua (code commented out) */
    }

    if (!gone && !simulate) {
        if (instant) {
            update(unitid, x + ox, y + oy, dir);
            babalog("Instant movement on %d", unitid);
        } else {
            addaction_update(unitid, x + ox, y + oy, dir);
        }

        if (unit->visible) {
            int effectid = MF_effectcreate("effect_bling");
            Unit *effect = MF_getunit(effectid);
            int midx = roomsizex / 2, midy = roomsizey / 2;
            double mx = x - midx, my = y - midy;
            int c1, c2;
            getcolour(unitid, NULL, &c1, &c2);
            MF_setcolour(effectid, c1, c2);

            double xvel = (ox != 0) ? -(ox > 0 ? 1 : -1) : 0;
            double yvel = (oy != 0) ? -(oy > 0 ? 1 : -1) : 0;
            double dx = mx + 0.5, dy = my + 0.75, dxvel = xvel, dyvel = yvel;
            int rot = VI(generaldata2, ROOMROTATION);

            if (rot == 90)       { dx = my + 0.75;  dy = -mx - 0.5;  dxvel = yvel;  dyvel = -xvel; }
            else if (rot == 180) { dx = -mx - 0.5;  dy = -my - 0.75; dxvel = -xvel; dyvel = -yvel; }
            else if (rot == 270) { dx = -my - 0.75; dy = mx + 0.5;   dxvel = -yvel; dyvel = xvel; }

            double zoom = generaldata2->values[ZOOM], tm = spritedata->values[TILEMULT];
            effect->values[ONLINE] = 3;
            effect->values[XPOS] = Xoffset + (midx + dx * zoom) * tilesize * tm;
            effect->values[YPOS] = Yoffset + (midy + dy * zoom) * tilesize * tm;
            effect->scaleX = zoom * tm;
            effect->scaleY = zoom * tm;
            effect->values[XVEL] = dxvel * rnd(10, 30) * 0.1 * tm * zoom;
            effect->values[YVEL] = dyvel * rnd(10, 30) * 0.1 * tm * zoom;

            if (VI(unit, TILING) == 2) unit->values[VISUALDIR] = (VI(unit, VISUALDIR) + 1 + 4) % 4;
        }
    }
    return gone;
}
/* public wrapper around the static check(), used by fallblock() in blocks.c */
void check_public(int unitid, int x, int y, int dir, bool pulling, const char *reason,
                  IntList *result, IntList *results, SpecialList *specials) {
    CheckResult c = {0};
    check(unitid, x, y, dir, pulling, reason, &c);
    *result = c.result;
    *results = c.results;
    *specials = c.specials;
}
