#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform3ds.h"

static HostObj **objs;
static int nobjs, capobjs;
static unsigned char *layers[3];
static int map_w, map_h;

static bool ui_on_top;
void MF_uiscreen(int top) { ui_on_top = top != 0; }
int  MF_uiscreen_top(void) { return ui_on_top ? 1 : 0; }

HostObj *host_obj(int id) {
    int i = id - ID_BASE;
    return (i >= 0 && i < nobjs && objs[i] && objs[i]->alive) ? objs[i] : NULL;
}

int host_first(void) { return host_next(ID_BASE - 1); }
int host_next(int id) {
    for (int i = id - ID_BASE + 1; i < nobjs; i++)
        if (objs[i] && objs[i]->alive && !objs[i]->pending) return i + ID_BASE;
    return 0;
}

int MF_create(const char *cls) {
    if (nobjs == capobjs) {
        capobjs = capobjs ? capobjs * 2 : 512;
        objs = realloc(objs, (size_t)capobjs * sizeof *objs);
    }
    HostObj *o = calloc(1, sizeof *o);
    o->alive = true;
    o->top = ui_on_top;
    o->c1 = 0; o->c2 = 3;
    o->u.fixed = nobjs + ID_BASE;          /* ids 0, 1 and 2 have special meanings in the game code */
    o->u.visible = true;
    o->u.values[ID] = -1;
    o->u.scaleX = o->u.scaleY = 1;
    snprintf(o->u.className, STRLEN, "%s", cls ? cls : "error");
    objs[nobjs++] = o;
    return o->u.fixed;
}

int MF_emptycreate(const char *cls, double x, double y) { int id = MF_create(cls); (void)x; (void)y; return id; }
int MF_specialcreate(const char *cls) { return MF_create(cls); }
int MF_effectcreate(const char *cls)  { return MF_create(cls); }

Unit *MF_getunit(int id) {
    static Unit dummy;
    HostObj *o = host_obj(id);
    if (!o) { memset(&dummy, 0, sizeof dummy); return &dummy; }
    return &o->u;
}

/* MMF destroyed objects at the end of the frame: same here, so pointers stay valid during a turn */
static void mark(int id) { HostObj *o = host_obj(id); if (o) o->pending = true; }
void MF_remove(int id) { mark(id); }
void MF_cleanremove(int id) { mark(id); }
void MF_specialremove(int id, int mode) { (void)mode; mark(id); }
void MF_cleanspecialremove(int id) { mark(id); }

void objects_gc(void) {
    for (int i = 0; i < nobjs; i++)
        if (objs[i] && objs[i]->pending) { free(objs[i]); objs[i] = NULL; }
}

static bool is_ui(const Unit *u) {
    return streq(u->className, "Letter") || strncmp(u->className, "Editor_", 7) == 0 ||
           streq(u->className, "ControlIcon") || streq(u->className, "customsprite");
}

void objects_clear_ui(void) {
    ui_on_top = false;
    for (int id = host_first(); id; id = host_next(id))
        if (is_ui(MF_getunit(id))) mark(id);
}

/* ---- colours ---- */
void MF_setcolour(int id, int c1, int c2) { HostObj *o = host_obj(id); if (o) { o->c1 = c1; o->c2 = c2; } }
void MF_defaultcolour(int id) { MF_setcolour(id, 0, 3); }
void MF_setcolourfromstring(int id, const char *s) {
    const char *c = s ? strchr(s, ',') : NULL;
    if (c) MF_setcolour(id, atoi(s), atoi(c + 1));
}

/* ---- tile map (map[0..2]) ---- */
void map_resize(int w, int h) {
    for (int z = 0; z < 3; z++) {
        free(layers[z]);
        layers[z] = malloc((size_t)(w * h));
        memset(layers[z], 255, (size_t)(w * h));
    }
    map_w = w; map_h = h;
}
static bool inmap(int x, int y) { return x >= 0 && y >= 0 && x < map_w && y < map_h; }
int  MF_maptile(int x, int y) { return inmap(x, y) ? layers[0][x + y * map_w] : 0; }
void MF_setmaptile(int x, int y, int a, int b) { (void)b; if (inmap(x, y)) layers[0][x + y * map_w] = (unsigned char)a; }
void MF_layerset(int z, int x, int y, int tx, int ty) { (void)ty; if (z >= 0 && z < 3 && inmap(x, y)) layers[z][x + y * map_w] = (unsigned char)tx; }
void MF_layerunset(int z, int x, int y) { if (z >= 0 && z < 3 && inmap(x, y)) layers[z][x + y * map_w] = 255; }

/* ---- text letters ---- */
int MF_letter(const char *letter, int owner, const char *type, double x, double y, int layer) {
    int id = MF_create("Letter");
    Unit *u = MF_getunit(id);
    snprintf(u->strings[1], USTRLEN, "%s", letter);
    snprintf(u->strings[2], USTRLEN, "%s", type ? type : "");
    u->values[ONLINE] = owner;
    u->x = x; u->y = y; u->layer = layer;
    return id;
}
int MF_creditsletter(const char *letter, double x, double y, int layer, int credits, int vi) {
    (void)credits; (void)vi;
    return MF_letter(letter, 0, "credits", x, y, layer);
}
static void letters_where(int (*pred)(const Unit *, const void *), const void *arg, int action) {
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (!streq(u->className, "Letter") || !pred(u, arg)) continue;
        if (action < 0) mark(id); else u->visible = action;
    }
}
static int by_group(const Unit *u, const void *g) { return streq(u->strings[2], g); }
static int by_owner(const Unit *u, const void *o) { return VI(u, ONLINE) == *(const int *)o; }
void MF_letterclear(const char *group, int mode) { (void)mode; letters_where(by_group, group, -1); }
void MF_letterhide(const char *group, int visible) { letters_where(by_group, group, visible ? 1 : 0); }
void MF_buttonletterclear(int buttonid) { letters_where(by_owner, &buttonid, -1); }

/* ---- buttons and groups ---- */
void MF_getbutton(const char *func, IntList *out) {
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if ((streq(u->className, "Editor_editorbutton") || streq(u->className, "Editor_slider")) &&
            streq(u->strings[BUTTONFUNC], func))
            il_push(out, id);
    }
}
void MF_getbuttongroup(const char *group, IntList *out) {
    for (int id = host_first(); id; id = host_next(id))
        if (streq(MF_getunit(id)->strings[BUTTONID], group)) il_push(out, id);
}
static void group_apply(const char *group, int action) {
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (streq(u->className, "Letter") || !streq(u->strings[BUTTONID], group)) continue;
        if (action < 0) { MF_buttonletterclear(id); mark(id); }
        else { u->visible = action; letters_where(by_owner, &id, action); }
    }
}
void MF_visible(const char *group, int visible) { group_apply(group, visible ? 1 : 0); }
void MF_delete(const char *group) { group_apply(group, -1); }

void MF_findspecial(const char *name, IntList *out) {
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (!streq(u->className, "Letter") && streq(u->strings[2], name)) il_push(out, id);
    }
}
static void by_class(const char *cls, IntList *out) {
    for (int id = host_first(); id; id = host_next(id))
        if (streq(MF_getunit(id)->className, cls)) il_push(out, id);
}
void MF_getmapcursor(IntList *out) { by_class("Editor_selector", out); }
void MF_findgates(IntList *out) {
    IntList p = {0};
    by_class("path", &p);
    for (int i = 0; i < p.count; i++) if (VI(MF_getunit(p.data[i]), PATH_GATE) > 0) il_push(out, p.data[i]);
    il_free(&p);
}
void MF_findpaths(int x, int y, IntList *out) {
    IntList p = {0};
    by_class("path", &p);
    for (int i = 0; i < p.count; i++) {
        Unit *u = MF_getunit(p.data[i]);
        if (VI(u, XPOS) == x && VI(u, YPOS) == y) il_push(out, p.data[i]);
    }
    il_free(&p);
}
void MF_getunits(IntList *out) {
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (sm_get(&tileslist, u->className) || streq(u->className, "level")) il_push(out, id);
    }
}
void MF_removeblockeffect(int b) {
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (streq(u->className, "Ingame_blocked") && (b == 0 || VI(u, TYPE) == b)) mark(id);
    }
}
void MF_unitbounds(int id, double *top, double *bottom) {
    Unit *u = MF_getunit(id);
    *top = u->y - BASE_TILE * 0.5;
    *bottom = u->y + BASE_TILE * 0.5;
}

/* destroys every object of the previous level: the original engine did it with MF_loop("clear") */
void objects_clear_level(void) {
    static const char *keep[] = { "Generaldata", "Generaldata2", "Spritedata", "Editor", "Editor2",
                                  "Enddata", "Introdata" };   /* sequences3ds.c */
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        bool system = false;
        for (size_t k = 0; k < sizeof keep / sizeof keep[0]; k++)
            if (streq(u->className, keep[k])) system = true;
        if (!system) mark(id);
    }
    objects_gc();
}

/* ---- controller profile: the 3DS is always a "known gamepad" ---- */
int  MF_profilefound_ex(char *name, size_t n) { if (name) snprintf(name, n, "nintendo 3ds"); return 1; }
bool MF_profilefound(void) { return true; }
const char *MF_gamepadprofilename(int id) {
    static const char *names[] = { "a", "b", "x", "y", "start", "back", "guide", "leftshoulder", "rightshoulder" };
    return (id >= 0 && id < 9) ? names[id] : "";
}
int MF_gamepadbuttonid(const char *name) {
    for (int i = 0; i < 9; i++) if (streq(MF_gamepadprofilename(i), name)) return i;
    return -1;
}
const char *MF_getprofileID(const char *name) { (void)name; return ""; }
const char *MF_keyid(int id) { (void)id; return ""; }

/* ---- room ---- */
/* the Lua scrolls by `tilesize` (16): on the 3DS a tile is tilesize * TILEMULT pixels */
void MF_scrollroom(double dx, double dy) {
    double tm = spritedata->values[TILEMULT];
    Xoffset += dx * tm;
    Yoffset += dy * tm;
}
void MF_setroomoffset(double x, double y) { Xoffset = x; Yoffset = y; render_snap_view(); }
void MF_win(void) {
    host_won = true;
    babalog("DIAG MF_win %s", generaldata->strings[CURRLEVEL]);   /* DIAG: remove when map flow is verified */
}
void MF_bonus(void) { host_bonus = true; }
void MF_restart(void) { host_restart_req = true; }
/* MF_end(): sequences3ds.c */
/* debug messages left in the original scripts: some repeat every turn and filled the log, so
   each distinct message is written once (up to 64 different ones, then nothing) */
void MF_alert(const char *msg) {
    static char seen[64][96];
    static int nseen;
    for (int i = 0; i < nseen; i++) if (strncmp(seen[i], msg, sizeof seen[0] - 1) == 0) return;
    if (nseen == 64) return;
    snprintf(seen[nseen++], sizeof seen[0], "%s", msg);
    host_log(msg);
}
void MF_print(const char *msg) { host_log(msg); }
void MF_log(const char *key) { (void)key; }
bool MF_unfinished(void) { return false; }
/* ---- smooth movement ----
   In the original the MMF moved each object's drawn position towards its tile, counting
   POSITIONING up each tick: update() and undo set it to 0 when an object changes tile, objects
   that must not slide are created with 20 (new objects, edges) and the map cursor after an undo
   and DONE objects get 7. So: slide while POSITIONING < 7, in place from 7 on. The curve is a
   reconstruction (half the remaining distance per tick, then snap at 7). */
#define SLIDE_TICKS 7

static void slide_step(HostObj *o);

/* also keeps u->x / u->y on the drawn tile centre (screen pixels), as the MMF did: the intro
   places its flowers there */
static void screen_pos(HostObj *o) {
    float ts = (float)(BASE_TILE * spritedata->values[TILEMULT]);
    o->u.x = Xoffset + (o->px + 0.5f) * ts;
    o->u.y = Yoffset + (o->py + 0.5f) * ts;
}

static void slide(HostObj *o) {
    slide_step(o);
    screen_pos(o);
}

static void slide_step(HostObj *o) {
    Unit *u = &o->u;
    float tx = (float)u->values[XPOS], ty = (float)u->values[YPOS];
    if (!o->placed) { o->px = tx; o->py = ty; o->placed = true; }   /* first seen: in place */
    if (u->values[POSITIONING] < SLIDE_TICKS) {
        u->values[POSITIONING] += 1;
        if (u->values[POSITIONING] >= SLIDE_TICKS) { o->px = tx; o->py = ty; return; }
        o->px += (tx - o->px) * 0.5f;
        o->py += (ty - o->py) * 0.5f;
    } else {
        o->px = tx; o->py = ty;
    }
}

/* DONE: blocks.c sets FLOAT = 2, a random EFFECTCOUNT (-10..10), DEAD, and removes the unit from
   the lists without destroying the object; undo puts the same object back resetting angle,
   VAL_A and VISUALLEVEL. So the MMF animated it with those values and then just hid it.
   Reconstruction: VAL_A counts ticks, the object rises and spins (EFFECTCOUNT = speed) and fades
   over DONE_TICKS; then it stays invisible (render3ds.c skips it), ready for an undo. */
void done_update(void) {
    for (int id = host_first(); id; id = host_next(id)) {
        HostObj *o = host_obj(id);
        Unit *u = &o->u;
        if (VI(u, FLOAT) != 2 || !u->flags[DEAD] || u->values[VAL_A] >= DONE_TICKS) continue;
        if (!o->placed) { o->px = (float)u->values[XPOS]; o->py = (float)u->values[YPOS]; o->placed = true; }
        u->values[VAL_A] += 1;
        o->py -= 0.03f;
        u->angle += u->values[EFFECTCOUNT] * 0.4;
    }
}

void positions_update(void) {
    done_update();
    for (int i = 0; i < units.count; i++) {
        HostObj *o = host_obj(units.items[i]->fixed);
        if (o) slide(o);
    }
    IntList cur = {0};
    MF_getmapcursor(&cur);
    for (int i = 0; i < cur.count; i++) {
        HostObj *o = host_obj(cur.data[i]);
        if (o) slide(o);
    }
    il_free(&cur);
}

/* ---- custom sprites ----
   MF_loadsprite() gives an object ("customsprite") a sprite of Data/Sprites by name, e.g.
   "button_undo_0" for the undo tooltip: files <name>_<wobble>.spr. The name is kept in
   strings[CUSTOMSPRITE_NAME]; render3ds.c draws it. */
void MF_loadsprite(int id, const char *name, int frame, bool root) {
    (void)frame;                         /* the frame is already part of the name ("_0") */
    Unit *u = MF_getunit(id);
    snprintf(u->strings[CUSTOMSPRITE_NAME], USTRLEN, "%s", name);
    u->flags[CUSTOMSPRITE_ROOT] = root;
}
