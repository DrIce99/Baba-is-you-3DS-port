#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform3ds.h"

/* Particles. The Lua scripts only ask for them (MF_particles(name, x, y, count, c1, c2, ...),
   x/y in tiles); in the original they were MMF objects "effect_<name>".

   Look: the original animations, extracted from Assets.dat by tools/extract_images.py
   (UI/effect_<name>_<anim>_<frame>.spr). Frame lists and speeds were read from the object
   constructors in the executable: speed is the MMF percentage of a frame advanced per tick
   (25 = a new frame every 4 ticks). Animation 0 loops while the particle lives and animation 1
   plays once at the end; "alt" effects (smoke, hot) instead pick one of the two at random and
   play it once.

   Motion: it was in MMF events, which are not in the data, so it is reconstructed (outward
   burst, drift up, fall...). Without the image files a dot is drawn instead. */

enum { M_BURST, M_DRIFT, M_RISE, M_FLOAT, M_FALL, M_STILL };

typedef struct {
    const char *name;
    int n0, speed0, n1, speed1;    /* frames and speed of animation 0 and 1 (n1 = 0: none) */
    bool alt;                      /* 0 and 1 are alternative one-shot variants */
    int motion;
    int loop_min, loop_max;        /* ticks animation 0 loops before the end animation */
} EffectDef;

static const EffectDef EFFECTS[] = {
    { "destroy", 4, 25, 0, 0,  false, M_BURST, 0, 0 },
    { "eat",     5, 25, 0, 0,  false, M_BURST, 0, 0 },
    { "bling",   6, 20, 0, 0,  false, M_DRIFT, 0, 0 },
    { "smoke",   8, 20, 8, 16, true,  M_RISE,  0, 0 },
    { "hot",     5, 20, 5, 20, true,  M_RISE,  0, 0 },
    { "glow",    3, 12, 2, 20, false, M_DRIFT, 20, 50 },
    { "win",     3, 12, 4, 25, false, M_FLOAT, 20, 50 },
    { "bonus",   4, 20, 3, 25, false, M_FLOAT, 20, 50 },
    { "unlock",  4, 20, 2, 25, false, M_FLOAT, 20, 50 },
    { "wonder",  3, 20, 4, 25, false, M_STILL, 20, 40 },
    { "tear",    3, 12, 5, 20, false, M_FALL,  20, 30 },
    { "sleep",   3, 12, 3, 20, false, M_FLOAT, 40, 60 },
};
#define NEFFECTS (int)(sizeof EFFECTS / sizeof EFFECTS[0])
#define MAXFRAMES 8

typedef struct {
    float x, y, vx, vy, drag, grav;
    short counter, loop;           /* animation counter (0-99), ticks left in the loop phase */
    unsigned char effect, anim, frame;
    u32 col;
} Particle;

#define PMAX 512
static Particle parts[PMAX];
static int nparts;

static float frand(float a, float b) { return a + (b - a) * (float)rand() / (float)RAND_MAX; }

static int effect_of(const char *name) {
    for (int i = 0; i < NEFFECTS; i++) if (streq(EFFECTS[i].name, name)) return i;
    return 5;                      /* unknown: glow */
}

static const C2D_Image *frame_image(int e, int a, int f) {
    static const C2D_Image *cache[16][2][MAXFRAMES];
    static bool tried[16][2][MAXFRAMES];
    if (!tried[e][a][f]) {
        char name[48];
        snprintf(name, sizeof name, "effect_%s_%d_%d", EFFECTS[e].name, a, f);
        cache[e][a][f] = sprite_ui(name);
        tried[e][a][f] = true;
    }
    return cache[e][a][f];
}

static float tile_px(void) { return (float)(BASE_TILE * spritedata->values[TILEMULT]); }

static void spawn(int e, float cx, float cy, float ts, u32 col) {
    if (nparts >= PMAX) return;    /* full: drop it, particles are cosmetic */
    const EffectDef *d = &EFFECTS[e];
    Particle *p = &parts[nparts++];
    memset(p, 0, sizeof *p);
    p->effect = (unsigned char)e;
    p->col = col;
    p->drag = 1.0f;
    p->anim = (d->alt && rand() % 2) ? 1 : 0;
    p->loop = (short)(d->n1 && !d->alt ? rnd(d->loop_min, d->loop_max) : 0);

    float a = frand(0, 6.2832f), h = ts * 0.5f;
    p->x = cx + frand(-h, h);      /* as doparticles(): random point of the tile */
    p->y = cy + frand(-h, h);

    switch (d->motion) {
    case M_BURST: { float s = ts * frand(0.02f, 0.05f); p->vx = cosf(a) * s; p->vy = sinf(a) * s; p->drag = 0.94f; break; }
    case M_DRIFT: p->vx = frand(-1, 1) * ts * 0.008f; p->vy = frand(-1, 1) * ts * 0.008f; break;
    case M_RISE:  p->vx = frand(-1, 1) * ts * 0.004f; p->vy = -ts * frand(0.005f, 0.015f); break;
    case M_FLOAT: { float s = ts * frand(0.005f, 0.015f); p->vx = cosf(a) * s; p->vy = sinf(a) * s - ts * 0.008f; break; }
    case M_FALL:  p->x = cx + frand(-0.25f, 0.25f) * ts; p->y = cy; p->grav = ts * 0.002f; break;
    default: break;
    }
}

/* x, y in tiles (the level grid) */
void MF_particles(const char *name, double x, double y, double count, int c1, int c2, int layer, int zoom) {
    (void)layer; (void)zoom;
    float ts = tile_px();
    float cx = (float)(Xoffset + (x + 0.5) * ts), cy = (float)(Yoffset + (y + 0.5) * ts);
    int e = effect_of(name), n = (int)(count + 0.5);
    u32 col = sprites_colour(c1, c2);
    for (int i = 0; i < n; i++) spawn(e, cx, cy, ts, col);
}

/* single particle (doeffect). The id was only used by the ending's "inwards" effect to steer
   the particle; 0 = no object, which the Lua already handles. */
int MF_particle(const char *name, double x, double y, int c1, int c2, int layer) {
    MF_particles(name, x, y, 1, c1, c2, layer, 1);
    return 0;
}

void particles_clear(void) { nparts = 0; }

/* advances the animation; false when the particle is finished */
static bool particle_animate(Particle *p) {
    const EffectDef *d = &EFFECTS[p->effect];
    bool looping = p->anim == 0 && d->n1 && !d->alt;
    int n = p->anim ? d->n1 : d->n0, speed = p->anim ? d->speed1 : d->speed0;

    if (looping && --p->loop <= 0) { p->anim = 1; p->frame = 0; p->counter = 0; return true; }
    p->counter += (short)speed;
    while (p->counter >= 100) {
        p->counter -= 100;
        if (++p->frame >= n) {
            if (!looping) return false;   /* one-shot or end animation finished */
            p->frame = 0;
        }
    }
    return true;
}

void particles_update(void) {
    for (int i = 0; i < nparts;) {
        Particle *p = &parts[i];
        if (!particle_animate(p)) { parts[i] = parts[--nparts]; continue; }
        p->vx *= p->drag;
        p->vy = p->vy * p->drag + p->grav;
        p->x += p->vx;
        p->y += p->vy;
        i++;
    }
}

void particles_draw(void) {
    float ts = tile_px(), scale = ts / 24.0f;            /* images drawn for 24 px tiles */
    for (int i = 0; i < nparts; i++) {
        Particle *p = &parts[i];
        const C2D_Image *img = frame_image(p->effect, p->anim, p->frame);
        if (img) sprites_draw(img, p->x, p->y, scale, p->col, 0.7f);
        else C2D_DrawCircleSolid(p->x, p->y, 0.7f, ts * 0.08f + 0.5f, p->col);
    }
}

/* ---------------- level particles ----------------
   Objects "Level_particle" created by levelparticles() (effects.c) from particles= of the .ld.
   Images and frames from the executable (UI/levelparticle_<dir>_<frame>.spr, 3 frames at MMF
   speed 12); the object's direction selects the type (0 bubbles, 1 soot/sparks/dust/snow,
   2 clouds, 3 smoke, 5 pollen). The motion was in MMF events: reconstructed from the values
   levelparticles() sets, XVEL/YVEL in pixels per tick for 24 px tiles, scale, DIR = phase of the
   bubbles' sway (0-259) or rotation speed of the smoke; particles wrap around the room. */
static int lp_timer;

void levelparticles_start(void) {
    const char *name = MF_read("level", "general", "particles");
    if (name[0]) levelparticles(name);
}

void levelparticles_update(void) {
    float ts = tile_px(), k = ts / 24.0f, pad = ts;
    float x0 = (float)Xoffset - pad, y0 = (float)Yoffset - pad;
    float w = roomsizex * ts + 2 * pad, h = roomsizey * ts + 2 * pad;
    lp_timer++;
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (!streq(u->className, "Level_particle")) continue;
        u->x += u->values[XVEL] * k;
        u->y += u->values[YVEL] * k;
        if (u->direction == 0) {                         /* bubbles: sideways sway */
            u->values[DIR] = fmod(u->values[DIR] + 1, 260);
            u->x += sin(u->values[DIR] * 2 * M_PI / 260) * 0.4 * k;
        } else if (u->direction == 3) {                  /* smoke: slow spin */
            u->angle += u->values[DIR];
        }
        if (u->x < x0) u->x += w; else if (u->x > x0 + w) u->x -= w;
        if (u->y < y0) u->y += h; else if (u->y > y0 + h) u->y -= h;
    }
}

/* infront: snow (flag INFRONT) is drawn above the objects, the others below */
void levelparticles_draw(bool infront) {
    float ts = tile_px();
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (!u->visible || !streq(u->className, "Level_particle") || u->flags[INFRONT] != infront) continue;
        HostObj *o = host_obj(id);
        int frame = (lp_timer * 12 / 100 + id) % 3;   /* own phase per particle */
        char name[32];
        snprintf(name, sizeof name, "levelparticle_%d_%d", u->direction, frame);
        const C2D_Image *img = sprite_ui(name);
        float sc = (float)(u->scaleX > 0 ? u->scaleX : 1) * ts / 24.0f;
        u32 col = sprites_colour(o->c1, o->c2);
        if (!img) { C2D_DrawCircleSolid((float)u->x, (float)u->y, 0.15f, 2 * sc + 0.5f, col); continue; }
        C2D_ImageTint tint;
        C2D_PlainImageTint(&tint, col, 1.0f);
        C2D_DrawImageAtRotated(*img, (float)u->x, (float)u->y, 0.15f, (float)(u->angle * M_PI / 180), &tint, sc, sc);
    }
}

/* continuous effects of WIN, BEST, TELE, HOT, BONUS, WONDER, SAD, SLEEP, END (effects.c):
   every frame, as the MMF event did (counter in generaldata, then effects(counter)); that event
   skipped frames with INEDITOR or IGNORE set, e.g. during the map unlock animation */
void particles_effects(void) {
    static int timer;
    if (VI(generaldata, IGNORE) == 1 || VI(generaldata, INEDITOR) == 1) return;
    effects(++timer);
}
