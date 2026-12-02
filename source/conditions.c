#include <string.h>
#include "baba.h"

#define MAXSEEN 64
typedef struct { const char *v[MAXSEEN]; int n; } Seen;

static bool seen_has(const Seen *s, const char *b) {
    for (int i = 0; i < s->n; i++) if (streq(s->v[i], b)) return true;
    return false;
}
static void seen_add(Seen *s, const char *b) {
    if (!seen_has(s, b) && s->n < MAXSEEN) s->v[s->n++] = b;
}

/* True if any unit named b (other than `exclude`) is on tileid. */
static bool tile_has_name(int tileid, const char *b, int exclude) {
    IntList *t = tile_at(tileid);
    if (!t) return false;
    for (int i = 0; i < t->count; i++) {
        int d = t->data[i];
        if (d != exclude && streq(getname(MF_getunit(d)), b)) return true;
    }
    return false;
}

static bool tile_is_empty(int tileid) {
    IntList *t = tile_at(tileid);
    return !t || t->count == 0;
}

static bool surrounds_has(const Surrounds *s, const char *b, bool all_dirs) {
    for (int k = all_dirs ? 0 : SUR_O; k < SUR_COUNT; k++)
        if (sl_contains(&s->d[k], b)) return true;
    return false;
}

static bool any_empty_tiles(void) {
    IntList e = {0};
    findempty(&e);
    bool r = e.count > 0;
    il_free(&e);
    return r;
}

/* Level "on"/"near": does b exist in the level or its surroundings? */
static bool level_has(const char *b, const Surrounds *s, bool all_dirs) {
    bool ulist = false;
    if (!streq(b, "empty") && !streq(b, "level")) {
        IntList *ul = sm_get(&unitlists, b);
        if (ul && ul->count > 0) ulist = true;
    } else if (streq(b, "empty")) {
        ulist = any_empty_tiles();  /* Lua had #findempty (a bug); fixed */
    }
    if (!streq(b, "text") && !ulist && surrounds_has(s, b, all_dirs)) ulist = true;
    return ulist || streq(b, "text");
}

/* Level "not on"/"not near": should the condition fail? */
static bool level_blocks(const char *b, const Surrounds *s, bool all_dirs) {
    if (!streq(b, "empty") && !streq(b, "level") && !streq(b, "text")) {
        IntList *ul = sm_get(&unitlists, b);
        if (ul && ul->count > 0) return true;
    } else if (streq(b, "empty")) {
        if (any_empty_tiles()) return true;
    } else if (streq(b, "text")) {
        return true;
    }
    return surrounds_has(s, b, all_dirs);
}

static bool dir_word_matches(const char *b, int dir) {
    return (streq(b, "right") && dir == 0) || (streq(b, "up") && dir == 1) ||
           (streq(b, "left") && dir == 2) || (streq(b, "down") && dir == 3);
}

/* unitid: 0 = bug, 1 = level, 2 = empty (x_, y_ used), otherwise a unit */
bool testcond(const CondList *conds, int unitid, int x_, int y_) {
    bool result = true;
    int x = 0, y = 0, dir = 4;
    const char *name = "";
    Surrounds surrounds;
    memset(&surrounds, 0, sizeof surrounds);

    if (unitid != 2 && unitid != 0 && unitid != 1) {
        Unit *unit = MF_getunit(unitid);
        x = VI(unit, XPOS);
        y = VI(unit, YPOS);
        dir = VI(unit, DIR);
        name = getname(unit);
    } else if (unitid == 2) {
        x = x_; y = y_;
        name = "empty";
    } else if (unitid == 1) {
        name = "level";
        parsesurrounds(&surrounds);
        dir = surrounds.dir;
    }
    if (unitid == 0) MF_print("WARNING!! Unitid is zero!!");
    if (dir < 0 || dir > 4) dir = 4;

    if (conds == NULL) return result;
    if (conds->blocked) { surrounds_free(&surrounds); return false; }
    if (conds->count == 0) { surrounds_free(&surrounds); return result; }

    bool valid = false;
    const char *condtype = "";

    for (int ci = 0; ci < conds->count; ci++) {
        const Cond *cond = &conds->items[ci];
        const StrList *params = &cond->params;
        static const StrList EMPTY_SL = {0};
        const StrList *extras = &EMPTY_SL;
        condtype = cond->name;

        const char *isnot = condtype;
        if (strncmp(condtype, "not", 3) == 0) isnot = strlen(condtype) >= 4 ? condtype + 4 : "";

        if (!streq(condtype, "never")) {
            CondData *cd = sm_get(&conditions, isnot);
            if (cd && cd->argextra.count > 0) extras = &cd->argextra;
        }

        Seen seen = {0};
        int allfound = 0;

        if (streq(condtype, "never")) {
            result = false;
            valid = true;
        }
        else if (streq(condtype, "on")) {
            valid = true;
            int tileid = x + y * roomsizex;
            if (params->count == 0) MF_print("no parameters given!");

            for (int a = 0; a < params->count; a++) {
                const char *b = params->data[a];
                if (unitid != 1) {
                    if (!streq(b, "empty") && !streq(b, "level")) {
                        if (!tile_at(tileid))
                            babalog("unitmap is nil at %d, %d (%d)!", x, y, unitid);
                        else if (tile_has_name(tileid, b, unitid) && !seen_has(&seen, b)) {
                            seen_add(&seen, b); allfound++;
                        }
                    } else if (streq(b, "empty")) {
                        result = false;
                    } else {
                        seen_add(&seen, b); allfound++;
                    }
                } else if (level_has(b, &surrounds, false) && !seen_has(&seen, b)) {
                    seen_add(&seen, b); allfound++;
                }
            }
            if (allfound != params->count) result = false;
        }
        else if (streq(condtype, "not on")) {
            valid = true;
            int tileid = x + y * roomsizex;
            if (params->count == 0) MF_print("no parameters given!");

            for (int a = 0; a < params->count; a++) {
                const char *b = params->data[a];
                if (unitid != 1) {
                    if (!streq(b, "empty") && !streq(b, "level")) {
                        if (tile_has_name(tileid, b, unitid)) result = false;
                    } else if (streq(b, "empty")) {
                        if (tile_is_empty(tileid)) result = false;
                    } else {
                        result = false;
                    }
                } else if (level_blocks(b, &surrounds, false)) {
                    result = false;
                }
            }
        }
        else if (streq(condtype, "facing")) {
            valid = true;
            int tileid = (x + ndirs[dir][0]) + (y + ndirs[dir][1]) * roomsizex;
            if (params->count == 0) MF_print("no parameters given!");

            if (params->count > 0) {
                if (!streq(name, "empty")) {
                    for (int a = 0; a < params->count; a++) {
                        const char *b = params->data[a];
                        if (unitid != 1) {
                            if (!streq(b, "empty") && !streq(b, "level")) {
                                if (!stringintable(b, extras)) {
                                    if (tile_has_name(tileid, b, unitid) && !seen_has(&seen, b)) {
                                        seen_add(&seen, b); allfound++;
                                    }
                                } else if (dir_word_matches(b, dir)) {
                                    seen_add(&seen, b); allfound++;
                                }
                            } else if (streq(b, "empty")) {
                                if (tile_is_empty(tileid) && !seen_has(&seen, b)) {
                                    seen_add(&seen, b); allfound++;
                                }
                            } else {
                                seen_add(&seen, b); allfound++;
                            }
                        } else if (dir < 4 && sl_contains(&surrounds.d[dir], b) && !seen_has(&seen, b)) {
                            seen_add(&seen, b); allfound++;
                        }
                    }
                } else {
                    result = false;
                }
            }
            if (allfound != params->count) result = false;
        }
        else if (streq(condtype, "not facing")) {
            valid = true;
            int tileid = (x + ndirs[dir][0]) + (y + ndirs[dir][1]) * roomsizex;
            if (params->count == 0) MF_print("no parameters given!");

            if (params->count > 0) {
                if (!streq(name, "empty")) {
                    for (int a = 0; a < params->count; a++) {
                        const char *b = params->data[a];
                        if (unitid != 1) {
                            if (!streq(b, "empty") && !streq(b, "level")) {
                                if (!stringintable(b, extras)) {
                                    if (tile_has_name(tileid, b, unitid)) result = false;
                                } else if (dir_word_matches(b, dir)) {
                                    result = false;
                                }
                            } else if (streq(b, "empty")) {
                                if (tile_is_empty(tileid)) result = false;
                            } else {
                                result = false;
                            }
                        } else if (dir < 4 && sl_contains(&surrounds.d[dir], b)) {
                            /* Lua read an undefined global 'alreadyfound' here (crash); dropped */
                            result = false;
                        }
                    }
                } else {
                    result = false;
                }
            }
        }
        else if (streq(condtype, "near")) {
            valid = true;
            if (params->count == 0) MF_print("no parameters given!");

            for (int a = 0; a < params->count; a++) {
                const char *b = params->data[a];
                if (unitid != 1) {
                    if (!streq(b, "level")) {
                        for (int g = -1; g <= 1; g++)
                            for (int h = -1; h <= 1; h++) {
                                int tileid = (x + g) + (y + h) * roomsizex;
                                if (!streq(b, "empty")) {
                                    if (tile_has_name(tileid, b, unitid) && !seen_has(&seen, b)) {
                                        seen_add(&seen, b); allfound++;
                                    }
                                } else {
                                    /* Faithful to the Lua: ">1" and no dedupe, so allfound
                                       can exceed #params. Likely an upstream bug. */
                                    IntList *t = tile_at(tileid);
                                    if (!(t && t->count > 1)) { seen_add(&seen, b); allfound++; }
                                }
                            }
                    } else {
                        seen_add(&seen, b); allfound++;
                    }
                } else if (level_has(b, &surrounds, true) && !seen_has(&seen, b)) {
                    seen_add(&seen, b); allfound++;
                }
            }
            if (allfound != params->count) result = false;
        }
        else if (streq(condtype, "not near")) {
            valid = true;
            if (params->count == 0) MF_print("no parameters given!");

            for (int a = 0; a < params->count; a++) {
                const char *b = params->data[a];
                if (unitid != 1) {
                    if (!streq(b, "level")) {
                        for (int g = -1; g <= 1; g++)
                            for (int h = -1; h <= 1; h++) {
                                int tileid = (x + g) + (y + h) * roomsizex;
                                if (!streq(b, "empty")) {
                                    /* the Lua does not exclude the unit itself here */
                                    if (tile_has_name(tileid, b, 0)) result = false;
                                } else {
                                    IntList *t = tile_at(tileid);
                                    if (!(t && t->count > 1)) result = false;
                                }
                            }
                    } else {
                        result = false;
                    }
                } else if (level_blocks(b, &surrounds, true)) {
                    result = false;
                }
            }
        }
        else if (streq(condtype, "lonely")) {
            valid = true;
            if (unitid != 1) {
                IntList *t = tile_at(x + y * roomsizex);
                if (t)
                    for (int i = 0; i < t->count; i++)
                        if (t->data[i] != unitid) result = false;
            } else {
                result = false;
            }
        }
        else if (streq(condtype, "not lonely")) {
            valid = true;
            if (unitid != 1) {
                IntList *t = tile_at(x + y * roomsizex);
                if (t && t->count == 1) result = false;
            } else if (surrounds.d[SUR_O].count > 0) {
                result = false;
            }
        }
    }

    if (!valid) {
        babalog("invalid condition: %s", condtype);
        result = true;
    }

    surrounds_free(&surrounds);
    return result;
}