#include <stdlib.h>
#include <string.h>
#include "baba.h"

static void *xrealloc(void *p, size_t n) {
    void *q = realloc(p, n);
    if (!q && n) abort();
    return q;
}

char *xstrdup(const char *s) {
    size_t n = strlen(s) + 1;
    char *d = xrealloc(NULL, n);
    memcpy(d, s, n);
    return d;
}

/* ---- IntList ---- */
void il_push(IntList *l, int v) {
    if (l->count == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 8;
        l->data = xrealloc(l->data, (size_t)l->cap * sizeof(int));
    }
    l->data[l->count++] = v;
}

void il_remove_at(IntList *l, int i) {
    if (i < 0 || i >= l->count) return;
    memmove(&l->data[i], &l->data[i + 1], (size_t)(l->count - i - 1) * sizeof(int));
    l->count--;
}

bool il_remove_value(IntList *l, int v) {
    for (int i = 0; i < l->count; i++)
        if (l->data[i] == v) { il_remove_at(l, i); return true; }
    return false;
}

bool il_contains(const IntList *l, int v) {
    for (int i = 0; i < l->count; i++) if (l->data[i] == v) return true;
    return false;
}

void il_append(IntList *dst, const IntList *src) {
    for (int i = 0; i < src->count; i++) il_push(dst, src->data[i]);
}

void il_free(IntList *l) {
    free(l->data);
    l->data = NULL; l->count = l->cap = 0;
}

/* ---- StrList ---- */
void sl_push(StrList *l, const char *s) {
    if (l->count == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 8;
        l->data = xrealloc(l->data, (size_t)l->cap * sizeof(char *));
    }
    l->data[l->count++] = xstrdup(s);
}

bool sl_contains(const StrList *l, const char *s) {
    if (!l) return false;
    for (int i = 0; i < l->count; i++) if (strcmp(l->data[i], s) == 0) return true;
    return false;
}

void sl_free(StrList *l) {
    for (int i = 0; i < l->count; i++) free(l->data[i]);
    free(l->data);
    l->data = NULL; l->count = l->cap = 0;
}

/* ---- StrMap ---- */
static unsigned sm_hash(const char *s) {
    unsigned h = 5381;
    while (*s) h = h * 33u + (unsigned char)*s++;
    return h % SM_BUCKETS;
}

void *sm_get(const StrMap *m, const char *key) {
    if (!key) return NULL;
    for (SMEntry *e = m->b[sm_hash(key)]; e; e = e->next)
        if (strcmp(e->key, key) == 0) return e->value;
    return NULL;
}

void sm_set(StrMap *m, const char *key, void *value) {
    unsigned h = sm_hash(key);
    for (SMEntry *e = m->b[h]; e; e = e->next)
        if (strcmp(e->key, key) == 0) { e->value = value; return; }
    SMEntry *e = xrealloc(NULL, sizeof *e);
    e->key = xstrdup(key);
    e->value = value;
    e->next = m->b[h];
    m->b[h] = e;
    m->count++;
}

void *sm_remove(StrMap *m, const char *key) {
    unsigned h = sm_hash(key);
    for (SMEntry **pp = &m->b[h]; *pp; pp = &(*pp)->next) {
        if (strcmp((*pp)->key, key) == 0) {
            SMEntry *e = *pp;
            void *v = e->value;
            *pp = e->next;
            free(e->key); free(e);
            m->count--;
            return v;
        }
    }
    return NULL;
}

void sm_clear(StrMap *m, void (*free_value)(void *)) {
    for (int i = 0; i < SM_BUCKETS; i++) {
        SMEntry *e = m->b[i];
        while (e) {
            SMEntry *n = e->next;
            if (free_value) free_value(e->value);
            free(e->key); free(e);
            e = n;
        }
        m->b[i] = NULL;
    }
    m->count = 0;
}

SMIter sm_iter(const StrMap *m) {
    SMIter it = { m, -1, NULL };
    return it;
}

bool sm_next(SMIter *it, const char **key, void **value) {
    if (it->e) it->e = it->e->next;
    while (!it->e) {
        if (++it->bucket >= SM_BUCKETS) return false;
        it->e = it->m->b[it->bucket];
    }
    if (key) *key = it->e->key;
    if (value) *value = it->e->value;
    return true;
}

/* ---- result lists ---- */
void ml_free(MatchList *m) {
    free(m->items);
    m->items = NULL; m->count = m->cap = 0;
}

void vgl_free(VerbGroupList *v) {
    for (int i = 0; i < v->count; i++) il_free(&v->items[i].units);
    free(v->items);
    v->items = NULL; v->count = v->cap = 0;
}