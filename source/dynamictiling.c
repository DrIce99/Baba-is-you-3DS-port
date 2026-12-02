/* dynamictiling.c */
#include "baba.h"

#define MAX_EXTRA 16

int dynamictile(int unitid, int x, int y, const char *name, const char *const *extra_, int nextra_) {
    (void)unitid;
    const char *extra[MAX_EXTRA];
    int n = 0;
    extra[n++] = name;
    extra[n++] = "edge";
    extra[n++] = "level";
    for (int a = 0; a < nextra_ && n < MAX_EXTRA; a++) extra[n++] = extra_[a];

    int result = 0;
    for (int i = 0; i < 4; i++) {
        int ox = ndirs[i][0], oy = ndirs[i][1];
        int tileid = (x + ox) + (y + oy) * roomsizex;
        bool found = false;

        for (int c = 0; c < n; c++)
            if (uth_get(tileid, extra[c]) > 0) found = true;

        bool border = (x + ox == 0) || (y + oy == 0) || (x + ox == roomsizex - 1) || (y + oy == roomsizey - 1);

        if (found || border) result += 1 << i;
    }
    return result;
}

void dynamictiling(void) {
    for (int i = 0; i < tiledunits.count; i++) {
        Unit *u = MF_getunit(tiledunits.data[i]);
        if (VI(u, TILING) == 1)
            u->direction = dynamictile(u->fixed, VI(u, XPOS), VI(u, YPOS), u->strings[UNITNAME], NULL, 0);
    }
}

void dynamic(int id, const char *const *extra_, int nextra_) {
    Unit *unit = MF_getunit(id);
    if (VI(unit, TILING) != 1) return;

    int x = VI(unit, XPOS), y = VI(unit, YPOS);
    const char *name = unit->strings[UNITNAME];

    /* Lua passes the already-augmented list here (duplicates are harmless) */
    const char *extra[MAX_EXTRA];
    int n = 0;
    extra[n++] = name;
    extra[n++] = "edge";
    extra[n++] = "level";
    for (int a = 0; a < nextra_ && n < MAX_EXTRA; a++) extra[n++] = extra_[a];

    unit->direction = dynamictile(id, x, y, name, extra, n);

    for (int i = 0; i < 4; i++) {
        int ox = ndirs[i][0], oy = ndirs[i][1];
        IntList *tile = tile_at((x + ox) + (y + oy) * roomsizex);
        if (!tile) continue;

        for (int a = 0; a < tile->count; a++) {
            Unit *t = MF_getunit(tile->data[a]);
            if (streq(t->strings[UNITNAME], name) && VI(t, TILING) == 1)
                t->direction = dynamictile(t->fixed, x + ox, y + oy, name, extra_, nextra_);
        }
    }
}

void dynamicat(int x, int y) {
    for (int i = 0; i < 4; i++) {
        int ox = ndirs[i][0], oy = ndirs[i][1];
        IntList tiles = {0};
        findallhere(x + ox, y + oy, 0, false, &tiles);

        for (int a = 0; a < tiles.count; a++) {
            Unit *t = MF_getunit(tiles.data[a]);
            if (VI(t, TILING) == 1)
                t->direction = dynamictile(t->fixed, x + ox, y + oy, t->strings[UNITNAME], NULL, 0);
        }
        il_free(&tiles);
    }
}