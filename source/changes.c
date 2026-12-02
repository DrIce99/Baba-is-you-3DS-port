#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "baba.h"

IconChangeList levelnum_changes;

static ChangeData *changes_get_or_create(const char *target) {
    ChangeData *c = sm_get(&changes, target);
    if (!c) {
        c = calloc(1, sizeof *c);
        c->root = -1;
        sm_set(&changes, target, c);
    }
    return c;
}

static const char *root_str(int root) { return root == 1 ? "1" : "0"; }

/* Note: in Lua colour/activecolour/tiling/type/layer were compared as strings against
   tables or numbers, so they were never considered "default" and were always kept.
   This behavior is preserved: only name, image, unittype and root are compared. */
static void set_field(char *dst, const char *value, const char *def) {
    if (!value || !value[0]) return;
    if (def && streq(value, def)) dst[0] = 0;
    else snprintf(dst, STRLEN, "%s", value);
}

void savechange(const char *target, const ChangeParams *p, int updateid) {
    ChangeData *c = changes_get_or_create(target);
    TileData *def = sm_get(&tileslist, target);

    if (p->name && p->name[0]) {
        snprintf(c->name, STRLEN, "%s", p->name);
        if (def && streq(p->name, def->name)) {
            c->name[0] = 0;
        } else if (def) {
            char *uid = sm_get(&unitreference, def->name);
            if (uid) {
                sm_set(&unitreference, c->name, uid);
                sm_remove(&unitreference, def->name);
            }
        }
    }

    set_field(c->image, p->image, def ? def->sprite : NULL);
    set_field(c->colour, p->colour, NULL);
    set_field(c->activecolour, p->activecolour, NULL);
    set_field(c->tiling, p->tiling, NULL);
    set_field(c->type, p->type, NULL);
    set_field(c->unittype, p->unittype, def ? def->unittype : NULL);
    set_field(c->layer, p->layer, NULL);

    if (p->root >= 0) {
        c->root = p->root;
        if (def && p->root == (def->sprite_in_root ? 1 : 0)) c->root = -1;
    }

    if (updateid != 0) dochanges(updateid);
    else MF_alert("updateid == 0, changes.lua line 124");
}

void savechange_levelnum(int icon, const char *file, int root, int updateid) {
    IconChange *ic = NULL;
    for (int i = 0; i < levelnum_changes.count; i++)
        if (levelnum_changes.items[i].icon == icon) ic = &levelnum_changes.items[i];

    if (!ic) {
        IconChange n;
        memset(&n, 0, sizeof n);
        n.icon = icon;
        PUSH(&levelnum_changes, n);
        ic = &levelnum_changes.items[levelnum_changes.count - 1];
    }
    snprintf(ic->file, STRLEN, "%s", file ? file : "");
    ic->root = root;

    if (updateid != 0) dochanges(updateid);
    else MF_alert("updateid == 0, changes.lua line 124");
}

void storechanges(void) {
    char changedobjects[USTRLEN] = "";
    char key[STRLEN * 2];

    for (int i = 0; i < levelnum_changes.count; i++) {
        IconChange *ic = &levelnum_changes.items[i];
        snprintf(key, sizeof key, "%dfile", ic->icon);
        MF_store("level", "icons", key, ic->file);
        snprintf(key, sizeof key, "%droot", ic->icon);
        MF_store("level", "icons", key, root_str(ic->root));
    }

    SMIter it = sm_iter(&changes);
    const char *target;
    void *val;
    while (sm_next(&it, &target, &val)) {
        ChangeData *c = val;
        struct { const char *field; const char *value; } f[] = {
            { "name", c->name }, { "image", c->image }, { "colour", c->colour },
            { "tiling", c->tiling }, { "type", c->type }, { "unittype", c->unittype },
            { "activecolour", c->activecolour }, { "layer", c->layer },
        };
        for (size_t k = 0; k < sizeof f / sizeof f[0]; k++)
            if (f[k].value[0]) {
                snprintf(key, sizeof key, "%s_%s", target, f[k].field);
                MF_store("level", "tiles", key, f[k].value);
            }
        if (c->root >= 0) {
            snprintf(key, sizeof key, "%s_root", target);
            MF_store("level", "tiles", key, root_str(c->root));
        }

        size_t L = strlen(changedobjects);
        snprintf(changedobjects + L, sizeof changedobjects - L, "%s,", target);
    }

    snprintf(editor->strings[CHANGEDOBJECTS], USTRLEN, "%s", changedobjects);
    MF_store("level", "tiles", "changed", changedobjects);
}

void restoredefaults(void) {
    for (int i = 0; i < levelnum_changes.count; i++) {
        int thisid = MF_create("Editor_levelnum");
        MF_defaultsprite(thisid, 31, levelnum_changes.items[i].icon, "icon");
        MF_cleanremove(thisid);
    }
    free(levelnum_changes.items);
    memset(&levelnum_changes, 0, sizeof levelnum_changes);

    SMIter it = sm_iter(&changes);
    const char *target;
    void *val;
    while (sm_next(&it, &target, &val)) {
        ChangeData *c = val;
        TileData *td = sm_get(&tileslist, target);
        int thisid = MF_create(target);
        bool root = td ? td->sprite_in_root : false;

        free(sm_remove(&objectcolours, target));

        if (c->name[0] && td) {
            char *uid = sm_get(&unitreference, c->name);
            if (uid) {
                sm_set(&unitreference, td->name, uid);
                sm_remove(&unitreference, c->name);
            }
        }

        MF_restoredefaults(thisid, td ? td->sprite : "", root);
        MF_cleanremove(thisid);
    }
    sm_clear(&changes, free);
}

void dospritechanges(const char *name) {
    TileData *td = sm_get(&tileslist, name);
    if (!td) { babalog("No object with name %s", name); return; }

    int thisid = MF_create(name);
    ChangeData *c = sm_get(&changes, name);
    if (c) {
        bool root = td->sprite_in_root;
        bool croot = (c->root >= 0) ? (c->root == 1) : root;
        if (c->image[0]) {
            MF_restoredefaults(thisid, td->sprite, root);
            MF_changesprite(thisid, c->image, croot);
        }
    }
    MF_cleanremove(thisid);
}

/* "c1,c2": split at the last comma */
static bool parse_colour(const char *s, int *c1, int *c2) {
    const char *comma = strrchr(s, ',');
    if (!comma) return false;
    *c1 = atoi(s);
    *c2 = atoi(comma + 1);
    return true;
}

void dochanges(int unitid) {
    Unit *unit = MF_getunit(unitid);
    const char *realname = unit->className;
    ChangeData *c = sm_get(&changes, realname);
    if (!c) return;

    if (c->name[0]) {
        snprintf(unit->strings[UNITNAME], USTRLEN, "%s", c->name);
        snprintf(unit->strings[NAME], USTRLEN, "%s", strncmp(c->name, "text_", 5) == 0 ? c->name + 5 : c->name);
        if (!sm_get(&unitreference, c->name)) sm_set(&unitreference, c->name, xstrdup(realname));
    }

    int c1, c2;
    if (c->colour[0]) {
        if (parse_colour(c->colour, &c1, &c2)) addobjectcolour(realname, "colour", c1, c2);
        else MF_print("New object colour formatted wrong!");
    }
    if (c->activecolour[0]) {
        if (parse_colour(c->activecolour, &c1, &c2)) addobjectcolour(realname, "active", c1, c2);
        else MF_print("New object active colour formatted wrong!");
    }

    if (c->tiling[0])   unit->values[TILING] = atoi(c->tiling);
    if (c->type[0])     unit->values[TYPE] = atoi(c->type);
    if (c->unittype[0]) snprintf(unit->strings[UNITTYPE], USTRLEN, "%s", c->unittype);
    if (c->layer[0])    unit->values[ZLAYER] = atoi(c->layer);
}

void dochanges_full(const char *name) {
    if (!sm_get(&tileslist, name)) { babalog("No object with name %s", name); return; }

    char changedobjects[USTRLEN] = "";
    SMIter it = sm_iter(&changes);
    const char *k;
    while (sm_next(&it, &k, NULL)) {
        size_t L = strlen(changedobjects);
        snprintf(changedobjects + L, sizeof changedobjects - L, "%s,", k);
    }

    dospritechanges(name);
    snprintf(editor->strings[CHANGEDOBJECTS], USTRLEN, "%s", changedobjects);

    for (int i = 0; i < units.count; i++) {
        Unit *u = units.items[i];
        if (streq(u->className, name)) {
            dochanges(u->fixed);
            dynamic(u->fixed, NULL, 0);
        }
    }
}

void resetchanges(int unitid) {
    Unit *unit = MF_getunit(unitid);
    const char *name = unit->className;
    TileData *td = sm_get(&tileslist, name);
    bool root = td ? td->sprite_in_root : false;

    free(sm_remove(&changes, name));
    free(sm_remove(&objectcolours, name));

    MF_restoredefaults(unitid, td ? td->sprite : "", root);
    getmetadata(unit);
    updateunitcolour(unitid, true);
    updatecolours(true);
}

void addchange(int unitid) {
    Unit *unit = MF_getunit(unitid);
    const char *name = unit->className;
    TileData *def = sm_get(&tileslist, name);

    static const char *things[9] = { "name", "image", "colour", "tiling", "type", "unittype", "activecolour", "root", "layer" };
    char values[9][STRLEN];
    char key[STRLEN * 2];
    ChangeParams p;
    memset(&p, 0, sizeof p);

    for (int i = 0; i < 9; i++) {
        snprintf(key, sizeof key, "%s_%s", name, things[i]);
        snprintf(values[i], STRLEN, "%s", MF_read("level", "tiles", key));   /* copy: MF_read may reuse its buffer */
    }

    p.name = values[0]; p.image = values[1]; p.colour = values[2]; p.tiling = values[3];
    p.type = values[4]; p.unittype = values[5]; p.activecolour = values[6]; p.layer = values[8];

    if (values[7][0]) {
        if (streq(values[7], "1")) p.root = 1;
        else if (streq(values[7], "0")) p.root = 0;
        else { babalog("Root contains garbage data in addchange() for %s", def ? def->name : name); p.root = -1; }
    } else {
        p.root = def && def->sprite_in_root ? 1 : 0;
    }

    savechange(name, &p, unitid);
}