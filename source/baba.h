#ifndef BABA_H
#define BABA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846   /* not part of strict C99 <math.h> */
#endif

#define STRLEN      64
#define USTRLEN    256   /* unit strings can be long (e.g. LEVELSURROUNDS) */
#define MAX_VALUES  32
#define MAX_STRINGS 16   /* highest index used is 10 (COLOUR, GRID_TILE): 16 halves each object
                            (every menu letter is one): 4 KB instead of 8 */
#define MAX_FLAGS   32

/* ================= constants.lua ================= */
/* Object values */
#define ONLINE        1
#define TYPE          2
#define TILING        3
#define XPOS          4
#define YPOS          5
#define DIR           6
#define EFFECT        7
#define EFFECTCOUNT   8
#define VAL_A         9   /* "A" in Lua; renamed: a one-letter macro is unsafe in C */
#define VISUALDIR    10
#define FLOAT        11
#define COMPLETED    12
#define VISUALLEVEL  13
#define VISUALSTYLE  14
#define ZLAYER       15
#define PUSHED       19
#define MOVED        20
#define ID           21
#define POSITIONING  22
/* Object strings */
#define NAME          1
#define UNITTYPE      2
#define UNITNAME      3
#define U_LEVELFILE   4
#define U_LEVELNAME   5
#define CLEARCOLOUR   9
#define COLOUR       10
/* Object flags */
#define WOBBLE       12
#define OUTLINE      13
#define MAPLEVEL     14
#define DEAD         15
#define INFRONT      16
#define CONVERTED    17
#define PATH_STYLE   13
#define PATH_GATE    14
#define PATH_REQUIREMENT 16
#define PATH_TARGET  17
/* Generaldata values */
#define MODE          3
#define SHAKE         6
#define CURRID        9
#define TILESIZE     10
#define ROOMSIZEX    11
#define ROOMSIZEY    13
#define INEDITOR     15
#define TRANSITIONED 18
#define IGNORE       19
#define TRANSITIONREASON 20
#define WINTIMER     21
#define FASTTRANSITION 24
#define ONLYARROWS   25
/* Generaldata strings */
#define WORLD         2
#define CURRLEVEL     3
#define LEVELNAME     4
#define PARENT        5
#define BUILD         6
#define LEVELNUMBER_NAME 7
#define LANG          8
#define PATH_OBJECT   6
/* Generaldata2 values */
#define PARTICLEMULT  1
#define UNDOTOOLTIPTIMER 2
#define NOPLAYER      3
#define ROOMROTATION  4
#define UNDOTOOLTIP   5
#define INMENU        6
#define LEVELWOBBLE   8
#define ZOOM         13
#define SAVESLOT     23
#define ENDINGGOING  24
#define UNLOCK       18
#define UNLOCKTIMER  19
#define MAPCLEAR     20
/* Generaldata2 strings */
#define PREVIOUSLEVEL 1
#define TURNSOUND     2
#define REMOVALSOUND  3
#define LEVELSURROUNDS 4
#define MUSIC         6
#define OLDMUSIC      7
#define ONLEVEL       2
/* Spritedata values */
#define SPRITEMULT    2
#define TILEMULT      3
#define ENDPHASE      1
#define ENDTIMER      2
#define ENDCREDITS    7
#define ALLISDONE     8
#define INTROPHASE    5
#define INTROTIMER    2
#define VERYFIRSTTIME 10
/* Group.Bullet values */
#define XVEL          2
#define YVEL          3
#define XBASE        24
#define YBASE        25
#define NOTABSOLUTE  26

/* ================= editor_constants.lua ================= */
/* Editor strings */
#define MENU              3
#define LEVELFILE         4
#define THEME             5
#define PATHOBJECT        6
#define CHANGEDOBJECTS    7
/* Editor values */
#define STATE             2
#define LAYER             9
#define EDITORDIR        10
#define SCROLLAREA       11
#define SCROLLAMOUNT     12
#define EDITTARGET       13
#define NAMEFLAG         16
#define PATHSTYLE        17
#define LEVELTYPE        18
#define UNLOCKCOUNT      19
#define TARGETSPRITE     20
#define COLOURSETUPTYPE  21
#define OBJECTSETUPTYPE  22
#define PATHGATE         23
#define PATHREQUIREMENT  24
/* Editor2 values / strings */
#define MENU_XDIM         4
#define MENU_YDIM         5
#define CUSTOMPARENT      1
#define CUSTOMPARENTNAME  2
/* Button strings / values */
#define BUTTONFUNC        1
#define BUTTONID          2
#define BUTTONNAME        3
#define BUTTON_DISABLED  13
#define BUTTON_TIMER     14
#define BUTTON_PRESSED   15
#define BUTTON_SELECTED  17
/* UI elements */
#define YORIGIN          16
#define UI_CUSTOMCOLOUR   4
#define NOSCROLL          9
/* Unit grid */
#define GRID_X           19
#define GRID_Y           20
#define GRID_TILE        10
/* Editor_levelnum */
#define SPECIAL           1
#define LEVELNUMBER       2
#define LEVELSTYLE        3
/* Sliders */
#define SLIDER_CURR       6
#define SLIDER_MIN        7
#define SLIDER_MAX        8
#define SLIDERKNOB_OWNER  2
/* Editor_levelplacer */
#define ACTUALX           6
#define ACTUALY           7
#define OBJECTID          2

/* ================= containers ================= */
typedef struct { int   *data; int count, cap; } IntList;
typedef struct { char **data; int count, cap; } StrList;

void  il_push(IntList *l, int v);
void  il_remove_at(IntList *l, int i);
bool  il_remove_value(IntList *l, int v);
bool  il_contains(const IntList *l, int v);
void  il_append(IntList *dst, const IntList *src);
void  il_free(IntList *l);

char *xstrdup(const char *s);
void  sl_push(StrList *l, const char *s);
bool  sl_contains(const StrList *l, const char *s);
void  sl_free(StrList *l);

#define SM_BUCKETS 128
typedef struct SMEntry { char *key; void *value; struct SMEntry *next; } SMEntry;
typedef struct { SMEntry *b[SM_BUCKETS]; int count; } StrMap;
typedef struct { const StrMap *m; int bucket; const SMEntry *e; } SMIter;

void  *sm_get(const StrMap *m, const char *key);   /* NULL key -> NULL (like t[nil]) */
void   sm_set(StrMap *m, const char *key, void *value);
void  *sm_remove(StrMap *m, const char *key);
void   sm_clear(StrMap *m, void (*free_value)(void *));
SMIter sm_iter(const StrMap *m);
bool   sm_next(SMIter *it, const char **key, void **value);

static inline bool streq(const char *a, const char *b) {
    return a && b && strcmp(a, b) == 0;
}

/* generic growth helper for {items, count, cap} lists */
void *grow_array(void *p, int *cap, int count, size_t sz);
#define PUSH(list, val) do { \
    (list)->items = grow_array((list)->items, &(list)->cap, (list)->count, sizeof *(list)->items); \
    (list)->items[(list)->count++] = (val); } while (0)

static inline int rnd(int a, int b) { return a + rand() % (b - a + 1); }   /* math.random(a,b) */

/* ================= game types ================= */
/* View of an engine object (what mmf.newObject returned in Lua). */
typedef struct Unit {
    int    fixed;
    char   className[STRLEN];
    double values[MAX_VALUES];
    char   strings[MAX_STRINGS][USTRLEN];
    bool   flags[MAX_FLAGS];
    bool   visible;
    double x, y, scaleX, scaleY, angle;
    int    layer, direction, animSet, animFrame;
} Unit;

#define VI(u, k) ((int)(u)->values[(k)])

typedef struct { Unit **items; int count, cap; } UnitList;

typedef struct { char name[STRLEN]; StrList params; } Cond;
typedef struct {
    Cond *items; int count, cap;
    bool blocked;  /* Lua's bare {"never"} set by postrules(); see notes */
} CondList;

typedef struct { char target[STRLEN], verb[STRLEN], effect[STRLEN]; } BaseRule;
typedef struct { IntList *items; int count, cap; } IdGroups;   /* list of id lists */

typedef struct Rule {
    BaseRule base;
    CondList conds;
    IdGroups ids;
} Rule;
typedef struct { Rule **items; int count, cap; } RuleList;

typedef struct { bool arguments; IntList argtype; StrList argextra; } CondData;

typedef struct { int unitid; CondList conds; } WordUnit;       /* owns its conds */
typedef struct { WordUnit *items; int count, cap; } WordUnitList;

typedef struct { char name[STRLEN]; int count; } TypeCount;
typedef struct { TypeCount *items; int count, cap; } TypeCountList;

/* findfeature() result entry: {name, conds} */
typedef struct { char name[STRLEN]; const CondList *conds; } Match;
typedef struct { Match *items; int count, cap; } MatchList;
void ml_free(MatchList *m);

/* getunitswithverb() result entry: {object, units} */
typedef struct { char object[STRLEN]; IntList units; } VerbGroup;
typedef struct { VerbGroup *items; int count, cap; } VerbGroupList;
void vgl_free(VerbGroupList *v);

enum { SUR_R, SUR_U, SUR_L, SUR_D, SUR_DR, SUR_UR, SUR_UL, SUR_DL, SUR_O, SUR_COUNT };
typedef struct { int dir; StrList d[SUR_COUNT]; } Surrounds;

#define UNSET_INT (-99999)                 /* "nil" for numeric tile fields */

typedef struct { int c1, c2; bool set; } ColourPair;

typedef struct {                           /* one entry of tileslist (values.lua) */
    char name[STRLEN], sprite[STRLEN], unittype[STRLEN], operatortype[STRLEN];
    bool sprite_in_root;
    ColourPair colour, active;
    int  tiling, type, layer;              /* UNSET_INT = nil */
    IntList argtype;
    StrList argextra;
    int  tile[2];
    int  grid[2];                          /* editor palette position */
} TileData;

typedef struct {                           /* changes[className]; "" = nil */
    char name[STRLEN], image[STRLEN], colour[STRLEN], activecolour[STRLEN],
         tiling[STRLEN], type[STRLEN], unittype[STRLEN], layer[STRLEN];
    int  root;                             /* -1 = nil, 0 = false, 1 = true */
} ChangeData;

typedef struct { ColourPair colour, active, dir[4]; } ObjectColour;

/* movement types */
typedef struct { int id; char reason[8]; } Special;        /* {id, "lock"/"eat"/"weak"} */
typedef struct { Special *items; int count, cap; } SpecialList;
typedef struct { int unitid, ox, oy, dir; SpecialList specials; } MoveEntry;
typedef struct { MoveEntry *items; int count, cap; } MoveList;
typedef struct { int x, y, dir; } PendingUpdate;

typedef struct {                         /* params of savechange(); NULL = nil */
    const char *name, *image, *colour, *tiling, *type, *unittype, *activecolour, *layer;
    int root;                            /* -1 = nil, 0 = false, 1 = true */
} ChangeParams;

typedef struct { int icon; char file[STRLEN]; int root; } IconChange;   /* changes["Editor_levelnum"] */
typedef struct { IconChange *items; int count, cap; } IconChangeList;

typedef struct { char level[STRLEN]; StrList mats; } LevelToConvert;

/* map state */
typedef struct {                        /* Lua: hiddenmap (nil when !active) */
    bool active;
    IntList ids;                        /* array part */
    IntList ux, uy;                     /* .unlocks = {{x,y},...} */
    int startx, starty;                 /* .start */
} HiddenMap;

typedef struct {                        /* Lua: matches (nil when !active) */
    bool active;
    StrList list;
    char origin[USTRLEN], previous[USTRLEN];
} Matches;

/* menu definitions (menufuncs table, not provided) */
typedef void (*MenuCallback)(const char *parent, const char *name, const char *buttonid);
typedef struct { const char *name; int ox, oy; } MenuCell;
typedef struct { const MenuCell *cells; int ncells; } MenuRow;
typedef struct { const char *build; const MenuRow *rows; int nrows; } MenuLayout;
typedef struct {
    const char *button;                             /* button group name, NULL = nil */
    MenuCallback enter, leave, submenu_leave, submenu_return;
    const MenuLayout *structure;                    /* [0] is the fallback (Lua [1]) */
    int nstructure;
} MenuFuncs;

/* binds (values.lua) */
typedef struct { int id, anim, dir; } BindEntry;

/* ================= globals ================= */
extern int roomsizex, roomsizey, tilesize;
extern double Xoffset, Yoffset;
extern double screenw, screenh;   /* set by init() (values.c) */
extern IntList paradox;           /* undo.c */
extern Unit *generaldata, *generaldata2, *spritedata, *editor;
extern UnitList units;
extern IntList codeunits, tiledunits, animunits, deleted;
extern IntList *unitmap;
extern TypeCountList *unittypeshere;
extern StrMap unitlists;      /* name -> IntList*  */
extern StrMap objectlist;     /* name -> non-NULL (set) */
extern StrMap featureindex;   /* name -> RuleList* */
extern StrMap conditions;     /* name -> CondData* */
extern StrMap effecthistory;  /* name -> double*   */
extern RuleList features;
extern WordUnitList wordunits;
extern int updatecode;
extern const int ndirs[5][2];
extern StrMap tileslist;       /* className -> TileData*     */
extern StrMap changes;         /* className -> ChangeData*   */
extern StrMap objectcolours;   /* className -> ObjectColour* */
extern StrMap unitreference;   /* name -> char* className    */
extern StrMap uicolours;       /* "which" or "which.sub" -> ColourPair* (colours table) */
extern RuleList visualfeatures;
extern IntList ruleids;
extern const int dirs[5][2];
extern int mapdir, maprotation;
extern MoveList movelist;
extern IntList teled;                    /* objectdata[v].tele */
extern bool updateundo;
extern const int dirs_diagonals[9][2];
extern bool doundo;
extern Unit *editor2;
extern StrMap tilereference;             /* "x,y" -> char* className */
extern StrMap operators;                 /* optype -> StrList*, plus "all" */
extern bool ruledebug;
extern IconChangeList levelnum_changes;
extern LevelToConvert level_to_convert;
extern StrList leveltree, leveltree_id;  /* map.c */
extern IntList paths, gatelist;
extern HiddenMap hiddenmap;
extern Matches matches;
extern StrList menu;                     /* menu stack, [0] = top (Lua menu[1]) */

/* ================= engine API (provided by host) ================= */
Unit *MF_getunit(int id);                         /* mmf.newObject(id) */
void  MF_alert(const char *msg);
void  MF_print(const char *msg);                  /* Lua print() */
int   MF_maptile(int x, int y);                   /* map[0]:get_x(x,y) */
void  MF_findpaths(int x, int y, IntList *out);
int   MF_parsestring(const char *s, StrList *out);
/* From the action/undo module (not yet converted): */
void  updatelist_mark_deleted(int unitid);
void  MF_removeblockeffect(int unitid);
int   MF_create(const char *className);
void  MF_particles(const char *name, double x, double y, double count,
                   int c1, int c2, int layer, int zoom);
void  MF_playsound(const char *name);
void  MF_setcolour(int unitid, int c1, int c2);
void  MF_defaultcolour(int unitid);
void  MF_setbackcolour(void);
int   undobuffer_count(void);           /* undo module: #undobuffer */
void  MF_win(void);
void  MF_bonus(void);
void  MF_end(int unitid, int target);
void  MF_allisdone(void);
void  MF_setart(int id, const char *text);
void  MF_musicstate(int state);
void  MF_scrollroom(double dx, double dy);
void  MF_levelrotation(int rot);
int   MF_emptycreate(const char *className, double x, double y);
int   MF_effectcreate(const char *className);
void  MF_remove(int unitid);
void  MF_animframe(int unitid, int frame);
void  MF_restart(void);
void  MF_update(void);
void  MF_log(const char *key);
void  MF_mapcursor(int ox, int oy, int dir);
void  MF_setmaptile(int x, int y, int a, int b);
const char *MF_read(const char *file, const char *group, const char *key);   /* "" if missing */
void  MF_store(const char *file, const char *group, const char *key, const char *value);
int   MF_specialcreate(const char *className);
void  MF_specialremove(int unitid, int mode);
void  MF_cleanspecialremove(int unitid);
void  MF_cleanremove(int unitid);
void  MF_getmapcursor(IntList *out);
void  MF_levelconversion(void);
int   MF_particle(const char *name, double x, double y, int c1, int c2, int layer);
void  MF_changesprite(int unitid, const char *sprite, bool root);
void  MF_restoredefaults(int unitid, const char *sprite, bool root);
void  MF_defaultsprite(int unitid, int a, int icon, const char *kind);
void  MF_intro(void);
void  MF_debugmode(int on);
void  MF_getunits(IntList *out);
void  MF_setfile(const char *file, const char *path);
void  MF_savelevel(int unitid, int value);
void  MF_savepath(int unitid, int value);
void  MF_findgates(IntList *out);
void  MF_loop(const char *name, int count);
void  MF_gateeffect(int unitid, double a, int gatetype);
void  MF_stopsound(const char *name);
void  MF_playsound_freq(const char *name, int freq);
bool  MF_profilefound(void);
int   MF_letter(const char *letter, int owner, const char *type, double x, double y, int layer);
int   MF_creditsletter(const char *letter, double x, double y, int layer, int credits, int vi);
void  MF_getbutton(const char *func, IntList *out);
void  MF_getbuttongroup(const char *group, IntList *out);
void  MF_buttonletterclear(int buttonid);
void  MF_letterclear(const char *group, int mode);    /* mode -1 = nil */
void  MF_letterhide(const char *group, int hide);
void  MF_visible(const char *group, int visible);
void  MF_delete(const char *group);
void  MF_unitbounds(int unitid, double *ytop, double *ybottom);
const char *MF_keyid(int id);
const char *MF_gamepadprofilename(int id);
int   MF_gamepadbuttonid(const char *name);
const char *MF_getprofileID(const char *name);
void  MF_findspecial(const char *name, IntList *out);
void  MF_loadsprite(int unitid, const char *name, int frame, bool root);
void  MF_setroomoffset(double x, double y);
void  MF_setmapcursor(double a, double b, double c, double d);
void  MF_setcolourfromstring(int unitid, const char *colour);
void  MF_playsound_musicvolume(const char *name, int volume);
void  MF_playsound_full(const char *name, int a, int b, int freq);
void  MF_playmusic(const char *name, int a, int b, int c);
void  MF_channelvolume(int channel, int volume);
void  MF_loadbackimage(const char *images);
void  MF_movebackimage(double x, double y);
void  MF_hack_removecredit(const char *name);
void  MF_hack_movecredit(const char *name, const char *ox, const char *oy, int dir);
bool  MF_unfinished(void);
void  MF_filelist(const char *path, const char *pattern, StrList *out);
void  MF_dirlist(const char *pattern, StrList *out);
int   MF_profilefound_ex(char *name, size_t n);     /* -1 = nil, 0 = false, 1 = true */
void  MF_layerset(int layer, int x, int y, int tx, int ty);   /* map[layer]:set */
void  MF_layerunset(int layer, int x, int y);                 /* map[layer]:unset */
void  MF_sublayer(int a, int x, int y, int dir);
void  MF_setsublayer(int a, int x, int y, int z, int dir);
void  MF_leveldata(int unitid);
void  MF_uiscreen(int top);
int   MF_uiscreen_top(void);   /* 3DS: 1 if UI objects are being created on the top screen */   /* 3DS: UI objects created next go to the top screen (1) or the bottom one (0) */

/* ================= undo.c / update.c (undo / action queue) ================= */
int  findupdate(int unitid, PendingUpdate *out, int max);   /* pending "update" actions of a unit */
void addaction_update(int unitid, int x, int y, int dir);   /* dir < 0 = nil */
void doupdate(void);
void updatelist_clear(void);
void newundo(void);
void undo_update(const char *name, int oldx, int oldy, int olddir, int x, int y, int dir, int id);
void undo_create(const char *name, int id, int baseid);     /* baseid < 0 = nil */
void undo_remove(const Unit *u, int baseid);                /* {"remove", ...} with fields read from u */
void undo_visibility(const char *name, int id, int visible);
void undo_colour(int id, int c1, int c2, int a);
void undo_done(const Unit *u);
void undo_levelupdate(double ox, double oy, double nx, double ny, int olddir, int newdir);
void addaction_convert(int unitid, const char *mat, int ingameid, int baseid);
void addaction_emptyconvert(const char *mat, int x, int y);
void addaction_createall(const char *name, const CondList *conds, bool dolevels);
void undo_maprotation(int oldrot, int newrot, int newdir);
void undo(void);
void undostate(bool state);
void undo_reset(void);
void undo_mapcursor(double l3, double l4, double l5, double l10);
void addaction_updatedir(int unitid, int dir);              /* update.c */

/* ================= values.c ================= */
bool soundname_lookup(int id, const char **name, int *count); /* soundnames[id] */
const MenuFuncs *menufuncs_get(const char *menuname);
const BindEntry *bind_get(const char *group, const char *name);           /* binds[group][name] */
const char *bind_find_by_id(const char *group, int id, const BindEntry **out);
int  keyboard_bind_find(const char *keyname);                              /* 1-based, 0 = none */
void values_init(void);
void init(int tilemapid, int rx, int ry, int ts, double xo, double yo,
          int generaldataid, int generaldataid2, int spritedataid, double sw, double sh);
int  key_lookup(const char *key);                       /* keys[key], -1 = missing */
void genflowercolour(char *out, size_t n, int *c1, int *c2);

/* ================= map.c ================= */
void paths_clear(void);
void hiddenmap_clear(void);
void sublevel(const char *name, int lnum, int ltype);       /* lnum UNSET_INT = nil */
const char *uplevel(void);
const char *changelevel(const char *newlevel, int lnum, int ltype, bool resetleveltree);
const char *handlecustomparent(const char *levelid);
void collapseleveltree(void);
void rebuildleveltree(const StrList *tree, const StrList *tree_id);
void storeleveltree(const StrList *tree, const StrList *tree_id);
void getlevelnumber(char *out, size_t n);
void getlevelid(int lnum, int ltype, const char *level, char *out, size_t n);
void unlockeffect(int dataid, int cursorid);
void unlocklevels(int x, int y, bool visuals, bool reveal);
bool checkhidden(int x, int y, IntList *out);
void prizeget(int id);
void hiddendata(int x, int y, bool reveal);
void getleveltree(char *out, size_t n);
void getleveltree_id(char *out, size_t n);
void openlevels(void);
void addpath(int id);
void addspecial(int id);
void loadlevelcompletion(void);
void revealpaths(int dataid);
void opengate(int unitid);
void mapunlock(int dataid, int cursorid);
void mapunlock_transition(int dataid, int cursorid);
void getgates(void);
void gateunlock(int dataid, int cursorid);
void handlespecial(int unitid, const char *type, const StrList *data);
void checkmaplevel(int unitid);

/* ================= menu.c ================= */
void menu_init(const char *first);
void writetext(const char *text, int owner, double x, double y, const char *type,
               bool centered, int layer, bool absolute, const int *colours, int credits);
void langtext(const char *id, char *out, size_t n);
void erase(char *text);
int  createbutton(const char *func, double x, double y, int layer, double xscale, double yscale,
                  const char *text, const char *menuname, int c1_, int c2_, const char *id_,
                  bool disabled, int selected);       /* c1_/c2_ < 0 = default */
void updatebuttontext(const char *func, const char *text, const char *menuname);
void updatebuttoncolour(int unitid, int value);
void slider(const char *func, double x, double y, double width, const int colour[2], const int colour2[2],
            const char *id, double minimum, double maximum, double current);
void displaylevelname(const char *name, const char *level, int layer, const char *group,
                      bool hasxy, double x, double y, bool absolute);
void submenu(const char *menuitem);
void changemenu(const char *menuitem);
void closemenu(void);
void scrollarea(const IntList *list);
int  gettoggle(int value, int *c1, int *c2);
void makeselection(const StrList *options, int choice);   /* choice 1-based as in Lua */
void creditstext(const char *text, int id);
void clearletters(const char *group);
int  createcontrolicon(const char *name, bool gamepad, double x, double y, const char *iid, int update_, int layer_);
void updatecontrolicons(bool gamepad);
const char *getcontrolname(int type, int id);
void getcontrolid(const char *type, const char *id, int *group, int *result);
int  geticon(int mode, const char *rawname, const char *name, char *outname, size_t n);
void undotooltip(int state);
const char *menu_position(const char *menuname, int x, int y, const char *build,
                          int *xdim, int *ydim, int *ox, int *oy);
void introlangtext(void);

/* ================= ending.c ================= */
void ending(int enddataid);
void allisdone(int enddataid);
void dointro(int introdataid);

/* ================= editor.c ================= */
void loadtileset(void);
void editor_setunitmap(void);
void placetile(const char *name, int x, int y, int z, int dir, bool loading);   /* dir < 0 = default 3 */
void copytile(int data, int unitid);
void removetile(int unitid, int x, int y);
void changetile(const char *name, int x, int y, int z, int dir, int unitid);
void buttonposition(int unitid, int id);
void writename(const char *name);
void levelname(const char *name);
void createlist(int id, const char *name, const char *folder, const char *menuname, const char *buttontype);
void levellist(int unitid, int id);
void spritelist(int unitid, int id);
void iconlist(int unitid, int id);
void editordelete(int id);
void editor_moveall(int dir);
void editor_objectselectionhack(int choice, const char *id);
void writerules(const char *parent, const char *name, double x, double y);
void rule_text(const Rule *r, char *out, size_t n);

/* ================= tools.c ================= */
void  babalog(const char *fmt, ...);
void  unitmap_init(void);
void  unitmap_free(void);
IntList *tile_at(int tileid);
int   uth_get(int tileid, const char *name);
void  uth_add(int tileid, const char *name, int delta);

int   rotate(int dir);
const char *getname(const Unit *u);
bool  stringintable(const char *s, const StrList *data);
void  findall(const char *name, const CondList *conds, IntList *out);
void  delunit(int unitid);
void  findtype(const char *name, const CondList *conds, int x, int y, int exclude, IntList *out);
void  findobstacle(int x, int y, IntList *out);
void  findtext(int x, int y, IntList *out);
void  findallhere(int x, int y, int exclude, bool paths, IntList *out);
void  findempty(IntList *out);                    /* outputs tile ids */
void  addunitmap(int id, int x, int y, const char *name);
void  updateunitmap(int id, int oldx, int oldy, int x, int y, const char *name);
int   newid(void);
int   getunitid(int id);
bool  floating(int id1, int id2);
bool  issafe(int unitid, int x, int y);
bool  issleep(int unitid);
const char *getmat(const char *m);
void  findunitat(const char *name, int x, int y, IntList *out);
void  getemptytiles(IntList *out);                /* outputs tile ids */
int   mapcells(void);
double checkeffecthistory(const char *id, const char **sound, bool *existed);
void  updateeffecthistory(void);
void  reseteffecthistory(void);
void  parsesurrounds(Surrounds *s);
void  surrounds_free(Surrounds *s);

/* ================= features.c ================= */
bool findfeature(const char *r1, const char *r2, const char *r3, MatchList *out);
bool findfeatureat(const char *r1, const char *r2, const char *r3, int x, int y, IntList *out);
bool hasfeature(const char *r1, const char *r2, const char *r3, int unitid, int x, int y);
void findallfeature(const char *r1, const char *r2, const char *r3, IntList *out);
void getunitswitheffect(const char *r3, IntList *out);
void getunitswithverb(const char *r2, VerbGroupList *out);

/* ================= conditions.c ================= */
bool testcond(const CondList *conds, int unitid, int x, int y);

/* ================= rules.c: conds / ids helpers ================= */
void cl_push(CondList *cl, const char *name, const StrList *params);
void cl_copy(CondList *dst, const CondList *src);
void cl_append(CondList *dst, const CondList *src);
void cl_free(CondList *cl);
void ids_push_copy(IdGroups *g, const IntList *src);
void ids_copy(IdGroups *dst, const IdGroups *src);
void ids_free(IdGroups *g);
void wordunits_clear(WordUnitList *l);

/* ================= rules.c ================= */
void  code(void);
void  codecheck(int unitid, int ox, int oy, IntList *out);
void  addoption(const BaseRule *option, const CondList *conds, const IdGroups *ids, bool visible);
void  postrules(void);
void  grouprules(void);
void  ruleblockeffect(void);
void  features_clear(void);
Rule *copyrule(const Rule *r);
bool  comparerules(const BaseRule *a, const BaseRule *b);
void  findgroup(MatchList *out);

/* ================= colours.c ================= */
void setcolour(int unitid, const char *value_);
void getcolour(int unitid, const char *value_, int *c1, int *c2);
void getuicolour(const char *which, const char *subwhich, int *c1, int *c2);
void updatecolours(bool edit);
void addobjectcolour(const char *name, const char *which, int c1, int c2);
void getobjectcolour(int unitid, const char *which, int *c1, int *c2);
void updateunitcolour(int unitid, bool edit);
void updateallcolours(void);
void setthisuicolour(int unitid, const char *id, const char *id2);
void setbackcolour(void);

/* ================= metadata.c / dynamictiling.c ================= */
void getmetadata(Unit *unit);
int  dynamictile(int unitid, int x, int y, const char *name, const char *const *extra, int nextra);
void dynamictiling(void);
void dynamic(int id, const char *const *extra, int nextra);
void dynamicat(int x, int y);

/* ================= tools2.c ================= */
void addunit(int id);
void addunit_ex(int id, bool undoing);   /* Lua addunit(id, undoing_) */
void clearunits(void);
void smallclear(void);
void clear(void);
void command(int keyid, const char *key, int player);
void createall(const char *name, const CondList *conds, bool hasxy, int x, int y, int id, bool dolevels);
void setunitmap(void);
void setundo(int v);
void victory(void);
void poscorrect(int unitid, double rotation, double zoom, double offset);
void levelborder(bool absolute, double ox_, double oy_);
void updatescreen(double x, double y);
void updateroomsize(int tilesize_, int rx, int ry);
void delete_unit(int unitid, int x, int y, bool total);   /* Lua delete() */
void update(int unitid, int x, int y, int dir);           /* dir < 0 = keep */
void updatedir(int unitid, int dir);
int  copy(int unitid, int x, int y);
int  create(const char *name, int x, int y, int dir, int oldx, int oldy, int floatv);
void inside(const char *name, int x, int y, int dir, int unitid);
void animate(void);
bool issolid(int unitid);
bool isgone(int unitid);
bool floating_level(int id);
void destroylevel(void);
void checkwordchanges(int unitid);
void setsoundname(const char *type, int id, const char *shortsuffix);
void checkturnsound(void);
void getlevelsurrounds(int levelid);
bool isthis(const RuleList *lookup, const char *rule);
void xthis(const RuleList *lookup, const char *name, const char *verb, StrList *out);
void movelist_clear(void);

/* ================= movement.c ================= */
void movecommand(int ox, int oy, int dir, int playerid);
bool move(int unitid, int ox, int oy, int dir, const SpecialList *specials, bool instant, bool simulate);
int  trypush(int unitid, int ox, int oy, int dir, bool pulling, int x_, int y_, const char *reason, int pusherid);
int  dopush(int unitid, int ox, int oy, int dir, bool pulling, int x_, int y_, const char *reason, int pusherid);
void check_public(int unitid, int x, int y, int dir, bool pulling, const char *reason,
                  IntList *result, IntList *results, SpecialList *specials);   /* caller frees the lists */

/* ================= blocks.c ================= */
void statusblock(const IntList *ids, bool undoing);       /* ids NULL = all units */
void moveblock(void);
void fallblock(const IntList *things);                    /* NULL = all FALL units */
void block(bool small);
void startblock(bool light);
void levelblock(void);
void findplayer(void);
bool findfears(int unitid, int *dir);

/* ================= convert.c ================= */
void conversion(bool dolevels);
void convert(const char *stuff, const MatchList *mats, bool dolevels);
void dolevelconversions(void);
void levelconversion_check(void);   /* LEVEL IS X, once per turn (see convert.c) */
void doconvert_unit(int unitid, const char *mat2, int ingameid, int baseingameid);  /* style "convert" */
void doconvert_empty(const char *mat2, int i, int j);                              /* style "emptyconvert" */
void handleconvertedlevels(const char *level, const StrList *mats);
void convertlevel(void);
void levelconversions_add(const char *mat, const CondList *conds);
void levelconversions_clear(void);

/* ================= changes.c ================= */
void savechange(const char *target, const ChangeParams *p, int updateid);
void savechange_levelnum(int icon, const char *file, int root, int updateid);
void storechanges(void);
void restoredefaults(void);
void dospritechanges(const char *name);
void dochanges(int unitid);
void dochanges_full(const char *name);
void resetchanges(int unitid);
void addchange(int unitid);

/* ================= effects.c ================= */
void effects(int timer);
void doeffect(int timer, const char *keyword, const char *particle, int count, int chance,
              int timing, int c1, int c2, const char *specialrule, int layer);
void domaprotation(void);
void levelparticles(const char *name);
void dotransition(void);
void particles(const char *name, double x, double y, double count, int c1, int c2, int layer, int zoom);
void doparticles(const char *name, double x, double y, int count, int c1, int c2, int layer, int zoom);

/* ================= load.c ================= */
void setupmenu(int editorid, int editor2id);
void generatetiles(void);
void worldinit(void);
const char *loadtile(int x, int y);
void firstlevel(void);

/* ================= debug.c ================= */
void listrules(void);
void editordebug(void);
void restore(void);
void debugfunction(void);
void timedmessage(const char *text);

#endif