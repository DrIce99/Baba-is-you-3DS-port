#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "platform3ds.h"

/* ======================= .l reader ======================= */
typedef struct { const unsigned char *p; size_t n, pos; bool err; } Reader;

static unsigned rd_u8(Reader *r) {
    if (r->pos + 1 > r->n) { r->err = true; return 0; }
    return r->p[r->pos++];
}
static unsigned rd_u16(Reader *r) {
    if (r->pos + 2 > r->n) { r->err = true; return 0; }
    unsigned v = r->p[r->pos] | (r->p[r->pos + 1] << 8);
    r->pos += 2;
    return v;
}
static unsigned rd_u32(Reader *r) {
    if (r->pos + 4 > r->n) { r->err = true; return 0; }
    unsigned v = r->p[r->pos] | (r->p[r->pos + 1] << 8) | (r->p[r->pos + 2] << 16) | ((unsigned)r->p[r->pos + 3] << 24);
    r->pos += 4;
    return v;
}
static bool rd_tag(Reader *r, const char *tag) {
    if (r->pos + 4 > r->n || memcmp(r->p + r->pos, tag, 4) != 0) return false;
    r->pos += 4;
    return true;
}
/* skips the per-layer parameters (33 bytes in version 261) without depending on their exact layout */
static bool rd_find(Reader *r, const char *tag, size_t limit) {
    for (size_t i = r->pos; i + 4 <= r->n && i < r->pos + limit; i++)
        if (memcmp(r->p + i, tag, 4) == 0) { r->pos = i + 4; return true; }
    r->err = true;
    return false;
}
static unsigned char *rd_zlib(Reader *r, size_t expected) {
    unsigned csize = rd_u32(r);
    if (r->err || r->pos + csize > r->n) { r->err = true; return NULL; }
    unsigned char *out = malloc(expected ? expected : 1);
    uLongf dlen = (uLongf)expected;
    if (uncompress(out, &dlen, r->p + r->pos, csize) != Z_OK || dlen != expected) {
        free(out);
        r->err = true;
        return NULL;
    }
    r->pos += csize;
    return out;
}

typedef struct { unsigned w, h; unsigned char *tiles; unsigned char *dirs; } Layer;   /* tiles: u16 LE per cell */
typedef struct { unsigned version; int nlayers; Layer layers[3]; } LevelData;

static void level_free(LevelData *lv) {
    for (int i = 0; i < lv->nlayers; i++) { free(lv->layers[i].tiles); free(lv->layers[i].dirs); }
    memset(lv, 0, sizeof *lv);
}

static bool read_layers(Reader *r, LevelData *lv) {
    int count = (int)rd_u16(r);
    for (int z = 0; z < count && !r->err; z++) {
        Layer L;
        memset(&L, 0, sizeof L);
        L.w = rd_u32(r);
        L.h = rd_u32(r);
        if (r->err || L.w == 0 || L.h == 0 || L.w > 256 || L.h > 256) return false;

        if (!rd_find(r, "MAIN", 128)) return false;
        L.tiles = rd_zlib(r, (size_t)L.w * L.h * 2);
        if (!L.tiles) return false;

        if (rd_tag(r, "DATA")) {
            unsigned n = rd_u8(r);
            for (unsigned k = 0; k < n && !r->err; k++) {
                unsigned type = rd_u32(r);
                unsigned char *d = rd_zlib(r, (size_t)L.w * L.h);
                if (type == 0 && !L.dirs) L.dirs = d;   /* type 0: directions */
                else free(d);
            }
        }
        if (lv->nlayers < 3) lv->layers[lv->nlayers++] = L;
        else { free(L.tiles); free(L.dirs); }
    }
    return !r->err && lv->nlayers > 0;
}

static bool read_l(const char *world, const char *name, LevelData *lv) {
    char path[USTRLEN * 2];
    snprintf(path, sizeof path, ROMFS_DIR "Data/Worlds/%s/%s.l", world, name);
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;

    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    unsigned char *buf = malloc((size_t)size);
    bool ok = buf && fread(buf, 1, (size_t)size, fp) == (size_t)size;
    fclose(fp);

    memset(lv, 0, sizeof *lv);
    Reader r = { buf, (size_t)size, 0, false };

    if (ok && size >= 10 && memcmp(buf, "ACHTUNG!", 8) == 0) {
        r.pos = 8;
        lv->version = rd_u16(&r);
        if (lv->version != 261) {
            char msg[64];
            snprintf(msg, sizeof msg, "level %s: unexpected version %u", name, lv->version);
            host_log(msg);
        }
        while (!r.err && r.pos + 8 <= r.n) {
            if (rd_tag(&r, "LAYR")) {
                rd_u32(&r);                          /* chunk size: covers all layers */
                ok = read_layers(&r, lv);
                break;
            }
            r.pos += 4;                              /* other chunk (e.g. "MAP "): skip */
            unsigned sz = rd_u32(&r);
            r.pos += sz;
        }
    } else {
        ok = false;
    }

    free(buf);
    if (!ok || lv->nlayers == 0) { level_free(lv); return false; }
    return true;
}

/* ======================= .ld parts ======================= */
static void apply_changes(void) {
    StrList changed = {0};
    MF_parsestring(MF_read("level", "tiles", "changed"), &changed);
    for (int i = 0; i < changed.count; i++) {
        if (!sm_get(&tileslist, changed.data[i])) continue;
        int tmp = MF_create(changed.data[i]);   /* addchange() needs a unit of that class */
        getmetadata(MF_getunit(tmp));
        addchange(tmp);
        MF_cleanremove(tmp);
    }
    sl_free(&changed);
}

/* ======================= map content from .ld ======================= */
static const char *ldval(const char *group, int i, const char *field) {
    char key[48];
    snprintf(key, sizeof key, "%d%s", i, field);
    return MF_read("level", group, key);
}

static void setstr3(Unit *u, int idx, const char *s) { snprintf(u->strings[idx], USTRLEN, "%s", s ? s : ""); }

static void load_map_levels(void) {
    int n = atoi(MF_read("level", "general", "levels"));   /* entries beyond this are stale */
    for (int i = 0; i < n; i++) {
        int id = MF_create("level");
        Unit *u = MF_getunit(id);

        setstr3(u, UNITNAME, "level");
        setstr3(u, NAME, "level");
        setstr3(u, UNITTYPE, "object");
        u->values[TILING] = -1;
        u->values[ZLAYER] = 15;
        u->values[ONLINE] = 1;
        u->values[ID] = -1;

        u->values[XPOS] = atoi(ldval("levels", i, "X"));
        u->values[YPOS] = atoi(ldval("levels", i, "Y"));
        u->values[LAYER] = atoi(ldval("levels", i, "Z"));
        u->values[DIR] = atoi(ldval("levels", i, "dir"));
        u->values[COMPLETED] = atoi(ldval("levels", i, "state"));
        u->values[VISUALLEVEL] = atoi(ldval("levels", i, "number"));
        u->values[VISUALSTYLE] = atoi(ldval("levels", i, "style"));

        const char *colour = ldval("levels", i, "colour");
        const char *clear = ldval("levels", i, "clearcolour");
        setstr3(u, U_LEVELFILE, ldval("levels", i, "file"));
        setstr3(u, U_LEVELNAME, ldval("levels", i, "name"));
        setstr3(u, COLOUR, colour);
        setstr3(u, CLEARCOLOUR, clear[0] ? clear : colour);
        MF_setcolourfromstring(id, colour);

        addunit(id);
        checkmaplevel(id);
    }
}

static void load_specials(void) {
    int n = atoi(MF_read("level", "general", "specials"));
    for (int i = 0; i < n; i++) addspecial(i);

    /* addspecial() does not return the id: process every special object just created */
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (!streq(u->className, "specialobject") || VI(u, VAL_A) == 1) continue;
        u->values[VAL_A] = 1;                         /* mark as handled */

        StrList parts = {0}, data = {0};
        MF_parsestring(u->strings[PATH_OBJECT], &parts);
        for (int k = 1; k < parts.count; k++) sl_push(&data, parts.data[k]);
        if (parts.count > 0) handlespecial(id, parts.data[0], &data);
        sl_free(&parts);
        sl_free(&data);
    }
}

static void place_cursor(void) {
    const char *xs = MF_read("level", "general", "selectorX");
    const char *ys = MF_read("level", "general", "selectorY");
    if (!xs[0] || !ys[0]) return;
    int sx = atoi(xs), sy = atoi(ys);
    if (sx < 0 || sy < 0) return;                    /* -1: level without a cursor */

    /* coming back from a level: start on its icon (or on the object it was converted into,
       which keeps the level file) */
    const char *prev = generaldata2->strings[PREVIOUSLEVEL];
    for (int i = 0; prev[0] && i < units.count; i++) {
        Unit *u = units.items[i];
        if (streq(u->strings[U_LEVELFILE], prev)) {
            sx = VI(u, XPOS);
            sy = VI(u, YPOS);
        }
    }

    int id = MF_specialcreate("Editor_selector");
    Unit *c = MF_getunit(id);
    c->values[XPOS] = sx;
    c->values[YPOS] = sy;
    c->layer = 2;
    MF_setcolour(id, 4, 2);
}

/* cursor can move onto open levels and revealed paths */
static bool map_walkable(int x, int y) {
    IntList here = {0};
    bool ok = false;
    findallhere(x, y, 0, false, &here);
    for (int i = 0; i < here.count; i++)
        if (VI(MF_getunit(here.data[i]), COMPLETED) >= 2) ok = true;
    il_free(&here);
    return ok;
}

/* called by movecommand() at the end of each turn */
void MF_mapcursor(int ox, int oy, int dir) {
    (void)dir;
    IntList c = {0};
    MF_getmapcursor(&c);
    for (int i = 0; i < c.count; i++) {
        Unit *cu = MF_getunit(c.data[i]);
        int nx = VI(cu, XPOS) + ox, ny = VI(cu, YPOS) + oy;
        if ((ox || oy) && map_walkable(nx, ny)) {
            cu->values[XPOS] = nx;
            cu->values[YPOS] = ny;
        }
    }
    il_free(&c);
}

/* A on a map: enter the level under the cursor */
bool map_enter(void) {
    if (VI(editor, LEVELTYPE) != 1) return false;
    IntList c = {0};
    MF_getmapcursor(&c);
    if (c.count == 0) { il_free(&c); return false; }

    Unit *cu = MF_getunit(c.data[0]);
    IntList here = {0};
    findallhere(VI(cu, XPOS), VI(cu, YPOS), 0, false, &here);
    il_free(&c);

    for (int i = 0; i < here.count; i++) {
        Unit *u = MF_getunit(here.data[i]);
        if (streq(u->className, "level") && VI(u, COMPLETED) >= 2 && u->strings[U_LEVELFILE][0]) {
            char file[USTRLEN];
            int num = VI(u, VISUALLEVEL), style = VI(u, VISUALSTYLE);
            snprintf(file, sizeof file, "%s", u->strings[U_LEVELFILE]);
            il_free(&here);
            sublevel(file, num, style);
            transition_level(file);
            return true;
        }
    }
    il_free(&here);
    return false;
}

void MF_savepath(int id, int value) {
    Unit *u = MF_getunit(id);
    char key[USTRLEN + 32], v[8];
    snprintf(key, sizeof key, "%s,%d,%d", generaldata->strings[CURRLEVEL], VI(u, XPOS), VI(u, YPOS));
    snprintf(v, sizeof v, "%d", value);
    MF_store("save", generaldata->strings[WORLD], key, v);
}

/* ======================= bottom-screen info ======================= */
/* Map: id ("3", "b", "extra 2", or the .ld mapid such as "?" / "???") and name of the level under
   the cursor. Cached per unit: the level's .ld is read only when the cursor reaches another level. */
bool map_cursor_info(char *id, size_t idn, char *name, size_t namen) {
    static int lastunit;
    static char cid[USTRLEN], cname[USTRLEN];
    if (VI(editor, LEVELTYPE) != 1) return false;

    IntList c = {0}, here = {0};
    MF_getmapcursor(&c);
    if (c.count == 0) { il_free(&c); return false; }
    Unit *cu = MF_getunit(c.data[0]);
    findallhere(VI(cu, XPOS), VI(cu, YPOS), 0, false, &here);
    il_free(&c);

    Unit *lv = NULL;
    for (int i = 0; i < here.count; i++) {
        Unit *u = MF_getunit(here.data[i]);
        if (u->strings[U_LEVELFILE][0] && VI(u, COMPLETED) >= 1) lv = u;   /* level icon or converted object */
    }
    il_free(&here);
    if (!lv) return false;

    if (lv->fixed != lastunit) {
        lastunit = lv->fixed;
        snprintf(cname, sizeof cname, "%s", lv->strings[U_LEVELNAME]);

        char path[USTRLEN * 2], mapid[USTRLEN];
        snprintf(path, sizeof path, "Data/Worlds/%s/%s.ld", generaldata->strings[WORLD], lv->strings[U_LEVELFILE]);
        MF_setfile("level", path);
        snprintf(mapid, sizeof mapid, "%s", MF_read("level", "general", "mapid"));
        snprintf(path, sizeof path, "Data/Worlds/%s/%s.ld", generaldata->strings[WORLD], generaldata->strings[CURRLEVEL]);
        MF_setfile("level", path);

        int style = VI(lv, VISUALSTYLE), num = VI(lv, VISUALLEVEL);
        if (mapid[0]) snprintf(cid, sizeof cid, "%s", streq(mapid, "<empty>") ? "" : mapid);
        else if (style == 0) snprintf(cid, sizeof cid, "%d", num);
        else if (style == 1 && num >= 0 && num < 26) snprintf(cid, sizeof cid, "%c", 'a' + num);
        else if (style == 2 && num >= 0 && num < 10) snprintf(cid, sizeof cid, "extra %d", num + 1);
        else cid[0] = 0;                                   /* map icons: the name is enough */
    }
    snprintf(id, idn, "%s", cid);
    snprintf(name, namen, "%s", cname);
    return true;
}

/* Gallery (305level): IMAGE IS ONE ... selects an artwork. The pictures are not part of the
   game data in romfs, so only the caption is shown, on the bottom screen. */
static char art_caption[USTRLEN];
void MF_setart(int id, const char *t) {
    if (id <= 0 || !t || !t[0]) art_caption[0] = 0;
    else snprintf(art_caption, sizeof art_caption, "image %d: %s", id, t);
}
const char *art_text(void) { return art_caption; }

/* ======================= level conversions (LEVEL IS X) ======================= */
/* dolevelconversions() saves, for the parent map, "<world>_<map>_convert": converts = n and
   keys 0..n-1 = "levelfile,mat1,mat2,...". The original MMF re-applied them every time the map
   was loaded; handleconvertedlevels() turns that level's icon into the object(s). */
static void apply_saved_conversions(const char *map) {
    char grp[USTRLEN * 2], key[16];
    snprintf(grp, sizeof grp, "%s_%s_convert", generaldata->strings[WORLD], map);
    int n = atoi(MF_read("save", grp, "converts"));

    for (int i = 0; i < n; i++) {
        snprintf(key, sizeof key, "%d", i);
        StrList parts = {0}, mats = {0};
        MF_parsestring(MF_read("save", grp, key), &parts);
        for (int k = 1; k < parts.count; k++)
            if (parts.data[k][0]) sl_push(&mats, parts.data[k]);
        if (parts.count > 0 && parts.data[0][0] && mats.count > 0) {
            babalog("DIAG apply conversion %s -> %s (%d)", parts.data[0], mats.data[0], mats.count);
            handleconvertedlevels(parts.data[0], &mats);
        }
        sl_free(&parts);
        sl_free(&mats);
    }
}

/* ======================= map unlock animations ======================= */
static bool gates_pending;   /* map just loaded: check gates once the unlock animation is over */

/* A map is cleared when at least `unlockcount` of its levels are completed. The original did this
   in the MMF (not in the Lua scripts): the map's own save status becomes 3, so its icon on the
   parent map opens the paths around it, and <world>_clears counts it (some gates need it).
   Also catches saves that already qualified before this existed. */
static bool check_mapclear(const char *map) {
    int need = atoi(MF_read("level", "general", "unlockcount"));
    const char *world = generaldata->strings[WORLD];
    if (VI(editor, LEVELTYPE) != 1 || need <= 0 || atoi(MF_read("save", world, map)) >= 3) return false;

    int done = 0;
    for (int i = 0; i < units.count; i++)
        if (streq(units.items[i]->className, "level") && VI(units.items[i], COMPLETED) >= 3) done++;
    if (done < need) return false;

    char grp[USTRLEN], v[16];
    MF_store("save", world, map, "3");
    snprintf(grp, sizeof grp, "%s_clears", world);
    snprintf(v, sizeof v, "%d", atoi(MF_read("save", grp, "total")) + 1);
    MF_store("save", grp, "total", v);
    snprintf(host_mapclear, sizeof host_mapclear, "%s", map);   /* animated on the parent map */
    babalog("DIAG map clear %s (%d/%d levels), clears total %s", map, done, need, v);
    return true;
}

/* The MMF frame loop called these every frame while generaldata2.UNLOCK was set:
   2-3 unlockeffect (prize, hidden paths revealed step by step, neighbours opened),
   7 gateunlock. 4-6 (mapunlock: map cleared, unlocks on other maps) need MAPCLEAR, which is
   not set yet (see "contatore delle mappe completate"), and MF_loop("transition"). */
void map_anim_update(void) {
    if (!in_game() || VI(editor, LEVELTYPE) != 1) return;
    int unlock = VI(generaldata2, UNLOCK);

    if (unlock == 0) {
        if (!gates_pending) return;
        gates_pending = false;
        getgates();                                   /* sets IGNORE = 1 */
        if (gatelist.count > 0) {
            generaldata2->values[UNLOCK] = 7;
            generaldata2->values[UNLOCKTIMER] = 0;
        } else {
            generaldata->values[IGNORE] = 0;
        }
        return;
    }

    IntList c = {0};
    MF_getmapcursor(&c);
    int cursorid = c.count > 0 ? c.data[0] : 0;
    il_free(&c);

    if (unlock == 2 || unlock == 3) unlockeffect(generaldata2->fixed, cursorid);
    else if (unlock == 7) gateunlock(generaldata2->fixed, cursorid);
    else {                                            /* 4-6: not supported yet, don't lock input */
        generaldata2->values[UNLOCK] = 0;
        generaldata->values[IGNORE] = 0;
    }
    revealpaths(0);   /* paths revealed during this frame become visible, walkable tiles */
}

/* ======================= level_load ======================= */
static void spawn_unit(const char *cls, int x, int y, int dir, int z) {
    int id = MF_emptycreate(cls, x, y);
    Unit *u = MF_getunit(id);
    u->values[ONLINE] = 1;
    u->values[XPOS] = x;
    u->values[YPOS] = y;
    u->values[DIR] = dir;
    u->values[LAYER] = z;
    u->values[ID] = -1;
    addunit(id);
}

bool level_load(const char *name_) {
    char name[USTRLEN], path[USTRLEN * 2];
    snprintf(name, sizeof name, "%s", name_ ? name_ : "");
    if (!name[0]) return false;
    const char *world = generaldata->strings[WORLD];
    babalog("DIAG level_load %s (tree depth %d)", name, leveltree.count);   /* DIAG: remove when map flow is verified */

    LevelData lv;
    if (!read_l(world, name, &lv)) {
        char msg[USTRLEN];
        snprintf(msg, sizeof msg, "cannot load level %s", name);
        host_log(msg);
        timedmessage("level not found");
        return false;
    }

    /* 1. reset */
    clearunits();
    clear();
    objects_clear_level();
    particles_clear();
    MF_levelrotation(0);     /* startblock() resets it only when the new level has LEVEL rules */
    generaldata2->values[UNDOTOOLTIP] = 0;        /* its objects went with objects_clear_level() */
    generaldata2->values[UNDOTOOLTIPTIMER] = 0;
    snprintf(generaldata->strings[CURRLEVEL], USTRLEN, "%s", name);
    generaldata2->values[UNLOCK] = 0;        /* an unlock animation never survives a level change */
    generaldata2->values[UNLOCKTIMER] = 0;
    generaldata2->values[MAPCLEAR] = 0;
    generaldata->values[IGNORE] = 0;
    gates_pending = false;
    art_caption[0] = 0;

    /* 2. .ld: name and object changes (must come before units are created) */
    snprintf(path, sizeof path, "Data/Worlds/%s/%s.ld", world, name);
    MF_setfile("level", path);
    snprintf(generaldata->strings[LEVELNAME], USTRLEN, "%s", MF_read("level", "general", "name"));
    audio_level_music(name);   /* same track as before: keeps playing */
    apply_changes();
    sprites_new_level();     /* frees the previous level's textures and loads this level's palette */

    /* 3. room size from layer 0 */
    roomsizex = (int)lv.layers[0].w;
    roomsizey = (int)lv.layers[0].h;
    unitmap_init();
    layout_level();

    /* 4. units */
    for (int z = 0; z < lv.nlayers; z++) {
        Layer *L = &lv.layers[z];
        for (unsigned i = 0; i < L->w * L->h; i++) {
            unsigned v = L->tiles[i * 2] | (L->tiles[i * 2 + 1] << 8);
            if (v == 0xFFFF) continue;

            int x = (int)(i % L->w), y = (int)(i / L->w);
            int tx = (int)(v & 0xFF), ty = (int)(v >> 8);

            if (tx == 0 && ty == 0) {                /* edge: solid map tile, not a unit */
                MF_layerset(z, x, y, 0, 0);
                continue;
            }

            const char *cls = loadtile(tx, ty);
            if (streq(cls, "error") || !cls[0]) continue;
            spawn_unit(cls, x, y, L->dirs ? L->dirs[i] : 3, z);
        }
    }
    level_free(&lv);
    dynamictiling();

    /* 5. map levels, paths, specials, cursor */
    editor->values[LEVELTYPE] = atoi(MF_read("level", "general", "leveltype"));
    snprintf(editor2->strings[CUSTOMPARENT], USTRLEN, "%s", MF_read("level", "general", "customparent"));

    load_map_levels();
    for (int i = 0, n = atoi(MF_read("level", "general", "paths")); i < n; i++) addpath(i);

    /* the original engine tagged each path with its map: save keys and checkhidden() rely on it */
        /* the original engine named path objects "path" and tagged them with their map:
       map.c (hiddendata / checkhidden / unlocklevels) relies on both */
    for (int i = 0; i < paths.count; i++) {
        Unit *p = MF_getunit(paths.data[i]);
        snprintf(p->strings[UNITNAME], USTRLEN, "path");
        snprintf(p->strings[LEVELFILE], USTRLEN, "%s", generaldata->strings[CURRLEVEL]);
    }

    loadlevelcompletion();   /* COMPLETED from the save file (levels and paths) */
    bool mapclear = check_mapclear(name);

    /* level (or map icon) cleared for the first time: its surroundings are saved here but revealed
       by the animation (unlockeffect), so openlevels() must not see it as completed yet */
    Unit *newclear = NULL;
    if (VI(editor, LEVELTYPE) == 1)
        for (int i = 0; i < units.count; i++) {
            Unit *u = units.items[i];
            if (!streq(u->className, "level") || VI(u, COMPLETED) != 3) continue;
            if (host_newclear[0] && streq(u->strings[U_LEVELFILE], host_newclear)) newclear = u;
            else if (host_mapclear[0] && streq(u->strings[U_LEVELFILE], host_mapclear)) {
                newclear = u;               /* the map cleared earlier, seen from its parent map */
                host_mapclear[0] = 0;
            }
        }
    host_newclear[0] = 0;   /* host_mapclear instead waits until the map with that icon is loaded */
    if (newclear) newclear->values[COMPLETED] = 2;

    openlevels();            /* first: completed levels open paths and neighbouring levels */
    if (newclear) {
        int x = VI(newclear, XPOS), y = VI(newclear, YPOS);
        unlocklevels(x, y, false, false);   /* save only, no reveal */
        hiddendata(x, y, false);
        newclear->values[COMPLETED] = 3;
    }
    revealpaths(0);          /* then: open paths become walkable tiles */
    apply_saved_conversions(name);   /* LEVEL IS X done inside this map's levels */
    storage_flush();
    load_specials();
    levelparticles_start();
    background_from_level();
    place_cursor();
    sequences_level_loaded();   /* intro of the very first level (MF_intro from firstlevel()) */

    if (VI(editor, LEVELTYPE) == 1) gates_pending = true;   /* gates open after the unlock, if any */
    if (newclear) {
        hiddenmap_clear();
        hiddenmap.active = true;
        hiddenmap.startx = VI(newclear, XPOS);
        hiddenmap.starty = VI(newclear, YPOS);
        generaldata2->values[UNLOCK] = 2;
        generaldata2->values[UNLOCKTIMER] = 0;
        generaldata2->values[MAPCLEAR] = mapclear ? 1 : 0;   /* "clear" instead of "winnery" */
        generaldata->values[IGNORE] = 1;   /* released by unlockeffect() (timer 70 / end) */
    }

    /* 6. start: rules, start-of-level effects, first undo frame */
    updatecode = 1;
    code();
    startblock(false);
    updatecode = 1;
    code();
    findplayer();
    newundo();

    if (!in_game()) {
        menu_init("ingame");
        snprintf(editor->strings[MENU], USTRLEN, "ingame");
    }
    return true;
}