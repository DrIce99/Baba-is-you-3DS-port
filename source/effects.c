#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "baba.h"

void effects(int timer) {
    doeffect(timer, "win",    "unlock", 1, 2,  20, 2, 4, NULL, 1);
    doeffect(timer, "best",   "unlock", 6, 30, 2,  2, 4, NULL, 1);
    doeffect(timer, "tele",   "glow",   1, 5,  20, 1, 4, NULL, 1);
    doeffect(timer, "hot",    "hot",    1, 80, 10, 0, 1, NULL, 1);
    doeffect(timer, "bonus",  "bonus",  1, 2,  20, 4, 1, NULL, 1);
    doeffect(timer, "wonder", "wonder", 1, 10, 5,  0, 3, NULL, 1);
    doeffect(timer, "sad",    "tear",   1, 2,  20, 3, 2, NULL, 1);
    doeffect(timer, "sleep",  "sleep",  1, 2,  60, 3, 2, NULL, 1);
    doeffect(timer, "end",    "unlock", 1, 1,  10, 1, rnd(2, 4), "inwards", 1);
}

static int spawn(const char *particle, double x, double y, int chance, int c1, int c2, int layer) {
    if (chance > 1) return (rnd(1, chance) == 1) ? MF_particle(particle, x, y, c1, c2, layer) : 0;
    return MF_particle(particle, x, y, c1, c2, layer);
}

void doeffect(int timer, const char *keyword, const char *particle, int count, int chance,
              int timing, int c1, int c2, const char *specialrule, int layer) {
    if (timer % timing != 0) return;

    double zoom = generaldata2->values[ZOOM];
    double tm = spritedata->values[TILEMULT];
    bool inwards = specialrule && streq(specialrule, "inwards");

    MatchList m = {0};
    if (!findfeature(NULL, "is", keyword, &m)) return;

    for (int k = 0; k < m.count; k++) {
        const char *name = m.items[k].name;

        if (!streq(name, "empty") && !streq(name, "all") && !streq(name, "level")) {
            IntList these = {0};
            findall(name, m.items[k].conds, &these);

            for (int a = 0; a < these.count; a++) {
                Unit *unit = MF_getunit(these.data[a]);
                int x = VI(unit, XPOS), y = VI(unit, YPOS);
                if (!unit->visible) continue;

                for (int i = 0; i < count; i++) {
                    int partid = spawn(particle, x, y, chance, c1, c2, layer);
                    if (!inwards || partid == 0) continue;

                    Unit *part = MF_getunit(partid);
                    part->values[ONLINE] = 2;
                    int midx = roomsizex / 2, midy = roomsizey / 2;
                    double mx = x + 0.5 - midx, my = y + 0.5 - midy;
                    double dir = -atan2(my, mx);
                    double dist = sqrt(my * my + mx * mx);
                    double roomrad = generaldata2->values[ROOMROTATION] * M_PI / 180.0;

                    mx = Xoffset + (midx + cos(dir + roomrad) * dist * zoom) * tilesize * tm;
                    my = Yoffset + (midy - sin(dir + roomrad) * dist * zoom) * tilesize * tm;

                    int spread = (int)(tilesize * 1.5 * zoom);
                    part->x = mx + rnd(-spread, spread);
                    part->y = my + rnd(-spread, spread);
                    part->values[XPOS] = part->x;
                    part->values[YPOS] = part->y;

                    dir = M_PI - atan2(part->y - my, part->x - mx);
                    dist = sqrt(pow(part->y - my, 2) + pow(part->x - mx, 2));
                    part->values[XVEL] = cos(dir) * (dist * 0.2);
                    part->values[YVEL] = -sin(dir) * (dist * 0.2);
                }
            }
            il_free(&these);
        } else if (streq(name, "empty") || streq(name, "level")) {
            if (streq(name, "level") && !testcond(m.items[k].conds, 1, 0, 0)) continue;

            for (int i = 1; i <= roomsizex - 2; i++)
                for (int j = 1; j <= roomsizey - 2; j++) {
                    IntList *tile = tile_at(i + j * roomsizex);
                    if (tile && tile->count > 0) continue;

                    for (int f = 0; f < count; f++) {
                        int partid = spawn(particle, i, j, chance, c1, c2, layer);
                        if (!inwards || partid == 0) continue;

                        /* Lua used undefined x/y here (would crash); i/j used instead */
                        Unit *part = MF_getunit(partid);
                        part->values[ONLINE] = 2;
                        double mx = i * tilesize + tilesize * 0.5;
                        double my = j * tilesize + tilesize * 0.5;
                        int spread = (int)(tilesize * 1.5);
                        part->x = Xoffset + mx + rnd(-spread, spread);
                        part->y = Yoffset + my + rnd(-spread, spread);
                        part->values[XPOS] = part->x;
                        part->values[YPOS] = part->y;

                        double dir = M_PI - atan2(part->y - my, part->x - mx);
                        double dist = sqrt(pow(part->y - my, 2) + pow(part->x - mx, 2));
                        part->values[XVEL] = cos(dir) * (dist * 0.2);
                        part->values[YVEL] = -sin(dir) * (dist * 0.2);
                    }
                }
        }
    }
    ml_free(&m);
}

void domaprotation(void) {
    RuleList *lv = sm_get(&featureindex, "level");
    if (!lv) return;

    for (int i = 0; i < lv->count; i++) {
        Rule *r = lv->items[i];
        if (!testcond(&r->conds, 1, 0, 0) || !streq(r->base.target, "level") || !streq(r->base.verb, "is")) continue;

        int rot = -1, dir = 0;
        if (streq(r->base.effect, "down"))       { rot = 0;   dir = 3; }
        else if (streq(r->base.effect, "right")) { rot = 90;  dir = 0; }
        else if (streq(r->base.effect, "up"))    { rot = 180; dir = 1; }
        else if (streq(r->base.effect, "left"))  { rot = 270; dir = 2; }

        if (rot >= 0) {
            undo_maprotation(maprotation, rot, dir);
            maprotation = rot;
            mapdir = dir;
            MF_levelrotation(maprotation);
        }
    }
}

/* ---------------- level particles ---------------- */
typedef struct { const char *name; int amount, animation, c1, c2; } ParticleType;

static const ParticleType PARTICLE_TYPES[] = {
    { "bubbles", 30, 0, 1, 0 },
    { "soot",    30, 1, 0, 1 },
    { "sparks",  40, 1, 2, 3 },
    { "dust",    50, 1, 1, 0 },
    { "snow",    30, 1, 0, 3 },
    { "clouds",  10, 2, 0, 3 },
    { "smoke",   30, 3, 1, 0 },
    { "pollen",  20, 5, 1, 0 },
};

static void particle_extra(const char *name, int unitid) {
    Unit *u = MF_getunit(unitid);

    if (streq(name, "bubbles") || streq(name, "soot") || streq(name, "dust") || streq(name, "sparks")) {
        u->values[YVEL] = rnd(-3, -1);
        double k = streq(name, "sparks") ? -0.23 : (streq(name, "dust") ? -0.33 * 1.1 : -0.33);
        u->scaleX = u->values[YVEL] * k;
        u->scaleY = u->values[YVEL] * k;
        if (streq(name, "sparks")) {
            int coloury = rnd(2, 4);
            MF_setcolour(unitid, 2, coloury);
            snprintf(u->strings[COLOUR], USTRLEN, "2,%d", coloury);
        }
    } else if (streq(name, "snow")) {
        u->values[XVEL] = rnd(-50, -10) * 0.1;
        u->values[YVEL] = fabs(u->values[XVEL]) * (rnd(5, 15) * 0.1);
        u->scaleX = fabs(u->values[XVEL]) * 0.2;
        u->scaleY = fabs(u->values[XVEL]) * 0.2;
        u->flags[INFRONT] = true;
    } else if (streq(name, "clouds")) {
        u->scaleX = 1 + rnd(-30, 30) * 0.01;
        u->scaleY = u->scaleX * 0.9;
        u->values[YVEL] = -u->scaleX;
        u->values[XVEL] = -u->scaleX;
    } else if (streq(name, "smoke")) {
        u->angle = rnd(0, 359);
        u->scaleX = 1 + rnd(-30, 30) * 0.01;
        u->scaleY = u->scaleX;
        u->values[YVEL] = -1;
        u->values[DIR] = rnd(-25, 25) * 0.05;
    } else if (streq(name, "pollen")) {
        u->values[XVEL] = rnd(-20, 20) * 0.1;
        u->values[YVEL] = rnd(40, 80) * 0.05;
        int size = rnd(2, 5);
        u->scaleX = size * 0.2;
        u->scaleY = size * 0.2;
    }
}

void levelparticles(const char *name) {
    const ParticleType *data = NULL;
    for (size_t i = 0; i < sizeof PARTICLE_TYPES / sizeof PARTICLE_TYPES[0]; i++)
        if (streq(PARTICLE_TYPES[i].name, name)) data = &PARTICLE_TYPES[i];

    if (!data) { babalog("No particles with name %s", name); return; }

    double tm = spritedata->values[TILEMULT];
    for (int i = 0; i < data->amount; i++) {
        int unitid = MF_specialcreate("Level_particle");
        Unit *u = MF_getunit(unitid);

        u->values[ONLINE] = 1;
        u->x = Xoffset + rnd(0, (int)(roomsizex * tilesize * tm) - 1);
        u->y = Yoffset + rnd(0, (int)(roomsizey * tilesize * tm) - 1);
        u->layer = 1;
        u->values[XPOS] = u->x;
        u->values[YPOS] = u->y;
        u->direction = data->animation;

        MF_setcolour(unitid, data->c1, data->c2);
        snprintf(u->strings[COLOUR], USTRLEN, "%d,%d", data->c1, data->c2);

        u->values[DIR] = rnd(0, 259);
        snprintf(u->strings[1], USTRLEN, "%s", name);

        particle_extra(name, unitid);
    }
}

/* ---------------- transition ---------------- */
static void make_blob(const char *cls, double bx, double by, double sw, double sh, double steps, double xmul,
                      int jitter_lo, int jitter_hi, double scale) {
    int blobid = MF_specialcreate(cls);
    Unit *blob = MF_getunit(blobid);

    blob->values[ONLINE] = 1;
    blob->values[XPOS] = bx;
    blob->values[YPOS] = by;
    blob->flags[10] = true;
    MF_setcolour(blobid, 1, 0);

    double spd = sqrt(pow(by - sh, 2) + pow(bx - sw, 2)) / steps * 5;
    if (jitter_lo || jitter_hi) spd += rnd(jitter_lo, jitter_hi);

    double dir = -atan2(sh - by, sw - bx);
    blob->values[XVEL] = cos(dir) * spd * xmul;
    blob->values[YVEL] = -sin(dir) * spd;
    blob->layer = 2;
    blob->x = -256;
    blob->y = -256;
    if (scale > 0) { blob->scaleX = scale; blob->scaleY = scale; }
}


/* 3DS: the blob objects created below were moved by the MMF engine, which also set
   TRANSITIONED; transition3ds.c does both, so dotransition() just starts it. The original body
   is kept below for reference (dotransition_mmf). */
void dotransition(void) { MF_loop("transition", 1); }

void dotransition_mmf(void);
void dotransition_mmf(void) {
    double sw = screenw * 0.5, sh = screenh * 0.5;
    bool fast = VI(generaldata, FASTTRANSITION) == 1;

    double mult = 1.5;
    int count = 36;
    double inc = 360.0 / count;
    for (int i = 0; i < count; i++) {
        double a = inc * i * M_PI / 180.0;
        make_blob("Transition_blob", sw + cos(a) * sw * mult, sh - sin(a) * sh * mult,
                  sw, sh, fast ? 22.5 : 50, 1.0, -9, 7, 0);
    }

    count = 12;
    inc = 360.0 / count;
    mult = 1.8;
    for (int i = 1; i <= count; i++) {
        double a = inc * i * M_PI / 180.0;
        make_blob("Transition_bigblob", sw + cos(a) * sw * mult, sh - sin(a) * sh * mult,
                  sw, sh, fast ? 36 : 72, 1.01, 0, 0, 1.15);
    }

    static const int loc[4][2] = { {-1, -1}, {1, -1}, {1, 1}, {-1, 1} };
    for (int i = 0; i < 4; i++)
        make_blob("Transition_bigblob", sw + loc[i][0] * sw * mult, sh + loc[i][1] * sh * mult,
                  sw, sh, fast ? 36 : 72, 1.01, 0, 0, 1.15);
}

void particles(const char *name, double x, double y, double count, int c1, int c2, int layer, int zoom) {
    MF_particles(name, x, y, count, c1, c2, layer > 0 ? layer : 1, zoom);
}

void doparticles(const char *name, double x, double y, int count, int c1, int c2, int layer, int zoom) {
    double ax = 0, ay = 0, mult = 0;
    double tm = spritedata->values[TILEMULT];

    if (zoom == 1) {
        double mtx = roomsizex * 0.5, mty = roomsizey * 0.5;
        double mx = mtx * tilesize * tm, my = mty * tilesize * tm;
        double dx = x - (mtx - 0.5), dy = y - (mty - 0.5);
        double dir = -atan2(dy, dx);
        double dist = sqrt(dy * dy + dx * dx);
        double rr = generaldata2->values[ROOMROTATION] * M_PI / 180.0;
        mult = tilesize * tm * generaldata2->values[ZOOM];
        ax = Xoffset + mx + cos(dir + rr) * dist * mult;
        ay = Yoffset + my - sin(dir + rr) * dist * mult;
    } else if (zoom == 0) {
        ax = Xoffset + x * tilesize + tilesize * 0.5;
        ay = Yoffset + y * tilesize + tilesize * 0.5;
        mult = tilesize;
    }

    char cls[STRLEN + 8];
    snprintf(cls, sizeof cls, "effect_%s", name);
    int half = (int)(mult * 0.5);

    for (int i = 0; i < count; i++) {
        int unitid = MF_effectcreate(cls);
        Unit *u = MF_getunit(unitid);
        u->x = ax + rnd(-half, half);
        u->y = ay + rnd(-half, half);
        MF_setcolour(unitid, c1, c2);
        u->values[XPOS] = -20;
        u->values[YPOS] = -20;
        u->values[XBASE] = ax;
        u->values[YBASE] = ay;
        u->layer = layer;
        if (zoom == 1) {
            u->scaleX = tm * generaldata2->values[ZOOM];
            u->scaleY = tm * generaldata2->values[ZOOM];
        }
    }
}