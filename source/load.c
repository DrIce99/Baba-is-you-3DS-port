#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "baba.h"

Unit *editor2;
StrMap tilereference, operators;

static StrList *operator_list(const char *key) {
    StrList *l = sm_get(&operators, key);
    if (!l) { l = calloc(1, sizeof *l); sm_set(&operators, key, l); }
    return l;
}

void setupmenu(int editorid, int editor2id) {
    editor = MF_getunit(editorid);
    editor2 = MF_getunit(editor2id);
    menu_init("intro");
    restoredefaults();   /* Lua: changes = {} */
}

void generatetiles(void) {
    sm_clear(&tilereference, free);
    sm_set(&tilereference, "0,0", xstrdup(""));

    SMIter it = sm_iter(&tileslist);
    const char *cls;
    void *val;
    while (sm_next(&it, &cls, &val)) {
        TileData *tile = val;
        char id[32];
        snprintf(id, sizeof id, "%d,%d", tile->tile[0], tile->tile[1]);
        free(sm_remove(&tilereference, id));
        sm_set(&tilereference, id, xstrdup(cls));

        if (tile->type == 1 || tile->type == 3 || tile->type == 7 || tile->type == 6) {
            const char *name = strlen(tile->name) > 5 ? tile->name + 5 : "";
            sl_push(operator_list("all"), name);

            if (tile->operatortype[0]) {
                const char *optype = tile->operatortype;
                sl_push(operator_list(optype), name);

                if (strncmp(optype, "cond", 4) == 0) {
                    CondData *cd = sm_get(&conditions, name);
                    if (!cd) { cd = calloc(1, sizeof *cd); sm_set(&conditions, name, cd); }

                    if (streq(optype, "cond_arg")) {
                        cd->arguments = true;
                        cd->argtype.count = 0;
                        if (tile->argtype.count > 0) il_append(&cd->argtype, &tile->argtype);
                        else il_push(&cd->argtype, 0);
                        for (int a = 0; a < tile->argextra.count; a++) sl_push(&cd->argextra, tile->argextra.data[a]);
                    } else {
                        cd->arguments = false;
                    }
                }
            }
        }
    }
}

void worldinit(void) {
    sm_clear(&unitreference, free);

    SMIter it = sm_iter(&tileslist);
    const char *cls;
    void *val;
    while (sm_next(&it, &cls, &val)) {
        TileData *tile = val;
        int thisid = MF_create(cls);
        const char *name = tile->name[0] ? tile->name : "error";
        const char *sprite = tile->sprite[0] ? tile->sprite : name;
        MF_changesprite(thisid, sprite, tile->sprite_in_root);
        MF_cleanremove(thisid);

        if (!streq(name, "error")) {
            free(sm_remove(&unitreference, name));
            sm_set(&unitreference, name, xstrdup(cls));
        }
    }
    free(sm_remove(&unitreference, "level"));
    sm_set(&unitreference, "level", xstrdup("level"));
}

const char *loadtile(int x, int y) {
    char id[32];
    snprintf(id, sizeof id, "%d,%d", x, y);
    const char *r = sm_get(&tilereference, id);
    if (r) return r;
    babalog("Couldn't find object with tile id: %d, %d", x, y);
    return "error";
}

void firstlevel(void) {
    char world[USTRLEN], level[USTRLEN];
    snprintf(world, sizeof world, "%s", generaldata->strings[WORLD]);
    snprintf(level, sizeof level, "%s", generaldata->strings[CURRLEVEL]);
    generaldata->strings[CURRLEVEL][0] = 0;

    if (level[0]) return;   /* as in Lua: CURRLEVEL stays empty in this case */

    char flevel[USTRLEN], slevel[USTRLEN];
    snprintf(flevel, sizeof flevel, "%s", MF_read("world", "general", "firstlevel"));
    snprintf(slevel, sizeof slevel, "%s", MF_read("world", "general", "start"));

    int fstatus = atoi(MF_read("save", world, flevel));
    int intro = atoi(MF_read("save", world, "intro"));

    if (flevel[0]) {
        if (fstatus < 3) {
            sublevel(slevel, 0, 0);
            sublevel(flevel, 0, 0);
            snprintf(generaldata->strings[CURRLEVEL], USTRLEN, "%s", flevel);
            snprintf(generaldata->strings[PARENT], USTRLEN, "%s", slevel);
            if (streq(world, "baba") && intro == 0) MF_intro();
        } else if (fstatus == 3) {
            snprintf(generaldata->strings[CURRLEVEL], USTRLEN, "%s", slevel);
        }
    } else if (slevel[0]) {
        snprintf(generaldata->strings[CURRLEVEL], USTRLEN, "%s", slevel);
        sublevel(slevel, 0, 0);
    }
}