#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "baba.h"

typedef enum {
    U_UPDATE, U_REMOVE, U_CREATE, U_DONE, U_VISIBILITY,
    U_LEVELUPDATE, U_MAPROTATION, U_MAPCURSOR, U_COLOUR
} UndoStyle;

/* One undo line. v[k] holds the numeric value at Lua index k, so the code below
   reads line[3], line[9], ... exactly as undo.lua does. */
typedef struct {
    UndoStyle style;
    char name[STRLEN];                       /* line[2] when it is a name */
    double v[16];
    char levelfile[USTRLEN], levelname[USTRLEN], colour[USTRLEN], clearcolour[USTRLEN];
    bool maplevel;
} UndoLine;

typedef struct { UndoLine *items; int count, cap; IntList wordunits; } UndoFrame;

/* items[count-1] is Lua undobuffer[1] (the newest frame) */
static struct { UndoFrame *items; int count, cap; } undobuffer;

IntList paradox;   /* never filled by the provided scripts (the line in convert.lua is commented out) */

static void frame_free(UndoFrame *f) {
    free(f->items);
    il_free(&f->wordunits);
    memset(f, 0, sizeof *f);
}

static UndoFrame *top_frame(void) {
    return undobuffer.count > 0 ? &undobuffer.items[undobuffer.count - 1] : NULL;
}

void undo_reset(void) {
    for (int i = 0; i < undobuffer.count; i++) frame_free(&undobuffer.items[i]);
    undobuffer.count = 0;
}

int undobuffer_count(void) { return undobuffer.count; }

void undostate(bool state) { doundo = state; }

void newundo(void) {
    if (!updateundo || !doundo) {
        if (undobuffer.count > 0) frame_free(&undobuffer.items[--undobuffer.count]);
    } else {
        generaldata2->values[UNDOTOOLTIPTIMER] = 0;
    }

    UndoFrame f;
    memset(&f, 0, sizeof f);
    PUSH(&undobuffer, f);

    UndoFrame *t = top_frame();
    for (int i = 0; i < wordunits.count; i++)
        il_push(&t->wordunits, VI(MF_getunit(wordunits.items[i].unitid), ID));

    updateundo = false;
}

static void addundo(const UndoLine *line) {
    if (!doundo) return;
    if (undobuffer.count == 0) {             /* Lua would crash here */
        UndoFrame f;
        memset(&f, 0, sizeof f);
        PUSH(&undobuffer, f);
    }
    /* Lua inserted at the front; here lines are appended and replayed backwards */
    PUSH(top_frame(), *line);
}

static UndoLine newline(UndoStyle style, const char *name) {
    UndoLine l;
    memset(&l, 0, sizeof l);
    l.style = style;
    if (name) snprintf(l.name, STRLEN, "%s", name);
    return l;
}

/* ---- typed equivalents of addundo({...}) ---- */
void undo_update(const char *name, int oldx, int oldy, int olddir, int x, int y, int dir, int id) {
    UndoLine l = newline(U_UPDATE, name);
    l.v[3] = oldx; l.v[4] = oldy; l.v[5] = olddir;
    l.v[6] = x;    l.v[7] = y;    l.v[8] = dir;
    l.v[9] = id;
    addundo(&l);
}

void undo_create(const char *name, int id, int baseid) {
    UndoLine l = newline(U_CREATE, name);
    l.v[3] = id;
    l.v[4] = baseid;
    addundo(&l);
}

void undo_remove(const Unit *u, int baseid) {
    UndoLine l = newline(U_REMOVE, u->strings[UNITNAME]);
    l.v[3] = VI(u, XPOS);
    l.v[4] = VI(u, YPOS);
    l.v[5] = VI(u, DIR);
    l.v[6] = VI(u, ID);
    l.v[7] = baseid;                         /* -1 = nil, as `line[7] or -1` */
    snprintf(l.levelfile, USTRLEN, "%s", u->strings[U_LEVELFILE]);
    snprintf(l.levelname, USTRLEN, "%s", u->strings[U_LEVELNAME]);
    l.v[10] = u->values[VISUALLEVEL];
    l.v[11] = u->values[COMPLETED];
    l.v[12] = u->values[VISUALSTYLE];
    l.maplevel = u->flags[MAPLEVEL];
    snprintf(l.colour, USTRLEN, "%s", u->strings[COLOUR]);
    snprintf(l.clearcolour, USTRLEN, "%s", u->strings[CLEARCOLOUR]);
    addundo(&l);
}

void undo_visibility(const char *name, int id, int visible) {
    UndoLine l = newline(U_VISIBILITY, name);
    l.v[3] = id;
    l.v[4] = visible;
    addundo(&l);
}

void undo_colour(int id, int c1, int c2, int a) {
    UndoLine l = newline(U_COLOUR, NULL);
    l.v[2] = id; l.v[3] = c1; l.v[4] = c2; l.v[5] = a;
    addundo(&l);
}

void undo_done(const Unit *u) {
    UndoLine l = newline(U_DONE, u->strings[UNITNAME]);
    l.v[3] = VI(u, XPOS); l.v[4] = VI(u, YPOS); l.v[5] = VI(u, DIR);
    l.v[6] = VI(u, ID);   l.v[7] = u->fixed;    l.v[8] = u->values[FLOAT];
    addundo(&l);
}

void undo_levelupdate(double ox, double oy, double nx, double ny, int olddir, int newdir) {
    UndoLine l = newline(U_LEVELUPDATE, NULL);
    l.v[2] = ox; l.v[3] = oy; l.v[4] = nx; l.v[5] = ny; l.v[6] = olddir; l.v[7] = newdir;
    addundo(&l);
}

void undo_maprotation(int oldrot, int newrot, int newdir) {
    UndoLine l = newline(U_MAPROTATION, NULL);
    l.v[2] = oldrot; l.v[3] = newrot; l.v[4] = newdir;
    addundo(&l);
}

void undo_mapcursor(double l3, double l4, double l5, double l10) {
    UndoLine l = newline(U_MAPCURSOR, NULL);
    l.v[3] = l3; l.v[4] = l4; l.v[5] = l5; l.v[10] = l10;
    addundo(&l);
}

/* ---- undo ---- */
static void check_wordunit(const UndoFrame *f, double id) {
    if (il_contains(&f->wordunits, (int)id)) updatecode = 1;
}

void undo(void) {
    if (undobuffer.count <= 1) return;

    int curidx = undobuffer.count - 2;      /* Lua undobuffer[2] */
    UndoFrame *cur = &undobuffer.items[curidx];

    for (int i = cur->count - 1; i >= 0; i--) {
        UndoLine *line = &cur->items[i];

        switch (line->style) {
        case U_UPDATE: {
            int uid = (int)line->v[9];
            if (il_contains(&paradox, uid)) {
                particles("hot", line->v[3], line->v[4], 1, 1, 1, 1, 1);
                break;
            }
            int unitid = getunitid(uid);
            if (unitid == 0) break;
            Unit *unit = MF_getunit(unitid);

            int oldx = VI(unit, XPOS), oldy = VI(unit, YPOS);
            int x = (int)line->v[3], y = (int)line->v[4];
            unit->values[XPOS] = x;
            unit->values[YPOS] = y;
            unit->values[DIR] = line->v[5];
            unit->values[POSITIONING] = 0;

            updateunitmap(unitid, oldx, oldy, x, y, unit->strings[UNITNAME]);
            dynamic(unitid, NULL, 0);
            dynamicat(oldx, oldy);

            if (abs(oldx - x) + abs(oldy - y) == 1 && VI(unit, TILING) == 2) {
                unit->values[VISUALDIR] = (VI(unit, VISUALDIR) - 1 + 4) % 4;
                unit->direction = VI(unit, DIR) * 8 + VI(unit, VISUALDIR);
            }
            if (streq(unit->strings[UNITTYPE], "text")) updatecode = 1;
            check_wordunit(cur, line->v[9]);
            break;
        }

        case U_REMOVE: {
            int uid = (int)line->v[6], baseuid = (int)line->v[7];
            if (il_contains(&paradox, uid) || il_contains(&paradox, baseuid)) {
                particles("hot", line->v[3], line->v[4], 1, 1, 1, 1, 1);
                break;
            }

            int x = (int)line->v[3], y = (int)line->v[4];
            bool iscursor = streq(line->name, "cursor");
            int unitid;

            if (!iscursor) {
                const char *unitname = sm_get(&unitreference, line->name);
                if (!unitname) { babalog("undo: no className for %s", line->name); break; }
                unitid = MF_emptycreate(unitname, x, y);
            } else {
                unitid = MF_specialcreate("Editor_selector");
                setundo(1);
            }

            Unit *unit = MF_getunit(unitid);
            unit->values[ONLINE] = 1;
            unit->values[XPOS] = x;
            unit->values[YPOS] = y;
            unit->values[DIR] = line->v[5];
            unit->values[ID] = line->v[6];
            unit->flags[9] = true;
            if (iscursor) unit->values[POSITIONING] = 7;

            snprintf(unit->strings[U_LEVELFILE], USTRLEN, "%s", line->levelfile);
            snprintf(unit->strings[U_LEVELNAME], USTRLEN, "%s", line->levelname);
            unit->flags[MAPLEVEL] = line->maplevel;
            unit->values[VISUALLEVEL] = line->v[10];
            unit->values[VISUALSTYLE] = line->v[12];
            unit->values[COMPLETED] = line->v[11];
            snprintf(unit->strings[COLOUR], USTRLEN, "%s", line->colour);
            snprintf(unit->strings[CLEARCOLOUR], USTRLEN, "%s", line->clearcolour);

            if (streq(unit->className, "level")) MF_setcolourfromstring(unitid, line->colour);

            if (!iscursor) {
                addunit_ex(unitid, true);
                addunitmap(unitid, x, y, unit->strings[UNITNAME]);
                dynamic(unitid, NULL, 0);
            } else {
                MF_setcolour(unitid, 4, 2);
                unit->visible = true;
                unit->layer = 2;
            }

            if (streq(unit->strings[UNITTYPE], "text")) updatecode = 1;
            check_wordunit(cur, line->v[6]);

            if (hasfeature(line->name, "is", "hide", unitid, 0, 0)) unit->visible = false;
            break;
        }

        case U_CREATE: {
            int uid = (int)line->v[3];
            if (il_contains(&paradox, uid)) break;

            int unitid = 0;
            if (!streq(line->name, "cursor")) {
                unitid = getunitid(uid);
            } else {
                IntList cursors = {0};
                MF_getmapcursor(&cursors);
                for (int a = 0; a < cursors.count; a++)
                    if (VI(MF_getunit(cursors.data[a]), ID) == uid) unitid = cursors.data[a];
                il_free(&cursors);
            }
            if (unitid == 0) break;   /* Lua would index a nil object here */

            Unit *unit = MF_getunit(unitid);
            int x = VI(unit, XPOS), y = VI(unit, YPOS);
            bool istext = streq(unit->strings[UNITTYPE], "text");

            delunit(unitid);
            MF_remove(unitid);
            dynamicat(x, y);

            if (istext) updatecode = 1;
            check_wordunit(cur, line->v[3]);
            break;
        }

        case U_DONE: {
            int unitid = (int)line->v[7];
            Unit *unit = MF_getunit(unitid);
            unit->values[FLOAT] = line->v[8];
            unit->angle = 0;
            unit->values[POSITIONING] = 0;
            unit->values[VAL_A] = 0;
            unit->values[VISUALLEVEL] = 0;
            unit->flags[DEAD] = false;
            addunit_ex(unitid, true);
            break;
        }

        case U_VISIBILITY: {
            int uid = (int)line->v[3];
            if (il_contains(&paradox, uid)) break;
            int unitid = getunitid(uid);
            if (unitid == 0) break;
            Unit *unit = MF_getunit(unitid);
            if ((int)line->v[4] == 0) unit->visible = true;
            else if ((int)line->v[4] == 1) unit->visible = false;
            break;
        }

        case U_LEVELUPDATE:
            MF_setroomoffset(line->v[2], line->v[3]);
            mapdir = (int)line->v[6];
            break;

        case U_MAPROTATION:
            maprotation = (int)line->v[2];
            MF_levelrotation(maprotation);
            break;

        case U_MAPCURSOR:
            MF_setmapcursor(line->v[3], line->v[4], line->v[5], line->v[10]);
            break;

        case U_COLOUR: {
            int unitid = getunitid((int)line->v[2]);
            if (unitid == 0) break;
            MF_setcolour(unitid, (int)line->v[3], (int)line->v[4]);
            MF_getunit(unitid)->values[VAL_A] = line->v[5];
            break;
        }
        }
    }

    /* the newest frame inherits the word units of the undone one */
    cur = &undobuffer.items[curidx];
    UndoFrame *next = top_frame();
    next->wordunits.count = 0;
    il_append(&next->wordunits, &cur->wordunits);

    frame_free(cur);
    memmove(&undobuffer.items[curidx], &undobuffer.items[curidx + 1],
            (size_t)(undobuffer.count - curidx - 1) * sizeof(UndoFrame));
    undobuffer.count--;
}