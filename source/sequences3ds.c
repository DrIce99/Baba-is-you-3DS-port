#include <citro2d.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform3ds.h"

/* Intro, ending and ALL IS DONE: the engine side of dointro(), ending() and allisdone()
   (ending.c). In the original the MMF engine ran these functions every frame on two data
   objects ("enddata", "introdata") and animated the objects they create: Flower_center (+ its
   petals), Ending_credits (96 px credit tiles), Ending_theend / Ending_theend_back,
   Ending_done_blob, and the scrolling credits. Images and frame lists come from the
   executable (tools/extract_images.py, SEQUENCE_OBJECTS / ENDING_CREDITS); motion, sizes and
   timings that were in MMF events are reconstructed.

   Coordinates: these sequences use screenw/screenh, which init() set to the bottom screen
   (menus). While a sequence runs they are switched to the top screen, where it is drawn. */

/* host-side animation state kept in values the Lua does not use */
#define V_ANIM   28      /* animation tick counter */
#define V_STATE  29      /* last state seen (flowers) / removing flag (credit tiles) */
#define V_SCALE  30      /* drawn scale 0..1 */
#define V_INIT   31      /* 1 once placed by the host */

static int endid, introid;
static bool intro_pending, active, rolling;

/* sounds of the sequences, decoded in the background before they are needed (audio_preload):
   decoding them on first use stalled the intro. Names missing from Data/Sounds are skipped. */
static const char *const INTRO_SOUNDS[] = {
    "intro_reverse_baba", "whoooooosh_loud", "intro_disappear_1", "intro_flower_1",
    "intro_flower_2", "intro_flower_3", "intro_flower_4", "intro_flower_5", "intro_flower_6",
    "intro_flower_7",
};
static const char *const ENDING_SOUNDS[] = {
    "ending_reverse_baba_loop_start", "ending_reverse_baba_loop_end", "dididi", "themetune",
    "intro_flower_1", "intro_flower_2", "intro_flower_3", "intro_flower_4", "intro_flower_5",
    "intro_flower_6", "intro_flower_7",
};
static const char *const DONE_SOUNDS[] = { "whoooooosh", "burn3_short", "ending_rumble_quiet" };
#define NSOUNDS(a) (int)(sizeof a / sizeof a[0])

/* ======================= scrolling credits ======================= */
#define ROLL_MAX 220
static char roll_lines[ROLL_MAX][192];
static int roll_count;
static float roll_y, roll_spacing;

static int visible_len(const char *s) {
    int n = 0;
    for (; *s; s++) {
        if (*s == '$' && s[1] && s[2] == ',' && s[3]) { s += 3; continue; }
        n++;
    }
    return n;
}

static void roll_add(const char *s) {
    if (roll_count < ROLL_MAX) snprintf(roll_lines[roll_count++], sizeof roll_lines[0], "%s", s);
}

/* Lines of credits*.txt: "#key" = langtext, "$c1,c2" = colour of what follows, lowercase like
   the rest of the game. Lines longer than maxchars are split at the "$x,y-" separators
   between names (one name per line). */
static void roll_load(const char *file, int maxchars, bool conversion) {
    roll_count = 0;
    char path[USTRLEN * 2];
    snprintf(path, sizeof path, ROMFS_DIR "Data/Worlds/%s/%s", generaldata->strings[WORLD], file);
    FILE *fp = fopen(path, "rb");
    char raw[256];
    while (fp && fgets(raw, sizeof raw, fp)) {
        char line[512] = "";
        size_t o = 0;
        for (const char *p = raw; *p && *p != '\r' && *p != '\n' && o < sizeof line - 1;) {
            if (*p == '#') {                               /* #key -> langtext */
                char key[STRLEN], res[USTRLEN];
                size_t n = strcspn(p + 1, " \r\n");
                snprintf(key, sizeof key, "%.*s", (int)(n < STRLEN - 1 ? n : STRLEN - 1), p + 1);
                langtext(key, res, sizeof res);
                for (const char *r = res; *r && o < sizeof line - 1; r++) line[o++] = *r;
                p += n + 1;
            } else {
                unsigned char c = (unsigned char)*p++;
                if (c >= 'A' && c <= 'Z') c = (unsigned char)tolower(c);
                else if (c >= 0xC0 && c <= 0xDE && c != 0xD7) c = (unsigned char)(c + 0x20);
                line[o++] = (char)c;
            }
        }
        line[o] = 0;

        /* split at separators until every piece fits */
        char *s = line;
        while (visible_len(s) > maxchars) {
            char *cut = NULL;
            for (char *q = s + 1; *q; q++) {
                if (q[0] == '$' && q[1] && q[2] == ',' && q[3] && q[4] == '-') {
                    char save = *q; *q = 0;
                    bool fits = visible_len(s) <= maxchars;
                    *q = save;
                    if (fits || !cut) cut = q;
                    if (!fits) break;
                }
            }
            if (!cut) break;
            char piece[192];
            snprintf(piece, sizeof piece, "%.*s", (int)(cut - s), s);
            roll_add(piece);
            s = cut + 5;                                   /* skip "$x,y-" */
            while (*s == ' ') s++;
            if (*s != '$') {                               /* keep the names' colour */
                static char rest[512];
                snprintf(rest, sizeof rest, "$4,2%s", s);
                s = rest;
            }
        }
        roll_add(s);
    }
    if (fp) fclose(fp);
    if (conversion) {                                      /* this port */
        roll_add(" ");
        roll_add("nintendo 3ds port");
        roll_add("$4,1conversion (lua-c): drice");
    }
}

static void roll_start(const char *file, int maxchars, float starty, float spacing, bool conversion) {
    roll_load(file, maxchars, conversion);
    roll_y = starty;
    roll_spacing = spacing;
    rolling = true;
}

static float roll_end_y(void) { return roll_y + roll_count * roll_spacing; }

static void roll_draw(float cx, float screen_h) {
    for (int i = 0; i < roll_count; i++) {
        float y = roll_y + i * roll_spacing;
        if (y < -16 || y > screen_h) continue;
        text_coded(roll_lines[i], cx, y);
    }
}

/* ======================= main menu credits (bottom screen) ======================= */
static bool menu_credits;

void credits_menu_open(void) {
    roll_start("credits.txt", 30, BOT_H + 4, 16, true);
    menu_credits = true;
}

/* returns false when the credits are over (any button, or the end) */
bool credits_menu_update(u32 down) {
    roll_y -= 0.6f;
    if ((down & (BTN_BACK | BTN_CONFIRM | KEY_START | KEY_TOUCH)) || roll_end_y() < -4) {
        menu_credits = rolling = false;
        return false;
    }
    return true;
}

void credits_menu_draw(void) { if (menu_credits) roll_draw(BOT_W * 0.5f, BOT_H); }

/* ======================= data objects and triggers ======================= */
static Unit *data(int *id, const char *cls) {
    if (!*id || !host_obj(*id)) *id = MF_specialcreate(cls);
    return MF_getunit(*id);
}

static void screen_to_top(bool top) {
    screenw = top ? TOP_W : BOT_W;
    screenh = top ? TOP_H : BOT_H;
}

/* END: the YOU unit (player) reached an object that IS END (target). ending() reads the player
   as "ended" (values[3], hidden and turned into a flower) and the target as "ender" (values[4]). */
void MF_end(int player, int target) {
    Unit *e = data(&endid, "Enddata");
    if (VI(e, ENDPHASE) > 0 || VI(e, ALLISDONE) > 0) return;
    for (int i = 0; i < MAX_VALUES; i++) e->values[i] = 0;
    e->values[ENDPHASE] = 1;
    audio_preload(ENDING_SOUNDS, NSOUNDS(ENDING_SOUNDS));
    e->values[3] = player;
    e->values[4] = target;
    generaldata->values[IGNORE] = 1;
    MF_store("save", generaldata->strings[WORLD], "end", "1");   /* slot label: flag icon */
    storage_flush();
    screen_to_top(true);
    active = true;
}

void MF_allisdone(void) {
    Unit *e = data(&endid, "Enddata");
    if (VI(e, ENDPHASE) > 0 || VI(e, ALLISDONE) > 0) return;
    for (int i = 0; i < MAX_VALUES; i++) e->values[i] = 0;
    e->values[ALLISDONE] = 1;
    audio_preload(DONE_SOUNDS, NSOUNDS(DONE_SOUNDS));
    MF_store("save", generaldata->strings[WORLD], "done", "1");  /* slot label: Baba icon */
    storage_flush();
    screen_to_top(true);
    active = true;
}


/* firstlevel() calls it before the level is loaded: started by sequences_level_loaded() */
void MF_intro(void) {
    intro_pending = true;
    audio_preload(INTRO_SOUNDS, NSOUNDS(INTRO_SOUNDS));   /* the first flower comes after ~3 s */
}

/* Intro set-up (MMF): the words are hidden and revealed one by one by dointro(); the objects
   wait greyed out and floating until settle_unit() gives them their colour and layer. */
void sequences_level_loaded(void) {
    if (!intro_pending) return;
    intro_pending = false;
    Unit *d = data(&introid, "Introdata");
    for (int i = 0; i < MAX_VALUES; i++) d->values[i] = 0;
    d->values[INTROPHASE] = 2;
    d->values[VERYFIRSTTIME] = 1;
    generaldata->values[IGNORE] = 1;
    for (int i = 0; i < units.count; i++) {
        Unit *u = units.items[i];
        if (streq(u->strings[UNITTYPE], "text")) u->visible = false;
        else {
            u->values[FLOAT] = 1;
            MF_setcolour(u->fixed, 0, 1);
        }
    }
    active = true;
}

bool sequences_active(void) { return active; }

bool sequences_fullscreen(void) {
    if (!active || !endid || !host_obj(endid)) return false;
    Unit *e = MF_getunit(endid);
    return VI(e, ENDPHASE) > 0 || VI(e, ALLISDONE) > 0;
}

/* back to the main menu at the end of the ending / ALL IS DONE */
static void finish(void) {
    Unit *e = MF_getunit(endid);
    for (int i = 0; i < MAX_VALUES; i++) e->values[i] = 0;
    generaldata->values[IGNORE] = 0;
    generaldata->values[MODE] = 0;
    generaldata->values[ONLYARROWS] = 0;
    generaldata2->values[ENDINGGOING] = 0;
    rolling = false;
    active = false;
    MF_loop("clear", 1);                      /* credit tiles, flowers, "the end", background */
    screen_to_top(false);
    game_to_main();
}

/* ======================= credit tiles (MF_hack_*) ======================= */
void MF_hack_removecredit(const char *name) {
    IntList ids = {0};
    MF_findspecial(name, &ids);
    for (int i = 0; i < ids.count; i++) {
        Unit *u = MF_getunit(ids.data[i]);
        if (streq(u->className, "Ending_credits")) u->values[V_STATE] = 1;   /* shrinks, then removed */
    }
    il_free(&ids);
}

/* moves a tile by (dx, dy) tiles of 96 px; dir >= 0 changes its picture */
void MF_hack_movecredit(const char *name, const char *dx, const char *dy, int dir) {
    IntList ids = {0};
    MF_findspecial(name, &ids);
    for (int i = 0; i < ids.count; i++) {
        Unit *u = MF_getunit(ids.data[i]);
        if (!streq(u->className, "Ending_credits")) continue;
        u->values[XPOS] += atof(dx) * 96;
        u->values[YPOS] += atof(dy) * 96;
        if (dir >= 0) u->direction = dir;
    }
    il_free(&ids);
}

/* ======================= per frame ======================= */
static void anim_objects(float scroll) {
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        u->values[V_ANIM] += 1;
        if (streq(u->className, "Ending_credits")) {
            u->values[YPOS] -= scroll;
            if (VI(u, V_INIT) == 0) { u->x = u->values[XPOS]; u->y = u->values[YPOS]; u->values[V_INIT] = 1; }
            u->x += (u->values[XPOS] - u->x) * 0.25;      /* slides to its place */
            u->y += (u->values[YPOS] - u->y) * 0.25;
            if (VI(u, V_STATE) == 1) {
                u->values[V_SCALE] -= 0.125;
                if (u->values[V_SCALE] <= 0) MF_cleanremove(id);
            } else if (u->values[V_SCALE] < 1) u->values[V_SCALE] = fmin(1, u->values[V_SCALE] + 0.125);
        } else if (streq(u->className, "Flower_center")) {
            if (VI(u, V_INIT) == 0) {
                /* the ending places its flowers in room coordinates without the room offset
                   (only "otherarea" adds it); the intro uses the units' screen positions */
                if (endid && VI(MF_getunit(endid), ENDPHASE) > 0 && !streq(u->strings[2], "otherarea")) {
                    u->x += Xoffset;
                    u->y += Yoffset;
                }
                u->values[V_INIT] = 1;
            }
            int state = VI(u, 6);
            if (state != VI(u, V_STATE)) { u->values[V_STATE] = state; u->values[V_ANIM] = 0; }
            if (state == 2) {                              /* closing */
                u->values[V_SCALE] -= 1.0 / 30;
                if (u->values[V_SCALE] <= 0) MF_cleanremove(id);
            } else if (u->values[V_SCALE] < 1) u->values[V_SCALE] = fmin(1, u->values[V_SCALE] + 1.0 / 30);
            u->angle += state == 3 ? 3 : 0.6;
        } else if (streq(u->className, "Ending_done_blob")) {
            if (VI(u, EFFECT) == 1 && u->scaleX < 12) { u->scaleX *= 1.0095; u->scaleY = u->scaleX; }
        }
    }
}

void sequences_update(void) {
    if (!active) return;
    float scroll = 0;

    if (introid && host_obj(introid) && VI(MF_getunit(introid), INTROPHASE) > 0) {
        dointro(introid);
        if (VI(MF_getunit(introid), INTROPHASE) == 0) active = false;   /* phase 7 -> 0: done */
    }

    if (endid && host_obj(endid)) {
        Unit *e = MF_getunit(endid);
        if (VI(e, ENDPHASE) > 0) {
            ending(endid);
            int phase = VI(e, ENDPHASE), timer = VI(e, ENDTIMER);
            if (phase == 5) {                              /* credits roll with the tiles */
                if (!rolling) roll_start("credits.txt", 38, TOP_H + 8, 36, true);
                scroll = 1.0f;
                roll_y -= scroll;
                if (roll_end_y() < -16) {
                    rolling = false;
                    e->values[ENDPHASE] = 6;
                    e->values[ENDTIMER] = 0;
                    MF_letterclear("credits", -1);
                }
            } else if (phase == 6 && timer > 240 && (hidKeysDown() & (BTN_CONFIRM | BTN_BACK | KEY_START | KEY_TOUCH))) {
                finish();
                return;
            }
        } else if (VI(e, ALLISDONE) > 0) {
            allisdone(endid);
            int phase = VI(e, ALLISDONE), timer = VI(e, ENDTIMER);
            if (phase == 3 && timer >= 350) {              /* allisdone() opened "endcredits" */
                if (!rolling) roll_start("credits_short2.txt", 38, TOP_H + 8, 24, false);
                roll_y -= 0.8f;
                if (roll_end_y() < -16 || (timer > 400 && (hidKeysDown() & (BTN_BACK | KEY_START)))) {
                    finish();
                    return;
                }
            }
        }
    }
    anim_objects(scroll);
}

/* ======================= drawing (top screen, screen coordinates) ======================= */
static const C2D_Image *frame_of(const char *name, int anim, int frame) {
    char s[48];
    snprintf(s, sizeof s, "%s_%d_%d", name, anim, frame);
    return sprite_ui(s);
}

static void draw_img(const C2D_Image *img, float x, float y, float scale, float angle, u32 col, float z) {
    if (!img || scale <= 0.01f) return;
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, col, 1.0f);
    C2D_DrawImageAtRotated(*img, x, y, z, angle, &tint, scale, scale);
}

static u32 flower_colour(const Unit *u) {
    const char *c = u->strings[1];
    if (strchr(c, ',')) return sprites_colour(atoi(c), atoi(strchr(c, ',') + 1));
    char textname[STRLEN + 8];
    snprintf(textname, sizeof textname, "text_%s", u->strings[2]);  /* colour of the word */
    const char *ref = sm_get(&unitreference, textname);
    TileData *t = ref ? sm_get(&tileslist, ref) : NULL;
    if (t) return sprites_colour(t->active.set ? t->active.c1 : t->colour.c1, t->active.set ? t->active.c2 : t->colour.c2);
    return sprites_colour(4, 1);
}

/* Flower_center: centre + rings of petals (values[8] = layers, at least 1; 6 petals each),
   growing in, turning slowly, closing (values[6] = 2) */
static void draw_flower(Unit *u, int wobble) {
    float s = (float)u->values[V_SCALE];
    if (s <= 0.01f) return;
    int layers = VI(u, 8) > 0 ? VI(u, 8) : 1;
    if (layers > 15) layers = 15;
    u32 col = flower_colour(u);
    int state = VI(u, 6), t = VI(u, V_ANIM);
    float base = (float)(u->angle * M_PI / 180);

    for (int l = layers - 1; l >= 0; l--) {
        int petals = 6 + l * 2;
        float ls = s * (0.5f + 0.22f * l);
        for (int p = 0; p < petals; p++) {
            float a = base * (l % 2 ? -1 : 1) + p * 2 * (float)M_PI / petals + l * 0.4f;
            /* petal: 48x24 with the hotspot at its inner end, so it points outwards.
               Appearing: animation 1 (6 frames, speed 20); then the 3-frame loop, 3 for "you" */
            int anim, fr;
            if (state == 0 && t < 30) { anim = 1; fr = t * 20 / 100 < 5 ? t * 20 / 100 : 5; }
            else { anim = (state == 3 || streq(u->strings[2], "you")) ? 3 : 0; fr = (wobble - 1) % 3; }
            const C2D_Image *img = frame_of("flower_petal", anim, fr);
            if (!img) continue;
            float d = 6 * ls;
            C2D_ImageTint tint;
            C2D_PlainImageTint(&tint, col, 1.0f);
            C2D_DrawImageAtRotated(*img, (float)u->x + cosf(a) * d, (float)u->y + sinf(a) * d, 0.8f, a, &tint, ls * 0.75f, ls * 0.75f);
        }
    }
    draw_img(frame_of("flower_center", 0, (wobble - 1) % 3), (float)u->x, (float)u->y, s, 0, sprites_colour(2, 4), 0.81f);
}

static void draw_theend(Unit *u, const char *name, int n0) {
    int t = VI(u, V_ANIM), f = t * 15 / 100;
    const C2D_Image *img = f < n0 ? frame_of(name, 0, f) : frame_of(name, 1, (t / 8) % 3);
    HostObj *o = host_obj(u->fixed);
    u32 col = streq(name, "theend_back") ? sprites_colour(0, 4) : sprites_colour(o->c1, o->c2);
    draw_img(img, (float)u->x, (float)u->y, 1, 0, col, 0.9f);
}

void sequences_draw_top(void) {
    if (!active) return;
    int wobble = sprites_wobble_frame();
    C2D_ViewReset();

    /* back panel of "the end" first, then flowers, tiles, the writing */
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (streq(u->className, "Ending_theend_back")) draw_theend(u, "theend_back", 13);
        else if (streq(u->className, "Ending_done_blob"))
            draw_img(frame_of("done_blob", 0, 0), (float)u->x, (float)u->y, (float)u->scaleX * 0.5f, 0, sprites_colour(0, 4), 0.7f);
    }
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (!u->visible) continue;
        if (streq(u->className, "Flower_center")) draw_flower(u, wobble);
        else if (streq(u->className, "Ending_credits")) {
            HostObj *o = host_obj(id);
            draw_img(frame_of("credit", u->direction, (wobble - 1) % 3), (float)u->x, (float)u->y,
                     (float)u->values[V_SCALE], 0, sprites_colour(o->c1, o->c2), 0.85f);
        } else if (streq(u->className, "Ending_theend")) draw_theend(u, "theend", 16);
    }
    /* writetext() letters of the ending (conversion credit in phase 4, "thank you for playing!"
       in phase 6): draw_ui() only runs outside the game */
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (!u->visible || !streq(u->className, "Letter")) continue;
        if (!streq(u->strings[2], "endingtext") && !streq(u->strings[2], "conversioncredit")) continue;
        HostObj *o = host_obj(id);
        text_glyph((unsigned char)u->strings[1][0], (float)u->x, (float)u->y, sprites_colour(o->c1, o->c2));
    }
    if (rolling && !menu_credits) roll_draw(TOP_W * 0.5f, TOP_H);
}
