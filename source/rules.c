#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "baba.h"

RuleList visualfeatures;
IntList  ruleids;

/* From values.lua (not provided): right, down, left, up. Verify against your copy. */
const int dirs[5][2] = { {1, 0}, {0, 1}, {-1, 0}, {0, -1}, {0, 0} };

/* ================= generic helpers ================= */
typedef struct { char *s; int len, cap; } StrBuf;
static void sb_cat(StrBuf *b, const char *t) {
    int n = (int)strlen(t);
    if (b->len + n + 1 > b->cap) {
        b->cap = (b->len + n + 1) * 2;
        b->s = realloc(b->s, (size_t)b->cap);
    }
    memcpy(b->s + b->len, t, (size_t)n + 1);
    b->len += n;
}
static void sb_set(StrBuf *b, const char *t) { b->len = 0; if (b->s) b->s[0] = 0; sb_cat(b, t); }
static void sb_free(StrBuf *b) { free(b->s); b->s = NULL; b->len = b->cap = 0; }

static const char *after_not(const char *s) {          /* Lua string.sub(s, 5) */
    return strlen(s) >= 4 ? s + 4 : "";
}
static bool starts_not(const char *s) { return strncmp(s, "not", 3) == 0; }

/* ================= conds / ids ================= */
void cl_push(CondList *cl, const char *name, const StrList *params) {
    Cond c;
    memset(&c, 0, sizeof c);
    snprintf(c.name, STRLEN, "%s", name);
    if (params) for (int i = 0; i < params->count; i++) sl_push(&c.params, params->data[i]);
    PUSH(cl, c);
}
void cl_copy(CondList *dst, const CondList *src) {
    memset(dst, 0, sizeof *dst);
    if (!src) return;
    dst->blocked = src->blocked;
    cl_append(dst, src);
}
void cl_append(CondList *dst, const CondList *src) {
    for (int i = 0; i < src->count; i++) cl_push(dst, src->items[i].name, &src->items[i].params);
}
static void cl_remove_at(CondList *cl, int i) {
    sl_free(&cl->items[i].params);
    memmove(&cl->items[i], &cl->items[i + 1], (size_t)(cl->count - i - 1) * sizeof(Cond));
    cl->count--;
}
void cl_free(CondList *cl) {
    for (int i = 0; i < cl->count; i++) sl_free(&cl->items[i].params);
    free(cl->items);
    memset(cl, 0, sizeof *cl);
}

void ids_push_copy(IdGroups *g, const IntList *src) {
    IntList c = {0};
    if (src) il_append(&c, src);
    PUSH(g, c);
}
void ids_copy(IdGroups *dst, const IdGroups *src) {
    memset(dst, 0, sizeof *dst);
    if (src) for (int i = 0; i < src->count; i++) ids_push_copy(dst, &src->items[i]);
}
void ids_free(IdGroups *g) {
    for (int i = 0; i < g->count; i++) il_free(&g->items[i]);
    free(g->items);
    memset(g, 0, sizeof *g);
}

void wordunits_clear(WordUnitList *l) {
    for (int i = 0; i < l->count; i++) cl_free(&l->items[i].conds);
    free(l->items);
    memset(l, 0, sizeof *l);
}

/* ================= rule storage ================= */
static Rule *rule_new(const char *t, const char *v, const char *e,
                      const CondList *conds, const IdGroups *ids) {
    Rule *r = calloc(1, sizeof *r);
    snprintf(r->base.target, STRLEN, "%s", t);
    snprintf(r->base.verb,   STRLEN, "%s", v);
    snprintf(r->base.effect, STRLEN, "%s", e);
    cl_copy(&r->conds, conds);
    ids_copy(&r->ids, ids);
    return r;
}
static void rule_free(Rule *r) { cl_free(&r->conds); ids_free(&r->ids); free(r); }

Rule *copyrule(const Rule *r) {
    return rule_new(r->base.target, r->base.verb, r->base.effect, &r->conds, &r->ids);
}

static void rl_push(RuleList *l, Rule *r) { PUSH(l, r); }

static RuleList *index_list(const char *key) {
    RuleList *l = sm_get(&featureindex, key);
    if (!l) { l = calloc(1, sizeof *l); sm_set(&featureindex, key, l); }
    return l;
}

static void free_rulelist_shallow(void *p) { RuleList *l = p; free(l->items); free(l); }

void features_clear(void) {
    for (int i = 0; i < features.count; i++) rule_free(features.items[i]);
    free(features.items);
    memset(&features, 0, sizeof features);
    sm_clear(&featureindex, free_rulelist_shallow);
    for (int i = 0; i < visualfeatures.count; i++) rule_free(visualfeatures.items[i]);
    free(visualfeatures.items);
    memset(&visualfeatures, 0, sizeof visualfeatures);
}

static void add_builtin_rule(const char *t, const char *v, const char *e) {
    Rule *r = rule_new(t, v, e, NULL, NULL);
    rl_push(&features, r);
    rl_push(index_list(t), r);
    rl_push(index_list(e), r);
    rl_push(index_list(v), r);
}

bool comparerules(const BaseRule *a, const BaseRule *b) {
    return streq(a->target, b->target) && streq(a->verb, b->verb) && streq(a->effect, b->effect);
}

/* ================= word types used by docode ================= */
typedef struct { int unitid; int dir; } FirstWord;              /* dir: 1 = right, 2 = down */
typedef struct { FirstWord *items; int count, cap; } FirstWordList;
static void fw_push(FirstWordList *l, int id, int dir) { FirstWord f = { id, dir }; PUSH(l, f); }

typedef struct { char name[STRLEN]; int type; int id; } Word;
typedef struct { Word *items; int count, cap; } WordList;
typedef struct { WordList *items; int count, cap; } SentenceList;

typedef struct { char name[STRLEN]; int type; IntList ids; } FinalWord;
typedef struct { FinalWord *items; int count, cap; } FinalSentence;
typedef struct { FinalSentence *items; int count, cap; } FinalList;

static void fs_push(FinalSentence *s, const char *name, int type, const IntList *ids) {
    FinalWord w;
    snprintf(w.name, STRLEN, "%s", name);
    w.type = type;
    w.ids = (IntList){0};
    il_append(&w.ids, ids);
    PUSH(s, w);
}
static void fs_free(FinalSentence *s) {
    for (int i = 0; i < s->count; i++) il_free(&s->items[i].ids);
    free(s->items);
    memset(s, 0, sizeof *s);
}

/* ================= code() ================= */
static void docode(FirstWordList *firstwords);
static void findwordunits(WordUnitList *out, StrBuf *identifier);

void code(void) {
    if (updatecode != 1) return;

    MF_removeblockeffect(0);

    IntList checkthese = {0};
    StrBuf wordidentifier = {0};
    WordUnitList newwu = {0};

    findwordunits(&newwu, &wordidentifier);
    wordunits_clear(&wordunits);
    wordunits = newwu;

    for (int i = 0; i < wordunits.count; i++)
        if (testcond(&wordunits.items[i].conds, wordunits.items[i].unitid, 0, 0))
            il_push(&checkthese, wordunits.items[i].unitid);

    features_clear();
    add_builtin_rule("text", "is", "push");
    add_builtin_rule("level", "is", "stop");

    il_append(&checkthese, &codeunits);

    if (checkthese.count > 0) {
        FirstWordList firstwords = {0};
        int nt = roomsizex * roomsizey;
        bool *alreadyused = calloc((size_t)(nt > 0 ? nt : 1), sizeof(bool));

        for (int k = 0; k < checkthese.count; k++) {
            int unitid = checkthese.data[k];
            Unit *unit = MF_getunit(unitid);
            int tileid = VI(unit, XPOS) + VI(unit, YPOS) * roomsizex;
            bool inrange = tileid >= 0 && tileid < nt;

            setcolour(unitid, NULL);

            if (inrange && alreadyused[tileid]) continue;

            for (int i = 1; i <= 2; i++) {
                const int *drs = dirs[i + 1];    /* Lua dirs[i+2] */
                const int *ndrs = dirs[i - 1];   /* Lua dirs[i]   */
                IntList hm = {0}, hm2 = {0};
                codecheck(unitid, drs[0], drs[1], &hm);
                codecheck(unitid, ndrs[0], ndrs[1], &hm2);

                if (hm.count == 0 && hm2.count > 0) {
                    fw_push(&firstwords, unitid, i);
                    if (inrange) alreadyused[tileid] = true;
                }
                il_free(&hm); il_free(&hm2);
            }
        }
        free(alreadyused);

        docode(&firstwords);
        free(firstwords.items);

        grouprules();
        postrules();
        updatecode = 0;

        WordUnitList check = {0};
        StrBuf newidentifier = {0};
        findwordunits(&check, &newidentifier);
        bool changed = strcmp(newidentifier.s, wordidentifier.s) != 0;
        wordunits_clear(&check);
        sb_free(&newidentifier);

        if (changed) {
            updatecode = 1;
            code();
        } else {
            domaprotation();
        }
    }

    il_free(&checkthese);
    sb_free(&wordidentifier);
}

/* ================= findword ================= */
static void findword(const char *text, const char *tilename, char *name_out,
                     int *wtype, bool *found, bool *secondaryfound) {
    size_t tl = strlen(text), nl = strlen(tilename);
    char alttext[STRLEN * 4 + 8];
    snprintf(alttext, sizeof alttext, "text_%s", text);
    size_t al = strlen(alttext);

    const char *last2 = tl >= 2 ? text + tl - 2 : text;     /* string.sub(text, -2) */
    char textlast2[16];
    snprintf(textlast2, sizeof textlast2, "text_%s", last2);

    name_out[0] = 0;
    *wtype = -1;
    *found = false;
    *secondaryfound = false;

    if (tl > 0) {
        SMIter it = sm_iter(&unitreference);
        const char *i;
        while (sm_next(&it, &i, NULL)) {
            size_t il = strlen(i);
            if (tl > nl + 1 && il >= 2 && strncmp(i, last2, 2) == 0 && !streq(i, text))
                *secondaryfound = true;
            if (tl > nl + 1 && il >= 7 && strncmp(i, textlast2, 7) == 0 && !streq(i, alttext))
                *secondaryfound = true;
            if (il >= tl && strncmp(i, text, tl) == 0) *found = true;
            if (il >= al && strncmp(i, alttext, al) == 0) *found = true;
        }
    } else {
        *found = true;
    }

    if (tl > nl) {
        const char *realname = sm_get(&unitreference, text);
        if (!realname) realname = sm_get(&unitreference, alttext);

        if (realname) {
            TileData *td = sm_get(&tileslist, realname);
            if (td) {
                snprintf(name_out, STRLEN, "%s", td->name);
                *wtype = (td->type == UNSET_INT) ? 0 : td->type;
            }

            ChangeData *c = sm_get(&changes, realname);
            if (c) {
                if (c->name[0]) snprintf(name_out, STRLEN, "%s", c->name);
                if (c->type[0]) *wtype = atoi(c->type);
            }

            if (sm_get(&unitreference, text))
                sm_set(&objectlist, text, (void *)1);
            else if ((streq(text, "all") || streq(text, "empty")) && sm_get(&unitreference, alttext))
                sm_set(&objectlist, text, (void *)1);

            if (strncmp(name_out, "text_", 5) == 0)
                memmove(name_out, name_out + 5, strlen(name_out + 5) + 1);

            if (*wtype == 5) *wtype = -1;
        }
    }
}

/* ================= sentence -> rules (second half of docode) ================= */
typedef struct { char name[STRLEN]; int type; const IntList *ids; } GWord;
typedef struct { GWord *items; int count, cap; } GWList;
typedef struct { GWord head; GWList list; } GGroup;
typedef struct { GGroup *items; int count, cap; } GGroupList;
typedef struct { const IntList **items; int count, cap; } IdPtrList;

static const int ALLOW_0[]  = { 0 };
static const int ALLOW_02[] = { 0, 2 };

/* Returns false where the Lua did `return` out of docode (no operatortype). */
static bool sentence_to_rules(const FinalSentence *sentence, int dir, FirstWordList *firstwords) {
    GWList objects = {0};
    GGroupList targets = {0}, condgroups = {0};
    enum { G_OBJ, G_TARGET, G_COND } gkind = G_OBJ;
    int gidx = 0;

    char prefix[8] = "";
    const int *allowed = ALLOW_0;
    int nallowed = 1;
    const StrList *allowed_extra = NULL;

    IdPtrList extraids = {0}, extraids_ifvalid = {0};
    char extraids_current[STRLEN] = "";
    bool ok = true;

    for (int index = 0; index < sentence->count; index++) {
        const FinalWord *w = &sentence->items[index];
        const char *wname = w->name;
        int wtype = w->type;
        const IntList *wid = &w->ids;
        int wcategory = -1;

        if (wtype == 1 || wtype == 3 || wtype == 7) {
            wcategory = 1;
        } else if (wtype != 4 && wtype != 6) {
            wcategory = 0;
        } else {
            PUSH(&extraids_ifvalid, wid);
            snprintf(extraids_current, STRLEN, "%s", wname);
        }

        if (wcategory == 0) {
            bool isallowed = false;
            for (int a = 0; a < nallowed; a++) if (allowed[a] == wtype) isallowed = true;
            if (!isallowed && allowed_extra && sl_contains(allowed_extra, wname)) isallowed = true;

            if (isallowed) {
                GWord g;
                snprintf(g.name, STRLEN, "%s%s", prefix, wname);
                g.type = wtype;
                g.ids = wid;
                GWList *cur = (gkind == G_OBJ) ? &objects
                            : (gkind == G_TARGET) ? &targets.items[gidx].list
                            : &condgroups.items[gidx].list;
                PUSH(cur, g);
            } else {
                if (wid->count > 0) fw_push(firstwords, wid->data[0], dir);
                break;
            }
        } else if (wcategory == 1 && index < sentence->count - 1) {
            allowed = ALLOW_0; nallowed = 1;
            allowed_extra = NULL;

            char key[STRLEN + 8];
            snprintf(key, sizeof key, "text_%s", wname);
            const char *realname = sm_get(&unitreference, key);
            TileData *td = sm_get(&tileslist, realname);

            /* changes[realname].operatortype is never set by savechange(), so only tileslist matters */
            const char *verbtype = (td && td->operatortype[0]) ? td->operatortype : "";

            if (!verbtype[0]) { ok = false; break; }

            GGroup g;
            memset(&g, 0, sizeof g);
            snprintf(g.head.name, STRLEN, "%s%s", prefix, wname);
            g.head.type = wtype;
            g.head.ids = wid;

            if (wtype == 1) {
                if (!streq(verbtype, "verb_all")) { allowed = ALLOW_0; nallowed = 1; }
                else { allowed = ALLOW_02; nallowed = 2; }
                PUSH(&targets, g);
                gkind = G_TARGET;
                gidx = targets.count - 1;
            } else if (wtype == 3) {
                allowed = ALLOW_0; nallowed = 1;
                PUSH(&condgroups, g);              /* group is NOT switched, as in Lua */
            } else if (wtype == 7) {
                if (td->argtype.count > 0) { allowed = td->argtype.data; nallowed = td->argtype.count; }
                allowed_extra = &td->argextra;
                PUSH(&condgroups, g);
                gkind = G_COND;
                gidx = condgroups.count - 1;
            }
        }

        if (wtype == 4) strcpy(prefix, prefix[0] ? "" : "not ");
        else prefix[0] = 0;

        if (!streq(wname, extraids_current) && extraids_current[0] && wtype != 4) {
            for (int a = 0; a < extraids_ifvalid.count; a++) PUSH(&extraids, extraids_ifvalid.items[a]);
            extraids_ifvalid.count = 0;
            extraids_current[0] = 0;
        }
    }

    if (ok) {
        /* conditions + their ids */
        CondList conds = {0};
        IdGroups condids = {0};

        for (int c = 0; c < condgroups.count; c++) {
            GGroup *g = &condgroups.items[c];
            StrList params = {0};
            ids_push_copy(&condids, g->head.ids);
            for (int e = 0; e < g->list.count; e++) {
                ids_push_copy(&condids, g->list.items[e].ids);
                sl_push(&params, g->list.items[e].name);
            }
            cl_push(&conds, g->head.name, &params);
            sl_free(&params);
        }

        /* split "not X" parameters into a separate negated condition */
        IntList delconds = {0};
        int n0 = conds.count;
        for (int c = 0; c < n0; c++) {
            StrList anti = {0}, plain = {0};
            for (int g = 0; g < conds.items[c].params.count; g++) {
                const char *p = conds.items[c].params.data[g];
                if (starts_not(p)) sl_push(&anti, after_not(p));
                else sl_push(&plain, p);
            }

            if (anti.count > 0) {
                char anticond[STRLEN];
                if (!starts_not(conds.items[c].name)) snprintf(anticond, STRLEN, "not %s", conds.items[c].name);
                else snprintf(anticond, STRLEN, "%s", conds.items[c].name);

                cl_push(&conds, anticond, &anti);

                if (plain.count > 0) {
                    sl_free(&conds.items[c].params);
                    conds.items[c].params = plain;
                    plain = (StrList){0};
                } else {
                    il_push(&delconds, c);
                }
            }
            sl_free(&anti);
            sl_free(&plain);
        }
        for (int d = delconds.count - 1; d >= 0; d--) cl_remove_at(&conds, delconds.data[d]);
        il_free(&delconds);

        /* object x verb x target */
        for (int o = 0; o < objects.count; o++) {
            for (int t = 0; t < targets.count; t++) {
                GGroup *tg = &targets.items[t];
                for (int e = 0; e < tg->list.count; e++) {
                    BaseRule r;
                    snprintf(r.target, STRLEN, "%s", objects.items[o].name);
                    snprintf(r.verb,   STRLEN, "%s", tg->head.name);
                    snprintf(r.effect, STRLEN, "%s", tg->list.items[e].name);

                    IdGroups ids = {0};
                    ids_push_copy(&ids, objects.items[o].ids);
                    ids_push_copy(&ids, tg->head.ids);
                    ids_push_copy(&ids, tg->list.items[e].ids);
                    for (int g = 0; g < extraids.count; g++) ids_push_copy(&ids, extraids.items[g]);
                    for (int g = 0; g < condids.count; g++) ids_push_copy(&ids, &condids.items[g]);

                    addoption(&r, &conds, &ids, true);
                    ids_free(&ids);
                }
            }
        }

        cl_free(&conds);
        ids_free(&condids);
    }

    free(objects.items);
    for (int i = 0; i < targets.count; i++) free(targets.items[i].list.items);
    for (int i = 0; i < condgroups.count; i++) free(condgroups.items[i].list.items);
    free(targets.items);
    free(condgroups.items);
    free(extraids.items);
    free(extraids_ifvalid.items);
    return ok;
}

static bool updatecombo(IntList *combo, const IntList *variants) {
    int increment = 1;
    for (int i = 0; i < variants->count; i++) {
        if (variants->data[i] > 1) {
            combo->data[i] += increment;
            increment = 0;
            if (combo->data[i] > variants->data[i]) {
                combo->data[i] = 1;
                increment = 1;
            }
        }
    }
    return increment == 0;
}

/* ================= docode ================= */
static void docode(FirstWordList *firstwords) {
    int nt = roomsizex * roomsizey;
    unsigned char *donefirstwords = calloc((size_t)(nt > 0 ? nt : 1), 1);  /* bit per dir; 0 = nil */
    int limiter = 0;

    /* index loop: firstwords grows while being processed, like ipairs in Lua */
    for (int k = 0; k < firstwords->count; k++) {
        int unitid = firstwords->items[k].unitid;
        int dir = firstwords->items[k].dir;

        Unit *unit = MF_getunit(unitid);
        int tileid = VI(unit, XPOS) + VI(unit, YPOS) * roomsizex;
        bool inrange = tileid >= 0 && tileid < nt;
        unsigned char doneflags = inrange ? donefirstwords[tileid] : 0;

        limiter++;
        if (limiter > 10000) timedmessage("error - too complicated rules!");

        /* Lua precedence: (nil) or (dir not done and limiter < 10000) */
        if (!(doneflags == 0 || (!(doneflags & (1u << dir)) && limiter < 10000))) continue;

        int ox = dirs[dir - 1][0], oy = dirs[dir - 1][1];
        if (inrange) donefirstwords[tileid] |= (unsigned char)(1u << dir);

        /* ---- collect the stacks of words along the line ---- */
        SentenceList sentences = {0};
        IntList variantcount = {0}, combo = {0};
        FinalList finals = {0};
        long variations = 1;
        int steps = 0;

        for (;;) {
            IntList words = {0};
            codecheck(unitid, ox * steps, oy * steps, &words);
            steps++;

            WordList empty = {0};
            PUSH(&sentences, empty);
            WordList *sent = &sentences.items[sentences.count - 1];

            il_push(&variantcount, words.count);
            il_push(&combo, 1);

            if (words.count == 0) { il_free(&words); break; }

            variations *= words.count;
            while (finals.count < variations) { FinalSentence e = {0}; PUSH(&finals, e); }

            for (int i = 0; i < words.count; i++) {
                Unit *tile = MF_getunit(words.data[i]);
                Word w;
                snprintf(w.name, STRLEN, "%s", tile->strings[NAME]);
                w.type = streq(tile->strings[UNITTYPE], "text") ? VI(tile, TYPE) : 0;
                w.id = words.data[i];
                PUSH(sent, w);
            }
            il_free(&words);
        }

        int nsent = sentences.count;

        /* ---- phase 1: parse each variation ---- */
        if (nsent > 2) {
            for (long vi = 0; vi < variations; vi++) {
                int cur = (int)vi;
                char letterword[STRLEN * 4] = "";
                int stage = 0, prevstage = 0;
                IntList tileids = {0};
                int notstatus = 0;
                bool stage3reached = false, stage2reached = false, doingcond = false;
                bool letterwordfound = false, firstrealword = false;
                int letterword_prevstage = 0, letterword_firstid = 0;
                int currtiletype = 0, prevtiletype = 0;
                bool stop = false;

                for (int wid = 0; wid < nsent; wid++) {
                    if (variantcount.data[wid] <= 0) continue;

                    static const Word NONE = { "", -1, -1 };
                    Word s = sentences.items[wid].items[combo.data[wid] - 1];
                    const Word *nexts = (wid + 1 < nsent && sentences.items[wid + 1].count > 0)
                        ? &sentences.items[wid + 1].items[combo.data[wid + 1] - 1] : &NONE;
                    bool notlast = wid != nsent - 1;          /* wordid ~= #sentences */

                    prevtiletype = currtiletype;

                    char tilename[STRLEN];
                    snprintf(tilename, STRLEN, "%s", s.name);
                    int tiletype = s.type;
                    int tileid_ = s.id;
                    bool wordtile = false, dontadd = false;

                    currtiletype = tiletype;
                    il_push(&tileids, tileid_);

                    /* word types: 0 object, 1 verb/link, 2 property, 3 prefix cond (LONELY),
                       4 NOT, 5 letter, 6 AND, 7 infix cond */
                    if (tiletype == 5) {
                        size_t L = strlen(letterword);
                        snprintf(letterword + L, sizeof letterword - L, "%s", tilename);

                        char lword[STRLEN];
                        int ltype;
                        bool found, secondaryfound;
                        findword(letterword, tilename, lword, &ltype, &found, &secondaryfound);

                        if (letterwordfound && !found) {
                            letterwordfound = false;
                            snprintf(letterword, sizeof letterword, "%s", tilename);
                            found = true;
                            ltype = -1;
                        }

                        if (letterword_firstid == 0) letterword_firstid = tileid_;
                        wordtile = true;

                        if (secondaryfound) {
                            if (strlen(tilename) == 1) {
                                if (wid > 0)
                                    fw_push(firstwords, sentences.items[wid - 1].items[combo.data[wid - 1] - 1].id, dir);
                            } else {
                                fw_push(firstwords, tileid_, dir);
                            }
                        }

                        if (found) {
                            if (ltype == -1) {
                                dontadd = true;
                                if (nexts->type != 5) { stage = -1; stop = true; }
                            } else {
                                tiletype = ltype;
                                currtiletype = ltype;
                                snprintf(tilename, STRLEN, "%s", lword);

                                if (letterwordfound) {
                                    FinalSentence copy = {0};
                                    const FinalSentence *c = &finals.items[cur];
                                    for (int a = 0; a < c->count - 1; a++)
                                        fs_push(&copy, c->items[a].name, c->items[a].type, &c->items[a].ids);
                                    PUSH(&finals, copy);
                                    cur = finals.count - 1;
                                    stage = letterword_prevstage;
                                }
                                letterwordfound = false;

                                if (nexts->type != 5) {
                                    letterword[0] = 0;
                                } else {
                                    letterwordfound = true;
                                    letterword_prevstage = stage;
                                }
                            }
                        } else {
                            dontadd = true;
                            stop = true;
                        }
                    }

                    #define GO(n)   do { prevstage = stage; stage = (n); } while (0)
                    #define FAIL()  do { prevstage = stage; stage = -1; stop = true; } while (0)

                    if (tiletype != 5) {
                        switch (stage) {
                        case 0:
                            if (tiletype == 0) GO(2);
                            else if (tiletype == 3) GO(1);
                            else if (tiletype != 4) FAIL();
                            break;
                        case 1:
                            if (tiletype == 0) GO(2);
                            else if (tiletype != 4) FAIL();
                            break;
                        case 2:
                            if (notlast) {
                                if (tiletype == 1 && notstatus == 0 &&
                                    (prevstage != 4 || doingcond || !stage3reached)) {
                                    stage2reached = true; GO(3);
                                } else if (tiletype == 7 && !stage2reached) {
                                    doingcond = true; GO(3);
                                } else if (tiletype == 6) {
                                    GO(4);
                                } else if (tiletype != 4) FAIL();
                            } else { stage = -1; stop = true; }
                            break;
                        case 3:
                            stage3reached = true;
                            if (tiletype == 0 || tiletype == 2) GO(5);
                            else if (tiletype != 4) { stage = -1; stop = true; }
                            break;
                        case 4:
                            if (wid < nsent - 1) {
                                if (tiletype == 0 || (tiletype == 2 && stage3reached)) GO(2);
                                else if (tiletype == 1 && stage3reached) { stage2reached = true; GO(3); }
                                else if (tiletype == 7 && !stage2reached) {
                                    doingcond = true; stage2reached = true; GO(3);
                                } else if (tiletype != 4) FAIL();
                            } else { stage = -1; stop = true; }
                            break;
                        case 5:
                            if (notlast) {
                                if (tiletype == 1 && doingcond) {
                                    stage2reached = true; doingcond = false; GO(3);
                                } else if (tiletype == 6) GO(4);
                                else if (tiletype != 4) FAIL();
                            } else { stage = -1; stop = true; }
                            break;
                        default:
                            break;
                        }
                    }
                    #undef GO
                    #undef FAIL

                    if (stage > 0) firstrealword = true;

                    if (tiletype == 4) {
                        if (notstatus == 0) notstatus = tileid_;
                    } else if (!stop) {
                        notstatus = 0;
                    }

                    if (!stop) {
                        if (!dontadd) {
                            fs_push(&finals.items[cur], tilename, tiletype, &tileids);
                            tileids.count = 0;
                        }
                    } else {
                        if (tileids.count > 0) tileids.count--;

                        if (wid < nsent - 1 && wid > 0) {
                            int previd = sentences.items[wid - 1].items[combo.data[wid - 1] - 1].id;

                            if (notstatus != 0 && firstrealword) {
                                fw_push(firstwords, notstatus, dir);
                            } else if (prevtiletype == 0 && (tiletype == 1 || tiletype == 7)) {
                                if (letterword_firstid != 0) fw_push(firstwords, letterword_firstid, dir);
                                fw_push(firstwords, previd, dir);
                            } else {
                                if (letterword_firstid != 0) fw_push(firstwords, letterword_firstid, dir);
                                fw_push(firstwords, tileid_, dir);
                            }
                            break;
                        }
                        /* wordid == 1 branch: unreachable in rules.lua
                           (blockfirstwords is an undefined global, nil ~= false) */
                    }

                    if (tiletype != 5 && !wordtile) letterword_firstid = 0;
                }

                il_free(&tileids);
                if (!updatecombo(&combo, &variantcount)) break;
            }
        }

        /* ---- phase 2: turn parsed sentences into rules ---- */
        bool aborted = false;
        for (int i = 0; i < finals.count && !aborted; i++) {
            const FinalSentence *sentence = &finals.items[i];
            bool valid = true;

            for (int a = i + 1; a < finals.count && finals.count > 1; a++) {
                const FinalSentence *b = &finals.items[a];
                if (b->count != sentence->count) continue;

                bool identical = true;
                for (int c = 0; c < b->count; c++) {
                    const IntList *currids = &b->items[c].ids;
                    const IntList *equivids = &sentence->items[c].ids;
                    for (int e = 0; e < currids->count; e++)
                        if (e >= equivids->count || currids->data[e] != equivids->data[e]) identical = false;
                }
                if (identical) valid = false;
            }

            if (valid && !sentence_to_rules(sentence, dir, firstwords)) aborted = true;
        }

        for (int i = 0; i < sentences.count; i++) free(sentences.items[i].items);
        free(sentences.items);
        for (int i = 0; i < finals.count; i++) fs_free(&finals.items[i]);
        free(finals.items);
        il_free(&variantcount);
        il_free(&combo);

        if (aborted) break;   /* Lua: return from docode */
    }

    free(donefirstwords);
}

/* ================= codecheck ================= */
void codecheck(int unitid, int ox, int oy, IntList *out) {
    Unit *unit = MF_getunit(unitid);
    int x = VI(unit, XPOS) + ox, y = VI(unit, YPOS) + oy;
    IntList *tile = tile_at(x + y * roomsizex);
    if (!tile) return;

    for (int i = 0; i < tile->count; i++) {
        int b = tile->data[i];
        Unit *v = MF_getunit(b);

        if (streq(v->strings[UNITTYPE], "text")) {
            il_push(out, b);
        } else {
            for (int c = 0; c < wordunits.count; c++) {
                const WordUnit *d = &wordunits.items[c];
                if (b == d->unitid && testcond(&d->conds, d->unitid, 0, 0)) il_push(out, b);
            }
        }
    }
}

/* ================= addoption ================= */
static bool is_excluded(const char *k, const char *extra) {
    return streq(k, "empty") || streq(k, "all") || streq(k, "level") ||
           streq(k, "group") || streq(k, "text") || (extra && streq(k, extra));
}

void addoption(const BaseRule *option, const CondList *conds_, const IdGroups *ids, bool visual) {
    static const CondList EMPTY = {0};
    const CondList *conds = conds_ ? conds_ : &EMPTY;
    if (!conds_)
        babalog("nil conditions in rule: %s, %s, %s", option->target, option->verb, option->effect);

    Rule *rule = rule_new(option->target, option->verb, option->effect, conds, ids);
    const char *target = rule->base.target, *verb = rule->base.verb, *effect = rule->base.effect;

    rl_push(&features, rule);

    RuleList *el = index_list(effect);
    RuleList *tl = index_list(target);
    RuleList *vl = index_list(verb);
    rl_push(el, rule);
    rl_push(vl, rule);
    if (!streq(target, effect)) rl_push(tl, rule);

    if (visual) rl_push(&visualfeatures, copyrule(rule));

    /* expand "all" inside condition parameters */
    for (int i = 0; i < rule->conds.count; i++) {
        StrList *params = &rule->conds.items[i].params;
        if (params->count == 0) continue;

        StrList newp = {0};
        bool allfound = false;
        for (int a = 0; a < params->count; a++) {
            if (!streq(params->data[a], "all")) sl_push(&newp, params->data[a]);
            else allfound = true;
        }
        if (allfound) {
            SMIter it = sm_iter(&objectlist);
            const char *k;
            while (sm_next(&it, &k, NULL))
                if (!sl_contains(&newp, k) && !streq(k, "group") && !streq(k, "all") && !streq(k, "text"))
                    sl_push(&newp, k);
        }
        sl_free(params);
        *params = newp;
    }

    /* NOT X verb effect -> every other object */
    if (starts_not(target)) {
        const char *tn = after_not(target);
        if (sm_get(&objectlist, tn)) {
            SMIter it = sm_iter(&objectlist);
            const char *k;
            while (sm_next(&it, &k, NULL)) {
                if (is_excluded(k, tn)) continue;
                BaseRule r;
                snprintf(r.target, STRLEN, "%s", k);
                snprintf(r.verb,   STRLEN, "%s", verb);
                snprintf(r.effect, STRLEN, "%s", effect);
                addoption(&r, &rule->conds, &rule->ids, false);
            }
        }
    }

    /* X verb ALL (verb ~= is) */
    if (streq(effect, "all") && !streq(verb, "is")) {
        SMIter it = sm_iter(&objectlist);
        const char *k;
        while (sm_next(&it, &k, NULL)) {
            if (is_excluded(k, NULL)) continue;
            BaseRule r;
            snprintf(r.target, STRLEN, "%s", target);
            snprintf(r.verb,   STRLEN, "%s", verb);
            snprintf(r.effect, STRLEN, "%s", k);
            addoption(&r, &rule->conds, &rule->ids, false);
        }
    }

    /* ALL verb effect */
    if (streq(target, "all")) {
        SMIter it = sm_iter(&objectlist);
        const char *k;
        while (sm_next(&it, &k, NULL)) {
            if (is_excluded(k, NULL)) continue;
            BaseRule r;
            snprintf(r.target, STRLEN, "%s", k);
            snprintf(r.verb,   STRLEN, "%s", verb);
            snprintf(r.effect, STRLEN, "%s", effect);
            addoption(&r, &rule->conds, &rule->ids, false);
        }
    }
}

/* ================= postrules ================= */
/* Negates every condition; an empty list becomes {"never"}. */
static void negate_conds(const CondList *src, CondList *out) {
    if (src->count == 0) { cl_push(out, "never", NULL); return; }

    for (int i = 0; i < src->count; i++) {
        char name[STRLEN];
        if (starts_not(src->items[i].name)) snprintf(name, STRLEN, "%s", after_not(src->items[i].name));
        else snprintf(name, STRLEN, "not %s", src->items[i].name);
        cl_push(out, name, &src->items[i].params);
    }
}

void postrules(void) {
    int limit = features.count;
    IntList newruleids = {0}, effectlimiter = {0}, protects = {0};
    bool playrulesound = false;

    for (int i = 0; i < limit; i++) {
        Rule *rule = features.items[i];
        const BaseRule *b = &rule->base;

        if (streq(b->target, b->effect) && streq(b->verb, "is")) il_push(&protects, i);

        for (int g = 0; g < rule->ids.count; g++) {
            const IntList *grp = &rule->ids.items[g];
            for (int c = 0; c < grp->count; c++) {
                int id = grp->data[c];
                if (id == 0) continue;

                Unit *bunit = MF_getunit(id);
                if (streq(bunit->strings[UNITTYPE], "text")) setcolour(id, "active");
                if (!il_contains(&newruleids, id)) il_push(&newruleids, id);

                if (!il_contains(&ruleids, id) && undobuffer_count() > 1) {
                    if (!il_contains(&effectlimiter, id)) {
                        int c1, c2;
                        getcolour(id, "active", &c1, &c2);
                        MF_particles("bling", VI(bunit, XPOS), VI(bunit, YPOS), 5, c1, c2, 1, 1);
                        il_push(&effectlimiter, id);
                    }
                    playrulesound = true;
                }
            }
        }

        /* X is not Y: add negated conditions to every X is Y */
        if (starts_not(b->effect)) {
            const char *neweffect = after_not(b->effect);
            CondList newconds = {0};
            negate_conds(&rule->conds, &newconds);

            RuleList *tl = sm_get(&featureindex, b->target);
            if (tl)
                for (int a = 0; a < tl->count; a++) {
                    Rule *other = tl->items[a];
                    if (streq(other->base.target, b->target) && streq(other->base.verb, b->verb) &&
                        streq(other->base.effect, neweffect))
                        cl_append(&other->conds, &newconds);
                }
            cl_free(&newconds);
        }
    }

    /* X is X: block X is <object> under the same conditions */
    for (int i = 0; i < protects.count; i++) {
        Rule *p = features.items[protects.data[i]];
        const char *target = p->base.target;
        CondList newconds = {0};
        negate_conds(&p->conds, &newconds);

        RuleList *tl = sm_get(&featureindex, target);
        if (tl)
            for (int a = 0; a < tl->count; a++) {
                Rule *r = tl->items[a];
                const char *object = r->base.effect;
                if (streq(r->base.target, target) && streq(r->base.verb, "is") &&
                    !streq(target, object) && getmat(object) && !streq(object, "group"))
                    cl_append(&r->conds, &newconds);
            }
        cl_free(&newconds);
    }

    il_free(&ruleids);
    ruleids = newruleids;

    if (playrulesound) {
        const char *sound = "";
        checkeffecthistory("rule", &sound, NULL);
        char rulename[32];
        snprintf(rulename, sizeof rulename, "rule%d%s", rand() % 5 + 1, sound);
        MF_playsound(rulename);
    }

    il_free(&effectlimiter);
    il_free(&protects);
    ruleblockeffect();
}

/* ================= groups ================= */
void findgroup(MatchList *out) {         /* from tools.lua */
    RuleList *gi = sm_get(&featureindex, "group");
    if (!gi) return;

    for (int i = 0; i < gi->count; i++) {
        Rule *r = gi->items[i];
        if (streq(r->base.effect, "group") && streq(r->base.verb, "is") &&
            !streq(r->base.target, "group") && sm_get(&objectlist, r->base.target)) {
            Match m;
            snprintf(m.name, STRLEN, "%s", r->base.target);
            m.conds = &r->conds;
            PUSH(out, m);
        }
    }
}

void grouprules(void) {
    MatchList groups = {0};
    findgroup(&groups);

    RuleList isgroup = {0}, groupis = {0};
    RuleList *gi = sm_get(&featureindex, "group");
    if (gi)
        for (int i = 0; i < gi->count; i++) {
            Rule *r = gi->items[i];
            if (streq(r->base.target, "group")) rl_push(&groupis, r);
            if (streq(r->base.effect, "group") && !streq(r->base.target, "group")) rl_push(&isgroup, r);
        }

    for (int i = 0; i < isgroup.count; i++) {
        Rule *v = isgroup.items[i];

        if (!streq(v->base.verb, "is")) {
            CondList conds;
            cl_copy(&conds, &v->conds);
            for (int a = 0; a < isgroup.count; a++) {
                Rule *b = isgroup.items[a];
                if (!streq(b->base.verb, "is")) continue;
                cl_append(&conds, &b->conds);   /* accumulates across members, as in Lua */
                BaseRule r;
                snprintf(r.target, STRLEN, "%s", v->base.target);
                snprintf(r.verb,   STRLEN, "%s", v->base.verb);
                snprintf(r.effect, STRLEN, "%s", b->base.target);
                addoption(&r, &conds, &v->ids, false);
            }
            cl_free(&conds);
        }

        for (int a = 0; a < groupis.count; a++) {
            Rule *b = groupis.items[a];
            if (!streq(v->base.verb, "is")) continue;
            CondList conds;
            cl_copy(&conds, &v->conds);
            cl_append(&conds, &b->conds);
            BaseRule r;
            snprintf(r.target, STRLEN, "%s", v->base.target);
            snprintf(r.verb,   STRLEN, "%s", b->base.verb);
            snprintf(r.effect, STRLEN, "%s", b->base.effect);
            addoption(&r, &conds, &v->ids, false);
            cl_free(&conds);
        }
    }

    /* replace "group" in condition parameters with the group members */
    if (features.count > 0 && groups.count > 0) {
        for (int i = 0; i < features.count; i++) {
            CondList *conds = &features.items[i]->conds;
            for (int m = 0; m < conds->count; m++) {
                StrList *params = &conds->items[m].params;
                if (!sl_contains(params, "group")) continue;

                StrList np = {0};
                int ngroupwords = 0;
                for (int a = 0; a < params->count; a++) {
                    if (streq(params->data[a], "group")) ngroupwords++;
                    else sl_push(&np, params->data[a]);
                }
                for (int g = 0; g < ngroupwords; g++)
                    for (int c = 0; c < groups.count; c++)
                        if (!streq(groups.items[c].name, "group")) sl_push(&np, groups.items[c].name);
                /* Lua also inserted the group rule's condition *tables* into the string list
                   (a bug that could never match); omitted. */
                sl_free(params);
                *params = np;
            }
        }
    }

    free(isgroup.items);
    free(groupis.items);
    ml_free(&groups);
}

/* ================= WORD units ================= */
static void findwordunits(WordUnitList *out, StrBuf *identifier) {
    sb_set(identifier, "");
    RuleList *wi = sm_get(&featureindex, "word");
    if (!wi) return;

    StrList alreadydone = {0}, checkrecursion = {0};

    for (int i = 0; i < wi->count; i++) {
        Rule *v = wi->items[i];
        const char *name = v->base.target;

        if (sm_get(&objectlist, name) && !streq(name, "text") && !sl_contains(&alreadydone, name)) {
            IntList these = {0};
            findall(name, NULL, &these);
            sl_push(&alreadydone, name);

            for (int a = 0; a < these.count; a++) {
                WordUnit wu;
                wu.unitid = these.data[a];
                cl_copy(&wu.conds, &v->conds);
                PUSH(out, wu);
                sb_cat(identifier, name);
            }
            il_free(&these);
        }

        for (int a = 0; a < v->conds.count; a++) {
            sb_cat(identifier, v->conds.items[a].name);
            for (int c = 0; c < v->conds.items[a].params.count; c++)
                sb_cat(identifier, v->conds.items[a].params.data[c]);
        }

        if (v->ids.count > 0) {
            if (v->ids.items[0].count == 1) {
                Unit *firstunit = MF_getunit(v->ids.items[0].data[0]);
                char tn[STRLEN + 8];
                snprintf(tn, sizeof tn, "text_%s", name);
                if (!streq(firstunit->strings[UNITNAME], tn)) sl_push(&checkrecursion, name);
            }
        } else {
            MF_alert("No ids listed in Word-related rule! rules.lua line 1302 - this needs fixing asap (related to grouprules line 1118)");
        }
    }

    for (int a = 0; a < checkrecursion.count; a++) {
        const char *checkname = checkrecursion.data[a];
        const char *b = starts_not(checkname) ? checkname + 3 : checkname;   /* Lua sub(4) */
        bool found = false;

        for (int i = 0; i < wi->count; i++) {
            Rule *v = wi->items[i];
            const char *rn = v->base.target;
            if (!(streq(rn, b) || streq(rn, "all") || (!streq(rn, b) && starts_not(rn)))) continue;

            char tn[STRLEN + 8];
            snprintf(tn, sizeof tn, "text_%s", rn);
            for (int g = 0; g < v->ids.count; g++)
                for (int d = 0; d < v->ids.items[g].count; d++) {
                    Unit *idunit = MF_getunit(v->ids.items[g].data[d]);
                    if (streq(idunit->strings[UNITNAME], tn) || streq(rn, "all")) found = true;
                    else if (streq(rn, "group")) found = true;
                    else if (!streq(rn, b) && starts_not(rn)) found = true;
                }
        }

        if (!found) {
            sb_set(identifier, "null");
            wordunits_clear(&wordunits);
            for (int i = 0; i < wi->count; i++) {
                Rule *v = wi->items[i];
                if (streq(v->base.target, b)) {
                    cl_free(&v->conds);
                    cl_push(&v->conds, "never", NULL);
                }
            }
        }
    }

    sl_free(&alreadydone);
    sl_free(&checkrecursion);
}

/* ================= blocked-rule markers ================= */
void ruleblockeffect(void) {
    IntList handled1 = {0}, handled2 = {0};   /* handled[b] == 1 / == 2 */

    for (int i = 0; i < features.count; i++) {
        Rule *rule = features.items[i];
        bool blocked = false;
        for (int a = 0; a < rule->conds.count; a++)
            if (streq(rule->conds.items[a].name, "never")) { blocked = true; break; }

        for (int g = 0; g < rule->ids.count; g++) {
            const IntList *grp = &rule->ids.items[g];
            for (int c = 0; c < grp->count; c++) {
                int b = grp->data[c];
                bool h1 = il_contains(&handled1, b), h2 = il_contains(&handled2, b);

                if (blocked) {
                    if (!h1 && !h2) {
                        int blockid = MF_create("Ingame_blocked");
                        Unit *bunit = MF_getunit(blockid);
                        Unit *runit = MF_getunit(b);

                        bunit->x = runit->x;
                        bunit->y = runit->y;
                        bunit->values[XPOS] = runit->values[XPOS];
                        bunit->values[YPOS] = runit->values[YPOS];
                        bunit->layer = 1;
                        bunit->values[ZLAYER] = 20;
                        bunit->values[TYPE] = b;

                        int c1, c2;
                        getuicolour("blocked", NULL, &c1, &c2);
                        MF_setcolour(blockid, c1, c2);
                        il_push(&handled2, b);
                    }
                } else {
                    if (!h1 && !h2) il_push(&handled1, b);
                    else if (h2) MF_removeblockeffect(b);
                }
            }
        }
    }

    il_free(&handled1);
    il_free(&handled2);
}