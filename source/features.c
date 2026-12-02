#include <stdio.h>
#include <stdlib.h>
#include "baba.h"

static bool is_blocked(const CondList *c) { return c->blocked; }  /* Lua: conds[1] == "never" */

static void ml_push(MatchList *m, const char *name, const CondList *conds) {
    if (m->count == m->cap) {
        m->cap = m->cap ? m->cap * 2 : 8;
        m->items = realloc(m->items, (size_t)m->cap * sizeof(Match));
    }
    snprintf(m->items[m->count].name, STRLEN, "%s", name);
    m->items[m->count].conds = conds;
    m->count++;
}

bool findfeature(const char *r1, const char *r2, const char *r3, MatchList *out) {
    char rule[3 * STRLEN + 4] = "";
    if (r1) { strcat(rule, r1); strcat(rule, " "); }
    if (r2) { strcat(rule, r2); strcat(rule, " "); }
    if (r3) strcat(rule, r3);

    /* options: candidate rules, in the same order the Lua built them */
    RuleList opts = {0};
    #define ADD_OPT(R) do { \
        if (opts.count == opts.cap) { opts.cap = opts.cap ? opts.cap * 2 : 8; \
            opts.items = realloc(opts.items, (size_t)opts.cap * sizeof(Rule *)); } \
        opts.items[opts.count++] = (R); } while (0)

    RuleList *idx = sm_get(&featureindex, r1);
    if (idx)
        for (int i = 0; i < idx->count; i++) {
            Rule *r = idx->items[i];
            if (!is_blocked(&r->conds) && streq(r->base.target, r1) && streq(r->base.verb, r2))
                ADD_OPT(r);
        }

    idx = sm_get(&featureindex, r3);
    if (idx)
        for (int i = 0; i < idx->count; i++) {
            Rule *r = idx->items[i];
            if (!is_blocked(&r->conds) && streq(r->base.effect, r3) && streq(r->base.verb, r2))
                ADD_OPT(r);
        }

    if (!r1 && !r3 && r2) {
        idx = sm_get(&featureindex, r2);
        if (idx)
            for (int i = 0; i < idx->count; i++) {
                Rule *r = idx->items[i];
                if (!is_blocked(&r->conds) && sm_get(&objectlist, r->base.effect) &&
                    streq(r->base.verb, r2))
                    ADD_OPT(r);
            }
    }
    #undef ADD_OPT

    for (int i = 0; i < opts.count; i++) {
        const BaseRule *b = &opts.items[i]->base;
        char two[2 * STRLEN + 2], three[3 * STRLEN + 3];
        snprintf(two, sizeof two, "%s %s", b->verb, b->effect);
        snprintf(three, sizeof three, "%s %s %s", b->target, b->verb, b->effect);

        if (streq(b->effect, rule) || streq(two, rule) || streq(three, rule) ||
            (streq(r2, b->verb) && !r1 && !r3))
            ml_push(out, b->target, &opts.items[i]->conds);
    }

    free(opts.items);
    return out->count > 0;
}

bool findfeatureat(const char *r1, const char *r2, const char *r3, int x, int y, IntList *out) {
    MatchList targets = {0};
    int before = out->count;

    if (findfeature(r1, r2, r3, &targets)) {
        for (int i = 0; i < targets.count; i++) {
            const char *name = targets.items[i].name;
            for (int a = 0; a < units.count; a++) {
                Unit *u = units.items[a];
                if (VI(u, XPOS) != x || VI(u, YPOS) != y) continue;
                if (streq(u->strings[UNITNAME], name) ||
                    (streq(u->strings[UNITTYPE], "text") && streq(name, "text"))) {
                    if (testcond(targets.items[i].conds, u->fixed, 0, 0)) il_push(out, u->fixed);
                }
            }
        }
    }
    ml_free(&targets);
    return out->count > before;
}

bool hasfeature(const char *r1, const char *r2, const char *r3, int unitid, int x, int y) {
    RuleList *idx = sm_get(&featureindex, r1);
    if (idx && r2 && r3)
        for (int i = 0; i < idx->count; i++) {
            Rule *r = idx->items[i];
            if (!is_blocked(&r->conds) && streq(r->base.target, r1) &&
                streq(r->base.verb, r2) && streq(r->base.effect, r3) &&
                testcond(&r->conds, unitid, x, y))
                return true;
        }

    idx = sm_get(&featureindex, r3);
    if (idx && r2 && r1)
        for (int i = 0; i < idx->count; i++) {
            Rule *r = idx->items[i];
            if (!is_blocked(&r->conds) && streq(r->base.target, r1) &&
                streq(r->base.verb, r2) && streq(r->base.effect, r3) &&
                testcond(&r->conds, unitid, x, y))
                return true;
        }

    if (sm_get(&featureindex, r2) && r1 && !r3) {
        bool usable = false;  /* never reset per rule, as in the Lua */
        idx = sm_get(&featureindex, r1);
        if (idx)
            for (int i = 0; i < idx->count; i++) {
                Rule *r = idx->items[i];
                if (is_blocked(&r->conds)) continue;
                if (sm_get(&objectlist, r->base.target)) usable = true;
                if (streq(r->base.target, r1) && streq(r->base.verb, r2) && usable &&
                    testcond(&r->conds, unitid, x, y))
                    return true;
            }
    }
    return false;
}

void findallfeature(const char *r1, const char *r2, const char *r3, IntList *out) {
    MatchList group = {0};
    if (findfeature(r1, r2, r3, &group)) {
        for (int i = 0; i < group.count; i++) {
            if (!streq(group.items[i].name, "empty"))
                findall(group.items[i].name, group.items[i].conds, out);
            else
                il_push(out, 2);
        }
    }
    ml_free(&group);
}

void getunitswitheffect(const char *r3, IntList *out) {
    RuleList *idx = sm_get(&featureindex, r3);
    if (!idx) return;

    for (int i = 0; i < idx->count; i++) {
        Rule *r = idx->items[i];
        const char *name = r->base.target;
        if (!streq(r->base.verb, "is") || is_blocked(&r->conds) ||
            streq(name, "all") || streq(name, "group") || streq(name, "empty"))
            continue;

        IntList *members = sm_get(&unitlists, name);
        if (!members) continue;
        for (int a = 0; a < members->count; a++) {
            int b = members->data[a];
            if (testcond(&r->conds, b, 0, 0) && !MF_getunit(b)->flags[DEAD])
                il_push(out, b);
        }
    }
}

void getunitswithverb(const char *r2, VerbGroupList *out) {
    RuleList *idx = sm_get(&featureindex, r2);
    if (!idx) return;

    for (int i = 0; i < idx->count; i++) {
        Rule *r = idx->items[i];
        const char *name = r->base.target;
        if (!streq(r->base.verb, r2) || is_blocked(&r->conds) ||
            streq(name, "all") || streq(name, "group") || streq(name, "empty"))
            continue;

        if (out->count == out->cap) {
            out->cap = out->cap ? out->cap * 2 : 8;
            out->items = realloc(out->items, (size_t)out->cap * sizeof(VerbGroup));
        }
        VerbGroup *g = &out->items[out->count++];
        snprintf(g->object, STRLEN, "%s", r->base.effect);
        g->units = (IntList){0};

        IntList *members = sm_get(&unitlists, name);
        if (!members) continue;  /* Lua would crash here */
        for (int a = 0; a < members->count; a++) {
            int b = members->data[a];
            if (testcond(&r->conds, b, 0, 0) && !MF_getunit(b)->flags[DEAD])
                il_push(&g->units, b);
        }
    }
}