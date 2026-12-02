#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "baba.h"

double screenw, screenh;
StrMap uicolours;
StrMap tileslist, changes, objectcolours, unitreference;

/* ======================= colours ======================= */
static void add_ui(const char *key, int c1, int c2) {
    ColourPair *p = malloc(sizeof *p);
    p->c1 = c1; p->c2 = c2; p->set = true;
    free(sm_remove(&uicolours, key));
    sm_set(&uicolours, key, p);
}

static const int FLOWERS[6][2] = { {1, 4}, {2, 4}, {2, 3}, {1, 3}, {4, 2}, {5, 3} };

static void init_colours(void) {
    add_ui("default", 0, 3);
    add_ui("background", 0, 4);
    add_ui("edge", 1, 0);
    add_ui("backparticles", 6, 4);
    add_ui("editorui", 3, 2);
    add_ui("selector", 1, 4);
    add_ui("level", 0, 3);
    add_ui("path", 4, 1);
    add_ui("menu_background", 1, 0);
    add_ui("toggle_on", 4, 1);
    add_ui("blocked", 2, 2);

    static const struct { const char *k; int c1, c2; } intro[] = {
        {"presents", 1, 4}, {"b", 4, 1}, {"a", 4, 1}, {"y", 4, 1}, {"o", 4, 1}, {"u", 4, 1},
        {"i", 0, 3}, {"s", 0, 3}, {"dash", 0, 3}, {"dim_purple", 4, 0}, {"dim_white", 0, 2},
    };
    for (size_t i = 0; i < sizeof intro / sizeof intro[0]; i++) {
        char key[STRLEN];
        snprintf(key, sizeof key, "intro.%s", intro[i].k);
        add_ui(key, intro[i].c1, intro[i].c2);
    }

    for (int i = 0; i < 6; i++) {
        char key[STRLEN];
        snprintf(key, sizeof key, "flowers.%d", i + 1);
        add_ui(key, FLOWERS[i][0], FLOWERS[i][1]);
    }
}

/* tools.lua: genflowercolour */
void genflowercolour(char *out, size_t n, int *c1, int *c2) {
    int r = rnd(1, 6) - 1;
    *c1 = FLOWERS[r][0];
    *c2 = FLOWERS[r][1];
    snprintf(out, n, "%d,%d", *c1, *c2);
}

/* ======================= keys ======================= */
static const struct { const char *name; int id; } KEYS[] = {
    {"right", 0}, {"up", 1}, {"left", 2}, {"down", 3},
    {"idle", 4}, {"restart", 5}, {"undo", 6}, {"quit", 7},
};

int key_lookup(const char *key) {
    for (size_t i = 0; i < sizeof KEYS / sizeof KEYS[0]; i++)
        if (streq(KEYS[i].name, key)) return KEYS[i].id;
    return -1;
}

/* ======================= binds ======================= */
typedef struct { const char *name; BindEntry e; } NamedBind;

static const NamedBind BINDS_RAW[] = {
    {"b0",{1,0,0}},   {"b1",{2,0,1}},   {"b2",{3,0,2}},   {"b3",{4,0,3}},   {"b4",{5,0,4}},
    {"b5",{6,0,5}},   {"b6",{7,0,6}},   {"b7",{8,0,7}},   {"b8",{9,0,8}},   {"b9",{10,0,9}},
    {"b10",{11,0,10}},{"b11",{12,0,11}},{"b12",{13,0,12}},{"b13",{14,0,13}},{"b14",{15,0,14}},
    {"b15",{16,0,15}},{"b16",{17,0,16}},{"b17",{18,0,17}},{"b18",{19,0,18}},{"b19",{20,0,19}},
    {"b20",{21,0,20}},{"b21",{22,0,21}},{"b22",{23,0,22}},{"b23",{24,0,23}},{"b24",{25,0,24}},
    {"a0",{26,0,25}}, {"a1",{27,0,25}}, {"a2",{28,0,26}}, {"a3",{29,0,26}}, {"a4",{30,0,27}},
    {"a5",{31,0,27}}, {"a6",{32,0,28}}, {"a7",{33,0,28}}, {"a8",{34,0,29}},
    {"h0.0",{35,2,13}},{"h0.1",{36,2,13}},{"h0.2",{37,2,13}},{"h0.3",{38,2,13}},{"h0.4",{39,2,13}},
    {"h0.5",{40,2,13}},{"h0.6",{41,2,13}},{"h0.7",{42,2,13}},{"h0.8",{43,2,13}},{"h0.9",{44,2,13}},
    {"b-1",{45,2,14}},
};

static const NamedBind BINDS_NAMED[] = {
    {"a",{1,2,0}}, {"b",{2,2,1}}, {"x",{3,2,2}}, {"y",{4,2,3}},
    {"start",{5,2,4}}, {"back",{6,2,5}}, {"guide",{7,2,6}},
    {"leftshoulder",{8,2,7}}, {"rightshoulder",{9,2,8}},
    {"lefttrigger",{10,2,9}}, {"righttrigger",{11,2,10}},
    {"leftstick",{12,2,11}}, {"rightstick",{13,2,12}},
    {"leftx",{14,2,11}}, {"lefty",{15,2,11}}, {"rightx",{16,2,12}}, {"righty",{17,2,12}},
    {"dpup",{18,2,13}}, {"dpright",{19,2,13}}, {"dpdown",{20,2,13}}, {"dpleft",{21,2,13}},
};

/* Non-ASCII keys are kept as UTF-8; match them against what MF_keyid() returns. */
static const char *BINDS_KEYBOARD[] = {
    "A","B","C","D","E","F","G","H","I","J","K","L","M","N","O","P","Q","R","S","T","U","V","W","X","Y","Z",
    "1","2","3","4","5","6","7","8","9","0",
    "Right","Up","Left","Down",
    ".",",","-","+","´","'","¨","§","<",
    "Control","Shift","Return","Esc","Space","Backspace",
};

static const NamedBind *bind_table(const char *group, int *n) {
    if (streq(group, "raw"))   { *n = (int)(sizeof BINDS_RAW / sizeof BINDS_RAW[0]);     return BINDS_RAW; }
    if (streq(group, "named")) { *n = (int)(sizeof BINDS_NAMED / sizeof BINDS_NAMED[0]); return BINDS_NAMED; }
    *n = 0;
    return NULL;
}

const BindEntry *bind_get(const char *group, const char *name) {
    int n;
    const NamedBind *t = bind_table(group, &n);
    for (int i = 0; name && i < n; i++) if (streq(t[i].name, name)) return &t[i].e;
    return NULL;
}

const char *bind_find_by_id(const char *group, int id, const BindEntry **out) {
    int n;
    const NamedBind *t = bind_table(group, &n);
    for (int i = 0; i < n; i++)
        if (t[i].e.id == id) { if (out) *out = &t[i].e; return t[i].name; }
    if (out) *out = NULL;
    return NULL;
}

static bool ascii_ieq(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
    return *a == *b;
}

int keyboard_bind_find(const char *keyname) {
    if (!keyname) return 0;
    int n = (int)(sizeof BINDS_KEYBOARD / sizeof BINDS_KEYBOARD[0]);
    int found = 0;
    for (int i = 0; i < n; i++) if (ascii_ieq(BINDS_KEYBOARD[i], keyname)) found = i + 1;   /* last match, as pairs */
    return found;
}

/* ======================= sounds ======================= */
static const struct { const char *name; int count; } SOUNDNAMES[] = {   /* count 0 = nil */
    {"pop", 5}, {"", 0}, {"plop", 4}, {"turn", 0}, {"move_hi", 6},
    {"tele", 4}, {"lock", 4}, {"move", 6}, {"burn", 6}, {"done", 4},
};

bool soundname_lookup(int id, const char **name, int *count) {
    int n = (int)(sizeof SOUNDNAMES / sizeof SOUNDNAMES[0]);
    if (id < 1 || id > n) return false;
    *name = SOUNDNAMES[id - 1].name;
    *count = SOUNDNAMES[id - 1].count;
    return true;
}

/* ======================= tileslist ======================= */
typedef struct {
    const char *cls, *name, *sprite, *unittype;
    int tiling, type;
    const char *optype, *argextra;      /* argextra: comma-separated */
    int c1, c2, a1, a2;                 /* a1 < 0 = no active colour */
    int tx, ty, gx, gy, layer;
} TileDef;

#define OBJ(cls, name, sprite, til, c1, c2, tx, ty, gx, gy, lay) \
    { cls, name, sprite, "object", til, 0, NULL, NULL, c1, c2, -1, -1, tx, ty, gx, gy, lay }
#define TXT(cls, name, typ, op, c1, c2, a1, a2, tx, ty, gx, gy) \
    { cls, name, name, "text", -1, typ, op, NULL, c1, c2, a1, a2, tx, ty, gx, gy, 20 }
#define TXTX(cls, name, typ, op, extra, c1, c2, a1, a2, tx, ty, gx, gy) \
    { cls, name, name, "text", -1, typ, op, extra, c1, c2, a1, a2, tx, ty, gx, gy, 20 }

static const TileDef TILES[] = {
    OBJ("object000","baba","baba",2,0,3,1,0,0,1,18),
    OBJ("object001","keke","keke",2,2,2,2,0,0,2,18),
    OBJ("object002","rock","rock",-1,6,2,3,0,0,4,16),
    TXT("object003","text_grass",0,NULL,5,1,5,3,4,0,4,4),
    OBJ("object004","tile","tile",-1,1,0,5,0,3,7,4),
    TXT("object005","text_and",6,NULL,0,1,0,3,6,0,2,0),
    TXT("object006","text_hide",2,NULL,3,2,3,3,7,0,8,6),
    TXT("object007","text_follow",1,"verb",5,0,5,2,8,0,10,5),
    TXT("object008","text_float",2,NULL,1,2,1,4,9,0,10,2),
    TXT("object009","text_lonely",3,"cond_start",2,1,2,2,10,0,9,4),
    OBJ("object010","lava","water",1,2,3,11,0,9,9,2),
    OBJ("object011","water","water",1,1,3,0,1,0,6,2),
    OBJ("object012","wall","wall",1,1,1,1,1,0,5,14),
    TXT("object013","text_empty",0,NULL,0,1,0,3,2,1,6,0),
    TXT("object014","text_tile",0,NULL,1,1,0,1,3,1,4,7),
    TXT("object015","text_weak",2,NULL,1,1,1,2,4,1,7,3),
    TXT("object016","text_near",7,"cond_arg",0,1,0,3,5,1,8,4),
    OBJ("object017","cloud","cloud",1,1,4,6,1,5,5,14),
    OBJ("object018","pillar","pillar",-1,0,1,7,1,5,6,16),
    TXT("object019","text_fungus",0,NULL,6,0,6,1,8,1,8,7),
    TXT("object020","text_baba",0,NULL,4,0,4,1,9,1,1,1),
    TXT("object021","text_keke",0,NULL,2,1,2,2,10,1,1,2),
    TXT("object022","text_flag",0,NULL,6,1,2,4,11,1,1,3),
    OBJ("object023","flag","flag",-1,2,4,0,2,0,3,17),
    OBJ("object024","ice","ice",1,1,2,1,2,3,3,9),
    TXT("object025","text_shift",2,NULL,1,2,1,3,2,2,2,9),
    OBJ("object026","rose","rose",-1,2,2,3,2,9,10,16),
    TXT("object027","text_all",0,NULL,0,1,0,3,4,2,5,0),
    TXT("object028","text_right",2,NULL,1,3,1,4,5,2,7,1),
    TXT("object029","text_cloud",0,NULL,1,3,1,4,6,2,6,5),
    TXT("object030","text_pillar",0,NULL,0,0,0,1,7,2,6,6),
    OBJ("object031","fungus","fungus",-1,6,1,8,2,7,7,16),
    TXT("object032","text_rock",0,NULL,6,0,6,1,9,2,1,4),
    TXT("object033","text_lava",0,NULL,2,2,2,3,10,2,10,9),
    TXT("object034","text_wall",0,NULL,1,1,0,1,11,2,1,5),
    TXT("object035","text_ice",0,NULL,1,2,1,3,0,3,4,3),
    TXT("object036","text_is",1,"verb_all",0,1,0,3,1,3,1,0),
    TXT("object037","text_rose",0,NULL,2,1,2,2,7,3,10,10),
    TXT("object038","text_more",2,NULL,4,0,4,1,3,3,10,3),
    TXT("object039","text_safe",2,NULL,0,1,0,3,4,3,7,6),
    TXT("object040","text_up",2,NULL,1,3,1,4,5,3,6,1),
    OBJ("object041","star","star",-1,2,4,6,3,5,9,16),
    TXT("object042","text_word",2,NULL,0,2,0,3,0,11,8,0),
    TXT("object043","text_fruit",0,NULL,2,1,2,2,8,3,4,10),
    TXT("object044","text_water",0,NULL,1,2,1,3,9,3,1,6),
    TXT("object045","text_win",2,NULL,6,1,2,4,10,3,2,3),
    TXT("object046","text_push",2,NULL,6,0,6,1,11,3,2,4),
    TXT("object047","text_stop",2,NULL,5,0,5,1,0,4,2,5),
    TXT("object048","text_move",2,NULL,5,1,5,3,1,4,2,2),
    TXT("object049","text_best",2,NULL,2,3,2,4,2,4,9,2),
    TXT("object050","text_tele",2,NULL,1,2,1,4,3,4,8,1),
    OBJ("object051","hand","hand",0,0,3,4,4,7,8,17),
    TXT("object052","text_left",2,NULL,1,3,1,4,5,4,6,2),
    TXT("object053","text_star",0,NULL,6,1,2,4,6,4,6,9),
    TXT("object054","text_red",2,NULL,2,1,2,2,7,4,10,6),
    OBJ("object055","fruit","fruit",-1,2,2,8,4,3,10,16),
    TXT("object056","text_melt",2,NULL,1,2,1,3,9,4,5,3),
    TXT("object057","text_hot",2,NULL,2,2,2,3,10,4,6,3),
    TXT("object058","text_you",2,NULL,4,0,4,1,11,4,2,1),
    TXT("object059","text_not",4,NULL,2,1,2,2,0,5,4,0),
    TXT("object060","text_sink",2,NULL,1,2,1,3,1,5,2,6),
    OBJ("object061","love","love",-1,4,2,2,5,3,5,16),
    OBJ("object062","door","door",-1,2,2,3,5,3,2,15),
    TXT("object063","text_hand",0,NULL,0,1,0,3,4,5,8,8),
    TXT("object064","text_down",2,NULL,1,3,1,4,5,5,7,2),
    OBJ("object065","dust","dust",-1,6,2,6,5,9,8,12),
    TXT("object066","text_flower",0,NULL,3,2,3,3,7,5,6,4),
    TXT("object067","text_tree",0,NULL,5,1,5,2,8,5,4,9),
    OBJ("object068","ghost","ghost",0,4,2,10,10,5,8,17),
    TXT("object069","text_defeat",2,NULL,2,0,2,1,10,5,2,7),
    OBJ("object070","skull","skull",0,2,1,11,5,0,7,16),
    OBJ("object071","grass","grass",1,5,0,0,6,3,4,10),
    TXT("object072","text_skull",0,NULL,2,0,2,1,1,6,1,7),
    TXT("object073","text_love",0,NULL,4,1,4,2,2,6,4,5),
    TXT("object074","text_door",0,NULL,2,1,2,2,3,6,4,2),
    TXT("object075","text_text",0,NULL,4,0,4,1,4,6,7,0),
    TXT("object076","text_sleep",2,NULL,1,3,1,4,5,6,8,3),
    TXT("object077","text_dust",0,NULL,6,2,2,4,6,6,10,8),
    TXT("object078","text_blue",2,NULL,3,2,3,3,7,6,9,6),
    OBJ("object079","tree","tree",-1,5,2,8,6,3,9,15),
    OBJ("object080","key","key",-1,2,4,9,6,3,1,16),
    TXT("object081","text_key",0,NULL,6,1,2,4,10,6,4,1),
    TXT("object082","text_open",2,NULL,6,1,2,4,11,6,5,1),
    TXT("object083","text_shut",2,NULL,2,1,2,2,0,7,5,2),
    TXT("object084","text_has",1,"verb",0,1,0,3,1,7,3,0),
    OBJ("object085","box","box",-1,6,2,2,7,0,8,16),
    TXT("object086","text_box",0,NULL,6,0,6,1,3,7,1,8),
    OBJ("object087","belt","belt",3,1,1,4,7,0,9,11),
    TXT("object088","text_make",1,"verb",0,1,0,3,5,7,7,5),
    TXT("object089","text_fall",2,NULL,5,1,5,3,6,7,9,3),
    OBJ("object090","flower","flower",-1,3,3,7,7,5,4,12),
    TXT("object091","text_fence",0,NULL,6,0,6,1,8,7,10,7),
    TXT("object092","text_belt",0,NULL,1,2,1,3,9,7,1,9),
    OBJ("object093","me","me",2,3,1,10,7,3,6,18),
    TXT("object094","text_me",0,NULL,3,0,3,1,11,7,4,6),
    TXT("object095","text_swap",2,NULL,3,0,3,1,2,8,8,2),
    TXT("object096","text_pull",2,NULL,6,1,6,2,3,8,2,8),
    TXT("object097","text_on",7,"cond_arg",0,1,0,3,4,8,7,4),
    OBJ("object098","moon","moon",-1,2,4,6,8,5,10,16),
    TXT("object099","text_ghost",0,NULL,4,1,4,2,11,10,6,8),
    OBJ("object100","fence","fence",1,6,1,8,8,9,7,14),
    OBJ("object101","hedge","hedge",1,5,1,0,9,7,9,14),
    TXT("object102","text_hedge",0,NULL,5,0,5,1,1,9,8,9),
    TXT("object103","text_level",0,NULL,4,0,4,1,2,9,9,0),
    TXT("object104","text_orb",0,NULL,4,0,4,1,3,9,1,10),
    OBJ("object105","orb","orb",-1,4,1,4,9,0,10,17),
    TXT("object106","text_bonus",2,NULL,4,0,4,1,5,9,2,10),
    TXT("object107","text_moon",0,NULL,6,1,2,4,6,9,6,10),
    TXT("object108","text_group",0,NULL,3,2,3,3,7,9,10,0),
    TXT("object109","text_line",0,NULL,0,2,0,3,8,9,4,8),
    OBJ("object110","brick","brick",1,6,3,9,9,7,10,10),
    TXT("object111","text_brick",0,NULL,6,0,6,1,10,9,8,10),
    TXT("object112","text_wonder",2,NULL,0,1,0,3,11,9,9,1),
    TXT("object113","text_eat",1,"verb",2,1,2,2,0,10,8,5),
    TXT("object114","text_statue",0,NULL,0,0,0,1,1,10,6,7),
    OBJ("object115","statue","statue",0,0,1,2,10,5,7,17),
    TXTX("object116","text_facing",7,"cond_arg","right,up,left,down",0,2,0,3,9,10,10,4),
    OBJ("object117","line","line",1,0,3,8,10,3,8,21),
    TXT("object118","text_fear",1,"verb",2,1,2,2,7,10,9,5),
    TXT("object119","text_sad",2,NULL,1,1,3,2,6,10,10,1),
};

static void free_tiledata(void *p) {
    TileData *t = p;
    il_free(&t->argtype);
    sl_free(&t->argextra);
    free(t);
}

static void init_tiles(void) {
    sm_clear(&tileslist, free_tiledata);

    /* edge: special case, only colour and tile; every other field is nil */
    TileData *edge = calloc(1, sizeof *edge);
    edge->tiling = edge->type = edge->layer = UNSET_INT;
    edge->colour = (ColourPair){ 0, 2, true };
    sm_set(&tileslist, "edge", edge);

    for (size_t i = 0; i < sizeof TILES / sizeof TILES[0]; i++) {
        const TileDef *d = &TILES[i];
        TileData *t = calloc(1, sizeof *t);

        snprintf(t->name, STRLEN, "%s", d->name);
        snprintf(t->sprite, STRLEN, "%s", d->sprite);
        snprintf(t->unittype, STRLEN, "%s", d->unittype);
        snprintf(t->operatortype, STRLEN, "%s", d->optype ? d->optype : "");
        t->sprite_in_root = true;
        t->tiling = d->tiling;
        t->type = d->type;
        t->layer = d->layer;
        t->colour = (ColourPair){ d->c1, d->c2, true };
        if (d->a1 >= 0) t->active = (ColourPair){ d->a1, d->a2, true };
        t->tile[0] = d->tx; t->tile[1] = d->ty;
        t->grid[0] = d->gx; t->grid[1] = d->gy;

        if (d->argextra) {
            char buf[STRLEN * 2];
            snprintf(buf, sizeof buf, "%s", d->argextra);
            for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) sl_push(&t->argextra, tok);
        }
        sm_set(&tileslist, d->cls, t);
    }

    /* blossom: the ending turns every word into one (doconvert_unit(..., "blossom")), but it is
       not in the tile list of the provided scripts (it was an MMF object). Added here, drawn
       with the flower sprite in pink, so that the conversion and the flight to the flower work. */
    TileData *bl = calloc(1, sizeof *bl);
    snprintf(bl->name, STRLEN, "blossom");
    snprintf(bl->sprite, STRLEN, "flower");
    snprintf(bl->unittype, STRLEN, "object");
    bl->sprite_in_root = true;
    bl->tiling = -1;
    bl->type = 0;
    bl->layer = 20;
    bl->colour = (ColourPair){ 4, 2, true };
    sm_set(&tileslist, "blossom", bl);
}

/* ======================= operators ======================= */
static void free_strlist(void *p) { StrList *l = p; sl_free(l); free(l); }

static void init_operators(void) {
    sm_clear(&operators, free_strlist);
    static const char *keys[] = { "all", "cond_arg", "cond_simple", "cond_start", "verb", "verb_all" };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) sm_set(&operators, keys[i], calloc(1, sizeof(StrList)));
}

static void free_conddata(void *p) {
    CondData *c = p;
    il_free(&c->argtype);
    sl_free(&c->argextra);
    free(c);
}

void values_init(void) {
    sm_clear(&uicolours, free);
    init_colours();
    init_tiles();
    init_operators();
    sm_clear(&conditions, free_conddata);
}

/* ======================= syntax.lua: init ======================= */
static void free_intlist(void *p) { IntList *l = p; il_free(l); free(l); }

void init(int tilemapid, int rx, int ry, int ts, double xo, double yo,
          int generaldataid, int generaldataid2, int spritedataid, double sw, double sh) {
    static bool values_loaded = false;
    if (!values_loaded) { values_init(); values_loaded = true; }   /* values.lua is loaded once with the scripts */

    (void)tilemapid;   /* the tile map is accessed through MF_maptile() */
    generaldata = MF_getunit(generaldataid);
    generaldata2 = MF_getunit(generaldataid2);
    spritedata = MF_getunit(spritedataid);

    roomsizex = rx;
    roomsizey = ry;
    tilesize = ts;
    Xoffset = xo;
    Yoffset = yo;
    screenw = sw;
    screenh = sh;

    features_clear();
    il_free(&teled);
    units.count = 0;
    tiledunits.count = codeunits.count = animunits.count = 0;
    sm_clear(&unitlists, free_intlist);
    sm_clear(&objectlist, NULL);
    undo_reset();
    unitmap_init();
    il_free(&deleted);
    il_free(&ruleids);
    updatelist_clear();
    sm_clear(&objectcolours, free);
    wordunits_clear(&wordunits);
    paths_clear();
    il_free(&paradox);
    movelist_clear();
    reseteffecthistory();

    generaldata->values[CURRID] = 0;
    updatecode = 1;
    doundo = true;
    updateundo = true;
    ruledebug = false;
    maprotation = 0;
    mapdir = 3;
    levelconversions_clear();

    generatetiles();
}