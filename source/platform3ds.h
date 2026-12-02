#ifndef PLATFORM3DS_H
#define PLATFORM3DS_H

#include <3ds.h>
#include <citro2d.h>
#include "baba.h"

#define TOP_W 400
#define TOP_H 240
#define BOT_W 320
#define BOT_H 240
#define BASE_TILE 16                     /* game "tilesize" on 3DS */

#define SAVE_DIR  "sdmc:/3ds/babaisyou"
#define ROMFS_DIR "romfs:/"

/* game key ids (values.lua: keys) */
enum { K_RIGHT = 0, K_UP = 1, K_LEFT = 2, K_DOWN = 3, K_IDLE = 4, K_RESTART = 5, K_UNDO = 6 };

/* ---- 3DS button mapping: change here ---- */
#define BTN_IDLE     (KEY_A)
#define BTN_UNDO     (KEY_B | KEY_L)
#define BTN_RESTART  (KEY_Y)
#define BTN_PAUSE    (KEY_START)
#define BTN_RULES    (KEY_SELECT)
#define BTN_CONFIRM  (KEY_A)
#define BTN_BACK     (KEY_B)
#define BTN_ZOOM     (KEY_R | KEY_ZR)     /* zoom mode on/off (render3ds.c) */

#define DIR_RIGHT (KEY_DRIGHT | KEY_CPAD_RIGHT)
#define DIR_UP    (KEY_DUP    | KEY_CPAD_UP)
#define DIR_LEFT  (KEY_DLEFT  | KEY_CPAD_LEFT)
#define DIR_DOWN  (KEY_DDOWN  | KEY_CPAD_DOWN)

/* host state */
extern bool host_won, host_bonus, host_restart_req, host_end;
extern bool show_rules;
extern char host_newclear[USTRLEN];      /* level cleared for the first time: the map plays its unlock */
extern char host_mapclear[USTRLEN];      /* map cleared: its icon plays the unlock on the parent map */

/* main3ds.c */
void game_boot(void);
void game_turn(int keyid);
void game_undo(void);
void game_restart(bool force);
void game_to_main(void);
void layout_level(void);
bool in_game(void);
void slot_start(int slot);
void host_log(const char *s);

/* level3ds.c (pending: .l tile decoding) */
bool level_load(const char *levelname);
bool map_enter(void);                    /* A on a map: enter the level under the cursor */
void map_anim_update(void);              /* once per frame: drives the map unlock / gate animations */
bool map_cursor_info(char *id, size_t idn, char *name, size_t namen);   /* level under the map cursor */
const char *art_text(void);              /* gallery caption set by MF_setart(), "" if none */

/* input3ds.c / menu3ds.c */
void input_update(void);
void menu3ds_update(u32 down, u32 held, const touchPosition *tp);
const char *menu3ds_selected(void);
void touch_buttons_game(int *n, const char *const **labels);

/* audio3ds.c */
void audio_init(void);
void audio_update(void);                 /* once per frame: volumes from the settings */
void audio_exit(void);
void audio_music(const char *name);      /* Data/Music/<name>.ogg, looping; "" stops */
void audio_level_music(const char *level);   /* music= of the loaded .ld, with defaults */
void audio_turn_sounds(void);            /* TURNSOUND / REMOVALSOUND chosen during the turn */
const char *audio_warning(void);
void audio_preload(const char *const *names, int n);   /* decodes these effects in the background */         /* why audio is off, "" if it works (shown on the main menu) */

/* particles3ds.c */
void particles_clear(void);              /* level change */
void particles_update(void);             /* once per frame during play */
void particles_effects(void);            /* once per frame during play: effects() of WIN, HOT, SLEEP... */
void particles_draw(void);               /* in draw_level(), above the objects */
void levelparticles_start(void);         /* level_load(): particles= of the .ld (snow, bubbles...) */
void levelparticles_update(void);        /* once per frame during play */
void levelparticles_draw(bool infront);  /* draw_level(): false below the objects, true above (snow) */

/* transition3ds.c */
void transition_level(const char *level);   /* blobs close, level_load(level), blobs open */
bool transition_active(void);            /* input is ignored meanwhile */
void transition_update(void);            /* once per frame */
void transition_draw(void);              /* top screen, above everything */

/* sequences3ds.c: intro, ending, ALL IS DONE, credits */
void sequences_update(void);             /* once per frame */
void sequences_draw_top(void);
void sequences_level_loaded(void);       /* end of level_load(): starts the intro if requested */
bool sequences_active(void);             /* input is ignored meanwhile */
bool sequences_fullscreen(void);         /* ending / ALL IS DONE (not the intro) */
void credits_menu_open(void);            /* main menu credits, bottom screen */
bool credits_menu_update(u32 down);      /* false when finished */
void credits_menu_draw(void);

/* storage3ds.c */
void storage_init(void);
void storage_flush(void);
void storage_erase(const char *savefile);

/* objects3ds.c */
#define ID_BASE 16
#define CUSTOMSPRITE_NAME 5              /* customsprite: strings[] with the MF_loadsprite() name */
#define CUSTOMSPRITE_ROOT 11             /* customsprite: flags[] = sprite in Data/Sprites only */
/* px, py: drawn position in tiles, sliding towards XPOS/YPOS (positions_update) */
typedef struct HostObj { Unit u; int c1, c2; bool alive, pending, top, placed; float px, py; } HostObj;
HostObj *host_obj(int id);
int  host_first(void);
int  host_next(int id);
void objects_gc(void);
void positions_update(void);             /* once per frame during play: smooth movement, DONE */
#define DONE_TICKS 60                    /* DONE objects rise and fade for this many ticks */
void objects_clear_ui(void);
void objects_clear_level(void);
void map_resize(int w, int h);

/* render3ds.c */
void render_init(void);
void render_frame(void);
void render_exit(void);
void background_from_level(void);
void render_snap_view(void);
void zoom_toggle(void);
void rules_scroll_by(float dy);          /* bottom rules panel, dragged with the stylus */                  /* zoom mode: 24 px tiles, camera on the YOU objects */
void text_glyph(unsigned char c, float cx, float cy, u32 col);   /* game font, one character */
void text_coded(const char *s, float cx, float y);               /* line with $c1,c2 colours */             /* the level view jumps to Xoffset/Yoffset (no scrolling) */        /* level_load(): [images] of the .ld (main map island) */

/* sprites3ds.c */
void sprites_init(void);
void sprites_new_level(void);
u32  sprites_colour(int c1, int c2);
const C2D_Image *sprite_for_unit(const Unit *u, int wobble);
const C2D_Image *sprite_named(const char *name, bool root);   /* "<name>.spr", e.g. default_1, icon_lake_1 */
const C2D_Image *sprite_glyph(unsigned char c);               /* game font, Data/Font/<hex>.spr */
const C2D_Image *sprite_image(const char *name, int wobble);  /* level background, Data/Worlds/<w>/Images */
const C2D_Image *sprite_ui(const char *name);                 /* Data/UI/<name>.spr, e.g. blocked_1 */
int  sprites_wobble_frame(void);
void sprites_tick(void);                 /* once per frame: advances the wobble */
void sprites_draw(const C2D_Image *img, float cx, float cy, float scale, u32 colour, float depth);

#endif