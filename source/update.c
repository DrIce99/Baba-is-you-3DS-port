#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "baba.h"

typedef enum { A_UPDATE, A_UPDATEDIR, A_CONVERT, A_EMPTYCONVERT, A_CREATEALL, A_DELETED } ActionStyle;

typedef struct {
    int unitid;                 /* data[1]: 0 = createall, 2 = empty */
    ActionStyle style;          /* data[2] */
    int x, y, dir;              /* update: dir < 0 = nil; emptyconvert: x, y = i, j */
    char mat[STRLEN];           /* convert / emptyconvert / createall */
    int ingameid, baseid;       /* convert */
    CondList conds;             /* createall */
    bool dolevels;              /* createall */
} Action;

static struct { Action *items; int count, cap; } updatelist;

static void addaction(Action *a) {
    bool invalid = false;
    if (a->unitid > 0 && a->unitid != 2) invalid = MF_getunit(a->unitid)->flags[DEAD];

    if (!invalid) PUSH(&updatelist, *a);
    else cl_free(&a->conds);
}

static Action newaction(int unitid, ActionStyle style) {
    Action a;
    memset(&a, 0, sizeof a);
    a.unitid = unitid;
    a.style = style;
    a.dir = -1;
    return a;
}

void addaction_update(int unitid, int x, int y, int dir) {
    Action a = newaction(unitid, A_UPDATE);
    a.x = x; a.y = y; a.dir = dir;
    addaction(&a);
}

void addaction_updatedir(int unitid, int dir) {
    Action a = newaction(unitid, A_UPDATEDIR);
    a.dir = dir;
    addaction(&a);
}

void addaction_convert(int unitid, const char *mat, int ingameid, int baseid) {
    Action a = newaction(unitid, A_CONVERT);
    snprintf(a.mat, STRLEN, "%s", mat);
    a.ingameid = ingameid;
    a.baseid = baseid;
    addaction(&a);
}

void addaction_emptyconvert(const char *mat, int x, int y) {
    Action a = newaction(2, A_EMPTYCONVERT);
    snprintf(a.mat, STRLEN, "%s", mat);
    a.x = x; a.y = y;
    addaction(&a);
}

void addaction_createall(const char *name, const CondList *conds, bool dolevels) {
    Action a = newaction(0, A_CREATEALL);
    snprintf(a.mat, STRLEN, "%s", name);
    cl_copy(&a.conds, conds);
    a.dolevels = dolevels;
    addaction(&a);
}

void updatelist_clear(void) {
    for (int i = 0; i < updatelist.count; i++) cl_free(&updatelist.items[i].conds);
    updatelist.count = 0;
}

void updatelist_mark_deleted(int unitid) {   /* from delunit() */
    for (int i = 0; i < updatelist.count; i++)
        if (updatelist.items[i].unitid == unitid && updatelist.items[i].style != A_CONVERT)
            updatelist.items[i].style = A_DELETED;
}

void doupdate(void) {
    /* index loop: delunit() may mark later entries as DELETED while this runs */
    for (int i = 0; i < updatelist.count; i++) {
        Action *data = &updatelist.items[i];
        int unitid = data->unitid;

        for (int a = 0; a < wordunits.count; a++)
            if (wordunits.items[a].unitid == unitid) updatecode = 1;

        switch (data->style) {
        case A_UPDATE:
            update(unitid, data->x, data->y, data->dir);
            break;
        case A_UPDATEDIR:
            if (data->dir >= 0) updatedir(unitid, data->dir);
            else babalog("No meaningful update data for object %d, updatedir", unitid);
            break;
        case A_CONVERT: {
            char mat[STRLEN];
            int ingameid = data->ingameid, baseid = data->baseid;
            snprintf(mat, STRLEN, "%s", data->mat);
            doconvert_unit(unitid, mat, ingameid, baseid);
            break;
        }
        case A_EMPTYCONVERT: {
            char mat[STRLEN];
            int x = data->x, y = data->y;
            snprintf(mat, STRLEN, "%s", data->mat);
            doconvert_empty(mat, x, y);
            break;
        }
        case A_CREATEALL: {
            char mat[STRLEN];
            CondList conds;
            bool dolevels = data->dolevels;
            snprintf(mat, STRLEN, "%s", data->mat);
            cl_copy(&conds, &data->conds);
            createall(mat, &conds, false, 0, 0, 0, dolevels);
            cl_free(&conds);
            break;
        }
        case A_DELETED:
            break;
        }
    }
    updatelist_clear();
}

int findupdate(int unitid, PendingUpdate *out, int max) {
    int n = 0;
    for (int i = 0; i < updatelist.count; i++) {
        const Action *a = &updatelist.items[i];
        if (a->unitid == unitid && a->style == A_UPDATE) {
            if (n < max) { out[n].x = a->x; out[n].y = a->y; out[n].dir = a->dir; }
            n++;
        }
    }
    return n < max ? n : max;
}