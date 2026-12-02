#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform3ds.h"

/* Level transition. In the original the MMF closed the screen with dark blobs (objects
   Transition_blob / Transition_bigblob), changed level while it was covered and opened it again.
   The layout is the one of dotransition() (effects.c): 36 small blobs on a ring at 1.5x the
   half screen, 12 big ones at 1.8x plus 4 in the corners, all moving towards the centre, with a
   random speed difference for the small ones; colour (1,0) of the palette. Images from
   Assets.dat (UI/transition_blob.spr 128 px, transition_bigblob.spr 320 px, big ones x1.15).
   Timing and easing are a reconstruction. Drawn on the top screen (the level). */

enum { T_IDLE, T_CLOSE, T_HOLD, T_OPEN };

#define NBLOBS (36 + 12 + 4)
#define T_TICKS 24                       /* ticks to close, and to open */
#define PC_SCALE 0.5f                    /* PC-size images on the 400x240 screen */

typedef struct { float sx, sy, speed; bool big; } Blob;

static Blob blobs[NBLOBS];
static int state = T_IDLE, tick;
static char pending[USTRLEN];
static bool has_pending;

static void setup_blobs(void) {
    float sw = TOP_W * 0.5f, sh = TOP_H * 0.5f;
    int n = 0;
    for (int i = 0; i < 36; i++) {
        float a = i * 10.0f * (float)M_PI / 180.0f;
        blobs[n++] = (Blob){ sw + cosf(a) * sw * 1.5f, sh - sinf(a) * sh * 1.5f, 1.0f + rnd(-9, 7) * 0.02f, false };
    }
    for (int i = 1; i <= 12; i++) {
        float a = i * 30.0f * (float)M_PI / 180.0f;
        blobs[n++] = (Blob){ sw + cosf(a) * sw * 1.8f, sh - sinf(a) * sh * 1.8f, 1.0f, true };
    }
    static const int loc[4][2] = { {-1, -1}, {1, -1}, {1, 1}, {-1, 1} };
    for (int i = 0; i < 4; i++)
        blobs[n++] = (Blob){ sw + loc[i][0] * sw * 1.8f, sh + loc[i][1] * sh * 1.8f, 1.0f, true };
}

static void start(const char *level) {
    has_pending = level != NULL;
    if (level) snprintf(pending, sizeof pending, "%s", level);
    setup_blobs();
    state = T_CLOSE;
    tick = 0;
}

/* change level behind the blobs; without the blob images (tools/extract_images.py not run)
   the level changes at once, as before */
void transition_level(const char *level) {
    if (!sprite_ui("transition_blob")) { level_load(level); return; }
    start(level);
}

bool transition_active(void) { return state != T_IDLE; }

/* MF_loop(): the Lua only uses "transition" (map clear: waits for TRANSITIONED = 1, then
   reloads the map itself) and "clear"/"new", which objects_clear_level() and level_load()
   already cover. */
void MF_loop(const char *name, int count) {
    (void)count;
    if (streq(name, "transition") && state == T_IDLE) {
        if (!sprite_ui("transition_blob")) { generaldata->values[TRANSITIONED] = 1; return; }
        start(NULL);
    } else if (streq(name, "clear")) {
        /* the Lua calls it after clearunits(): removes what is not a unit (ending objects,
           flowers, level particles, effects, background) */
        static const char *cls[] = { "Flower_center", "Ending_credits", "Ending_theend",
                                     "Ending_theend_back", "Ending_done_blob", "Level_particle",
                                     "customsprite", "ControlIcon", "Ingame_blocked" };
        for (int id = host_first(); id; id = host_next(id)) {
            Unit *u = MF_getunit(id);
            for (size_t i = 0; i < sizeof cls / sizeof cls[0]; i++)
                if (streq(u->className, cls[i])) MF_cleanremove(id);
        }
        particles_clear();
        MF_loadbackimage("");
    }
}

void transition_update(void) {
    if (state == T_IDLE) return;
    if (++tick < T_TICKS) return;
    if (state == T_CLOSE) {                      /* covered: change level, then open */
        generaldata->values[TRANSITIONED] = 1;
        if (has_pending) {
            has_pending = false;
            level_load(pending);
            state = T_OPEN;
        } else state = T_HOLD;                    /* MF_loop: wait for the Lua (below) */
        tick = 0;
    } else if (state == T_HOLD) {
        /* the Lua (ending, map clear) resets TRANSITIONED once it has changed the scene */
        tick = T_TICKS;
        if (VI(generaldata, TRANSITIONED) == 0) { state = T_OPEN; tick = 0; }
    } else {
        state = T_IDLE;
    }
}

static float ease(float t) { return t * t * (3 - 2 * t); }

void transition_draw(void) {
    if (state == T_IDLE) return;
    float t = (float)tick / T_TICKS;
    float cover = state == T_HOLD ? 1 : ease(state == T_CLOSE ? t : 1 - t);   /* 0 open, 1 covered */
    float cx = TOP_W * 0.5f, cy = TOP_H * 0.5f;
    u32 col = sprites_colour(1, 0);
    const C2D_Image *small = sprite_ui("transition_blob"), *big = sprite_ui("transition_bigblob");
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, col, 1.0f);

    for (int i = 0; i < NBLOBS; i++) {
        Blob *b = &blobs[i];
        /* at full cover the blobs are at 35% of their starting distance: together they cover
           the whole screen without piling up in the centre */
        float k = 1.0f - 0.65f * fminf(1.0f, cover * b->speed);
        float x = cx + (b->sx - cx) * k, y = cy + (b->sy - cy) * k;
        const C2D_Image *img = b->big ? big : small;
        if (!img) continue;
        float sc = PC_SCALE * (b->big ? 1.15f : 1.0f);
        float w = img->subtex->width * sc, h = img->subtex->height * sc;
        C2D_DrawImageAt(*img, x - w / 2, y - h / 2, 0.95f, &tint, sc, sc);
    }
    if (cover >= 0.999f) C2D_DrawRectSolid(0, 0, 0.96f, TOP_W, TOP_H, col);   /* no gaps while loading */
}
