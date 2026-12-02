#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <ctype.h>
#include "baba.h"

/* Added to the credits as requested; shown at the end of phase 4 */
static const char *CONVERSION_CREDIT = "Conversion (Lua-C): DrIce";

/* ======================= credit tiles ======================= */
typedef struct { const char *name; int dir, c1, c2; } CreditTile;

static const CreditTile CREDITS_MAIN[] = {          /* phase 4 */
    {"baba", 0, 4, 1}, {"is", 1, 0, 3}, {"you", 2, 4, 1}, {"made", 10, 1, 3}, {"by", 3, 1, 3},
    {"arvi", 4, 0, 3}, {"teikari", 5, 0, 3}, {"port", 6, 1, 3}, {"mp2_logo", 7, 4, 1},
    {"mp2", 8, 0, 3}, {"games", 9, 0, 3}, {"with", 11, 1, 3}, {"mmf2", 12, 5, 3},
    {"click", 13, 5, 3}, {"team", 14, 5, 3}, {"baba_obj", 15, 0, 3},
};
static const CreditTile CREDITS_OBJECTS[] = {       /* phase 5 */
    {"keke", 24, 2, 2}, {"skull", 25, 2, 1}, {"flag", 26, 2, 4}, {"key", 27, 2, 4}, {"rocket", 28, 1, 1},
};
static const CreditTile CREDITS_FINAL[] = {         /* phase 6 */
    {"baba", 21, 0, 3},
};

#define NMAIN (int)(sizeof CREDITS_MAIN / sizeof CREDITS_MAIN[0])
#define NOBJ  (int)(sizeof CREDITS_OBJECTS / sizeof CREDITS_OBJECTS[0])

static int ending_load(const CreditTile *db, int n, const char *name, double x, double y) {
    const CreditTile *data = NULL;
    for (int i = 0; i < n; i++) if (streq(db[i].name, name)) data = &db[i];
    if (!data) { babalog("ending_load: no credit tile %s", name); return 0; }

    int unitid = MF_specialcreate("Ending_credits");
    Unit *unit = MF_getunit(unitid);

    unit->x = -96;
    unit->y = -96;
    unit->values[ONLINE] = 1;
    unit->values[XPOS] = screenw * 0.5 + x * 96;
    unit->values[YPOS] = screenh * 0.5 + y * 96;
    unit->direction = data->dir;
    snprintf(unit->strings[2], USTRLEN, "%s", name);
    MF_setcolour(unitid, data->c1, data->c2);
    return unitid;
}

#define LOAD(name, x, y) ending_load(CREDITS_MAIN, NMAIN, name, x, y)

static void show_conversion_credit(void) {
    char text[STRLEN];
    snprintf(text, sizeof text, "%s", CONVERSION_CREDIT);
    for (char *p = text; *p; p++) *p = (char)tolower((unsigned char)*p);   /* game texts are lowercase */
    writetext(text, 0, screenw * 0.5, screenh * 0.5, "conversioncredit", true, 2, true, NULL, 0);
}

/* sets values[6] on every special object with the given name */
static void set_specials(const char *name, int value) {
    IntList ids = {0};
    MF_findspecial(name, &ids);
    for (int i = 0; i < ids.count; i++) MF_getunit(ids.data[i])->values[6] = value;
    il_free(&ids);
}

static int spawn_flower(const char *kind, double x, double y) {
    int flowerid = MF_specialcreate("Flower_center");
    Unit *flower = MF_getunit(flowerid);
    snprintf(flower->strings[2], USTRLEN, "%s", kind);
    flower->x = x;
    flower->y = y;
    return flowerid;
}

static void center_offsets(double *xoffset, double *yoffset) {
    double tm = spritedata->values[TILEMULT];
    *xoffset = (screenw - roomsizex * tilesize * tm) * 0.5;
    *yoffset = (screenh - roomsizey * tilesize * tm) * 0.5;
}

/* ======================= ending ======================= */
static const struct { const char *name; int xpos, ypos, c1, c2; const char *level; } OTHERAREAS[] = {
    {"mountain", 10, 3, 1, 4, "232level"}, {"cave", 11, 5, 2, 2, "179level"},
    {"garden", 13, 8, 4, 1, "180level"},   {"ruins", 18, 6, 2, 4, "206level"},
    {"space", 20, 4, 3, 2, "87level"},     {"forest", 21, 6, 5, 2, "169level"},
    {"island", 18, 9, 5, 3, "207level"},   {"lake", 16, 10, 1, 4, "177level"},
    {"fall", 21, 13, 2, 3, "16level"},     {"abstract", 24, 10, 0, 2, "182level"},
};

void ending(int enddataid) {
    Unit *enddata = MF_getunit(enddataid);
    double tm = spritedata->values[TILEMULT];

    enddata->values[ENDTIMER] += 1;
    int phase = VI(enddata, ENDPHASE);
    int timer = VI(enddata, ENDTIMER);
    int ender = VI(enddata, 4);
    int ended = VI(enddata, 3);

    if (phase == 1) {
        /* Lua had an `if (timer == 1) and (1 == 0)` block here: dead code, omitted */

        if (timer == 2) {
            Unit *unit = MF_getunit(ended);
            int c1, c2;
            getcolour(ended, NULL, &c1, &c2);
            MF_particles("smoke", unit->values[XPOS], unit->values[YPOS], 20, c1, c2, 1, 1);

            unit->visible = false;
            generaldata2->values[ENDINGGOING] = 1;

            /* disable TEXT IS PUSH; featureindex["push"] holds the same rule objects */
            for (int i = 0; i < features.count; i++) {
                Rule *r = features.items[i];
                if (streq(r->base.target, "text") && streq(r->base.verb, "is") && streq(r->base.effect, "push")) {
                    cl_free(&r->conds);
                    cl_push(&r->conds, "never", NULL);
                }
            }
            RuleList *ti = sm_get(&featureindex, "text");
            if (ti) ti->count = 0;   /* featureindex["text"] = {} */
        }

        if (timer == 13) MF_playsound_musicvolume("ending_reverse_baba_loop_start", 4);

        if (timer == 52) {
            Unit *unit = MF_getunit(ended);
            int fid = spawn_flower("you",
                                   tilesize * unit->values[XPOS] * tm + tilesize * 1.0 * tm,
                                   tilesize * unit->values[YPOS] * tm + tilesize * 0.5 * tm);
            Unit *flower = MF_getunit(fid);
            flower->values[10] = 1;
            flower->values[8] = 15;
        }

        if (timer > 0)
            for (int i = 0; i < units.count; i++) {
                Unit *u = units.items[i];
                if (!streq(u->strings[UNITTYPE], "text")) continue;
                u->x += rnd(-1, 1);
                u->y += rnd(-1, 1);
                u->values[POSITIONING] = 0;
            }

        if (timer == 220) {
            IntList textconverts = {0};
            for (int i = 0; i < units.count; i++)
                if (streq(units.items[i]->strings[UNITTYPE], "text")) il_push(&textconverts, units.items[i]->fixed);

            for (int i = 0; i < textconverts.count; i++) {
                int id = VI(MF_getunit(textconverts.data[i]), ID);
                doconvert_unit(textconverts.data[i], "blossom", id, id);
                updatecode = 0;
            }
            il_free(&textconverts);
        }

        if (timer > 220) {
            Unit *eunit = MF_getunit(ender);
            Unit *edunit = MF_getunit(ended);
            IntList changethese = {0}, deletethese = {0};
            int blossoms = 0;

            for (int i = 0; i < units.count; i++) {
                Unit *u = units.items[i];
                if (!streq(u->strings[UNITNAME], "blossom")) continue;

                if (VI(u, FLOAT) == 3) {
                    if (u->values[XPOS] == eunit->values[XPOS] && u->values[YPOS] == eunit->values[YPOS])
                        il_push(&changethese, u->fixed);
                } else if (VI(u, FLOAT) == 0 && timer > 230) {
                    u->values[XPOS] += (edunit->values[XPOS] - u->values[XPOS]) * 0.2;
                    u->values[YPOS] += (edunit->values[YPOS] - u->values[YPOS]) * 0.2;
                    u->values[POSITIONING] = 0;

                    double dist = fabs(edunit->values[XPOS] - u->values[XPOS]) + fabs(edunit->values[YPOS] - u->values[YPOS]);
                    if (dist < 0.5) il_push(&deletethese, u->fixed);
                }
                blossoms++;
            }

            if (changethese.count > 0) {
                char snd[STRLEN];
                snprintf(snd, sizeof snd, "intro_flower_%d", rnd(1, 7));
                MF_playsound(snd);
            }

            for (int i = 0; i < deletethese.count; i++) {
                Unit *u = MF_getunit(deletethese.data[i]);
                MF_particles("bling", u->values[XPOS], u->values[YPOS], 10, 0, 3, 1, 1);
                delete_unit(u->fixed, 0, 0, false);
                updatecode = 0;
            }

            for (int i = 0; i < changethese.count; i++) {
                Unit *u = MF_getunit(changethese.data[i]);
                MF_particles("bling", u->values[XPOS], u->values[YPOS], 10, 0, 3, 1, 1);
                u->values[FLOAT] = 0;
            }

            il_free(&changethese);
            il_free(&deletethese);

            if (blossoms == 0) {
                generaldata->values[ONLYARROWS] = 1;
                enddata->values[ENDPHASE] = 2;
                enddata->values[ENDTIMER] = 0;
            }
        }
    }

    if (phase == 2) {
        if (timer == 30) set_specials("you", 3);

        if (timer == 250) {
            set_specials("you", 1);
            MF_playsound_musicvolume("ending_reverse_baba_loop_end", 4);
        }

        if (timer == 430) {
            generaldata->values[TRANSITIONREASON] = 0;
            dotransition();
        } else if (timer > 430 && VI(generaldata, TRANSITIONED) == 1) {
            clearunits();
            MF_loop("clear", 1);
            generaldata->values[MODE] = 3;

            enddata->values[ENDPHASE] = 3;
            enddata->values[ENDTIMER] = 0;
            generaldata->values[ONLYARROWS] = 0;
            generaldata->values[IGNORE] = 1;
            generaldata->values[TRANSITIONED] = 0;
            generaldata->values[TRANSITIONREASON] = 0;

            double xoffset, yoffset;
            center_offsets(&xoffset, &yoffset);
            MF_setroomoffset(xoffset, yoffset);
            MF_loadbackimage("island,island_decor");
            levelborder(false, 0, 0);

            int fid = spawn_flower("endingflower", tilesize * 16 * tm, tilesize * 14 * tm);
            Unit *flower = MF_getunit(fid);
            flower->values[10] = 1;
            flower->values[8] = 2;
            flower->values[6] = 1;

            char group[USTRLEN];
            snprintf(group, sizeof group, "%s_complete", generaldata->strings[WORLD]);

            for (size_t i = 0; i < sizeof OTHERAREAS / sizeof OTHERAREAS[0]; i++) {
                if (atoi(MF_read("save", group, OTHERAREAS[i].level)) != 1) continue;

                int oid = spawn_flower("otherarea",
                                       Xoffset + (OTHERAREAS[i].xpos * tilesize + tilesize * 0.5) * tm,
                                       Yoffset + (OTHERAREAS[i].ypos * tilesize + tilesize * 0.5) * tm);
                Unit *of = MF_getunit(oid);
                snprintf(of->strings[1], USTRLEN, "%d,%d", OTHERAREAS[i].c1, OTHERAREAS[i].c2);
                of->values[10] = 2;
                of->values[8] = 1;
                of->values[6] = 1;
            }
        }
    }

    if (phase == 3) {
        if (timer == 30) MF_playsound("dididi");

        if (timer == 700) {
            double mx = screenw * 0.5, my = screenh * 0.5;
            int letid1 = MF_effectcreate("Ending_theend");
            int letid2 = MF_effectcreate("Ending_theend");
            Unit *let1 = MF_getunit(letid1), *let2 = MF_getunit(letid2);

            let1->x = mx; let1->y = my + 4 - tilesize * 0.5; let1->layer = 2;
            MF_setcolour(letid1, 1, 2);
            let2->x = mx; let2->y = my - tilesize * 0.5; let2->layer = 2;
        } else if (timer == 750) {
            int letid3 = MF_effectcreate("Ending_theend_back");
            Unit *let3 = MF_getunit(letid3);
            let3->x = screenw * 0.5;
            let3->y = screenh * 0.5 + 8 - tilesize * 0.5;
            let3->layer = 2;
            MF_playsound("themetune");
        } else if (timer == 1150) {
            dotransition();
        } else if (timer > 1150 && VI(generaldata, TRANSITIONED) == 1) {
            clearunits();
            MF_loop("clear", 1);
            generaldata->values[MODE] = 3;
            enddata->values[ENDPHASE] = 4;
            enddata->values[ENDTIMER] = -100;
            MF_playmusic("ending", 0, 1, 1);
            MF_channelvolume(1, 0);
            MF_channelvolume(2, 0);
        }
    }

    if (phase == 4) {
        int t = 80;
        if (timer == t)           LOAD("baba", -1, 0);
        else if (timer == t + 40) LOAD("is", 0, 0);
        else if (timer == t + 70) LOAD("you", 1, 0);

        if (timer == 190) LOAD("baba_obj", -2.5, 2);

        t = 310;
        if (timer == t)           MF_hack_removecredit("baba");
        else if (timer == t + 20) MF_hack_removecredit("is");
        else if (timer == t + 40) MF_hack_removecredit("you");

        t = 290;
        if (timer == t + 55)       LOAD("made", -1.5, 0);
        else if (timer == t + 85)  LOAD("by", -0.5, 0);
        else if (timer == t + 136) LOAD("arvi", 0.5, 0);
        else if (timer == t + 175) LOAD("teikari", 1.5, 0);

        t = 490;
        if (timer == t)           MF_hack_movecredit("baba_obj", "1", "0", 22);
        else if (timer == t + 10) MF_hack_movecredit("baba_obj", "1", "0", 19);
        else if (timer == t + 20) MF_hack_movecredit("baba_obj", "1", "0", 22);
        else if (timer == t + 40) MF_hack_movecredit("baba_obj", "0", "-1", 16);
        else if (timer == t + 50) {
            MF_hack_movecredit("baba_obj", "0", "-1", 16);
            MF_hack_movecredit("arvi", "0", "-1", -1);

            IntList stuff = {0};
            MF_findspecial("arvi", &stuff);
            MF_findspecial("teikari", &stuff);
            for (int i = 0; i < stuff.count; i++) MF_setcolour(stuff.data[i], 0, 1);
            il_free(&stuff);
        }

        t = 605;
        if (timer == t)            MF_hack_removecredit("made");
        else if (timer == t + 10)  LOAD("port", -2, 0);
        else if (timer == t + 20) { MF_hack_movecredit("by", "-0.5", "0", -1); MF_hack_movecredit("baba_obj", "-0.5", "0", 23); }
        else if (timer == t + 40) { MF_hack_movecredit("baba_obj", "0", "-1", 16); MF_hack_removecredit("arvi"); }
        else if (timer == t + 60) { MF_hack_movecredit("baba_obj", "-1", "0", 23); MF_hack_removecredit("teikari"); }
        else if (timer == t + 68)  LOAD("mp2_logo", 0, 0);
        else if (timer == t + 90)  LOAD("mp2", 1, 0);
        else if (timer == t + 120) LOAD("games", 2, 0);

        t = 816;
        if (timer == t) {
            MF_hack_removecredit("port");
            MF_hack_movecredit("baba_obj", "0", "1", 18);
            MF_hack_movecredit("by", "0", "1", -1);
        }
        else if (timer == t + 10)  LOAD("made", -1, -1);
        else if (timer == t + 24) { MF_hack_removecredit("mp2_logo"); LOAD("with", 0, -1); }
        else if (timer == t + 38) { LOAD("mmf2", 1.2, -1); MF_hack_removecredit("mp2"); }
        else if (timer == t + 60)  MF_hack_removecredit("games");
        else if (timer == t + 65)  LOAD("click", 0.2, 1);
        else if (timer == t + 110) LOAD("team", 1.2, 1);

        t = 836;
        if (timer == t)           MF_hack_movecredit("baba_obj", "-1", "0", 23);
        else if (timer == t + 10) MF_hack_movecredit("baba_obj", "-1", "0", 17);
        else if (timer == t + 20) MF_hack_movecredit("baba_obj", "-1", "0", 20);
        else if (timer == t + 30) MF_hack_movecredit("baba_obj", "-1", "0", 17);
        else if (timer == t + 40) MF_hack_movecredit("baba_obj", "-1", "0", 23);
        else if (timer == t + 70) MF_hack_removecredit("baba_obj");

        t = 1040;
        if (timer == t)           MF_hack_removecredit("made");
        else if (timer == t + 10) MF_hack_removecredit("with");
        else if (timer == t + 20) MF_hack_removecredit("mmf2");
        else if (timer == t + 30) MF_hack_removecredit("by");
        else if (timer == t + 40) MF_hack_removecredit("click");
        else if (timer == t + 50) MF_hack_removecredit("team");

        /* ADDED: conversion credit line. In the original, phase 5 started at timer 1100. */
        if (timer == 1100) show_conversion_credit();
        if (timer == 1190) MF_letterclear("conversioncredit", -1);

        if (timer == 1220) {
            generaldata->values[MODE] = 2;
            enddata->values[ENDPHASE] = 5;
            enddata->values[ENDTIMER] = 0;
            enddata->values[ENDCREDITS] = 1;
        }
    } else if (phase == 5) {
        if (timer == 100) {
            ending_load(CREDITS_OBJECTS, NOBJ, "keke", -3.5, 13.5);
            ending_load(CREDITS_OBJECTS, NOBJ, "skull", 3.5, 19.8);
            ending_load(CREDITS_OBJECTS, NOBJ, "flag", -3.5, 25.5);
            ending_load(CREDITS_OBJECTS, NOBJ, "key", 3.5, 34);
            ending_load(CREDITS_OBJECTS, NOBJ, "rocket", -3.5, 52.1);
        }
    } else if (phase == 6) {
        if (timer == 2) {
            ending_load(CREDITS_FINAL, 1, "baba", 0, 0.3);
        } else if (timer == 60) {
            char text[USTRLEN];
            langtext("ending", text, sizeof text);
            /* 3DS: normal letters (credits 0) instead of the 24 px ones (credits 2): 22 letters x 24
               px do not fit the 400 px screen; drawn by sequences3ds.c ("endingtext") */
            writetext(text, 0, screenw * 0.5, screenh * 0.5 - 96 * 0.9, "endingtext", true, 2, true, NULL, 0);
        }
    }
}

/* ======================= all is done ======================= */
void allisdone(int enddataid) {
    Unit *enddata = MF_getunit(enddataid);
    enddata->values[ENDTIMER] += 1;
    int phase = VI(enddata, ALLISDONE);
    int timer = VI(enddata, ENDTIMER);

    if (phase == 1) {
        if (timer == 350) {
            generaldata->values[IGNORE] = 1;
            enddata->values[ALLISDONE] = 2;
            enddata->values[ENDTIMER] = 0;

            double xoffset, yoffset;
            center_offsets(&xoffset, &yoffset);
            MF_setroomoffset(xoffset, yoffset + 1024);
            MF_loadbackimage("island_full");
            MF_movebackimage(0 - 24, 0 - 24 - 480);
        }
    } else if (phase == 2) {
        double xoffset, yoffset;
        center_offsets(&xoffset, &yoffset);
        yoffset -= 480;

        if (timer < 120) MF_scrollroom(0, (yoffset - 56 - Yoffset) * 0.03);
        else if (timer == 120) MF_setroomoffset(xoffset, yoffset);

        if (timer == 10) MF_playsound("whoooooosh");

        if (timer == 200) {
            MF_playsound("burn3_short");
            particles("smoke", 16, 3 + 20, 10, 0, 3, 2, 1);
        }

        if (timer > 220 && timer < 420) particles("smoke", 16, 3 + 20, 2, 0, 4, 2, 1);

        if (timer == 400) {
            MF_playsound("ending_rumble_quiet");
            int blobid = MF_effectcreate("Ending_done_blob");
            Unit *blob = MF_getunit(blobid);
            blob->x = 372 + Xoffset + 24;
            blob->y = 62 + Yoffset + 24 + 480;
            blob->scaleX = 0.01;
            blob->scaleY = 0.01;
            blob->values[EFFECT] = 1;
            MF_setcolour(blobid, 0, 4);
            /* the actual effect is implemented in MMF2 */
        }

        if (timer == 1140) {
            MF_loop("clear", 1);
            enddata->values[ALLISDONE] = 3;
            enddata->values[ENDTIMER] = 0;
            enddata->values[ENDCREDITS] = 1;
            MF_setroomoffset(0, 0);

            static const struct { const char *sprite; int frame, root; } sprites[] = {
                {"baba_0", 0, 0}, {"keke_16", 1, 0}, {"wall_0", 2, 0}, {"flag_0", 3, 0},
                {"skull_24", 4, 0}, {"jelly_0", 5, 1}, {"cog_0", 6, 1}, {"leaf_0", 7, 1},
                {"statue_24", 8, 0}, {"tree_0", 9, 0}, {"rocket_8", 10, 1}, {"text_baba_0", 11, 0},
                {"text_is_0", 12, 0}, {"text_you_0", 13, 0}, {"fruit_0", 14, 0}, {"fire_0", 15, 1},
                {"bird_16", 16, 1},
            };
            int customid = MF_specialcreate("customsprite");
            for (size_t i = 0; i < sizeof sprites / sizeof sprites[0]; i++)
                MF_loadsprite(customid, sprites[i].sprite, sprites[i].frame, sprites[i].root != 0);
            MF_cleanspecialremove(customid);
        }
    } else if (phase == 3) {
        if (timer == 350) {
            generaldata->values[MODE] = 2;
            changemenu("endcredits");
        }
    }
}

/* ======================= intro ======================= */
typedef struct {
    const char *name;
    int start, wait_until_open, wait_until_reveal;
    const char *what_to_reveal;
    bool position;
    const char *shake_name; int shake_from, shake_to;
    int wait_until_position;
    const char *what_to_position;
    int disregard_after;
    bool particles;
    const char *appear_sound, *open_sound, *disappear_sound;   /* NULL = nil */
} IntroFlower;

static const IntroFlower FLOWERS[] = {
    { "baba", 160, 70, 130, "text_baba", true, "baba", 130, 200, 70, "baba", 205, true,
      "intro_reveal_1f", NULL, "intro_disappear_1" },
    { "wall", 530, 70, 130, "text_wall", true, "wall", 130, 200, 70, "wall", 205, true,
      "intro_reveal_2f", NULL, "intro_disappear_2" },
    { "rock", 900, 70, 130, "text_rock", true, "rock", 130, 200, 70, "rock", 205, true,
      "intro_reveal_3f", NULL, "intro_disappear_3" },
    { "flag", 1220, 70, 130, "text_flag", true, "flag", 130, 200, 70, "flag", 205, true,
      "intro_reveal_4f", NULL, "intro_disappear_4" },
};

/* final colour and layer for a unit that lands in place */
static void settle_unit(Unit *unit) {
    unit->values[FLOAT] = 0;
    unit->values[POSITIONING] = -10;

    const char *unitref = sm_get(&unitreference, unit->strings[UNITNAME]);
    TileData *thisdata = sm_get(&tileslist, unitref);
    ChangeData *changedata = sm_get(&changes, unitref);
    if (!thisdata) return;

    int c1 = thisdata->colour.c1, c2 = thisdata->colour.c2;
    /* Lua indexed the "c1,c2" string as a table (giving nil); here it is parsed */
    if (changedata && changedata->colour[0]) {
        const char *comma = strrchr(changedata->colour, ',');
        if (comma) { c1 = atoi(changedata->colour); c2 = atoi(comma + 1); }
    }
    MF_setcolour(unit->fixed, c1, c2);
    unit->values[ZLAYER] = thisdata->layer;
}

static void shake_units(const char *name, bool doparticles, int every, int timer) {
    for (int i = 0; i < units.count; i++) {
        Unit *u = units.items[i];
        if (!streq(u->strings[UNITNAME], name)) continue;
        u->x += rnd(-2, 2);
        u->y += rnd(-2, 2);
        /* 3DS: the Lua turned the screen position back into tiles with (u->x - Xoffset) /
           tilesize, which ignores TILEMULT (a 3DS tile is ~12 px, not 16) and counts the tile
           centre twice: the sparkles drifted away from the tiles. The unit's tile is used. */
        if (doparticles && timer % every == 0)
            particles("bling", u->values[XPOS], u->values[YPOS], 1, 1, 1, 0, 1);
    }
}

void dointro(int introdataid) {
    Unit *introdata = MF_getunit(introdataid);

    int timer = VI(introdata, INTROTIMER) + 1;
    int phase = VI(introdata, INTROPHASE);
    introdata->values[INTROTIMER] = timer;

    if (phase == 2) {
        for (size_t f = 0; f < sizeof FLOWERS / sizeof FLOWERS[0]; f++) {
            const IntroFlower *b = &FLOWERS[f];
            int open = b->start + b->wait_until_open;
            int reveal = open + b->wait_until_reveal;

            if (!(b->start <= timer && reveal + b->disregard_after >= timer)) continue;

            if (timer == b->start) {
                for (int i = 0; i < units.count; i++)
                    if (streq(units.items[i]->strings[UNITNAME], b->what_to_reveal))
                        spawn_flower(b->name, units.items[i]->x, units.items[i]->y);
                if (b->appear_sound) MF_playsound(b->appear_sound);
            } else if (timer == open) {
                set_specials(b->name, 1);
                if (b->open_sound) MF_playsound(b->open_sound);
            } else if (timer == reveal) {
                set_specials(b->name, 2);
                for (int i = 0; i < units.count; i++)
                    if (streq(units.items[i]->strings[UNITNAME], b->what_to_reveal)) units.items[i]->visible = true;
                if (b->disappear_sound) MF_playsound(b->disappear_sound);
            } else if (timer == reveal + b->wait_until_position && b->position) {
                for (int i = 0; i < units.count; i++)
                    if (streq(units.items[i]->strings[UNITNAME], b->what_to_position)) settle_unit(units.items[i]);

                if (streq(b->what_to_position, "flag")) {
                    introdata->values[INTROPHASE] = 3;
                    introdata->values[INTROTIMER] = 0;
                }
                MF_playsound_full("whoooooosh_loud", 0, 0, 44000 + rnd(-9000, 9000));
            }

            if (b->shake_name && timer > open + b->shake_from && timer < open + b->shake_to)
                shake_units(b->shake_name, b->particles, 3, timer);
        }
    } else if (phase == 3) {
        int curris = timer / 20 - 7;
        if (curris > 7) curris -= 3;
        else if (curris >= 5 && curris <= 7) curris = -1;

        IntList allis = {0};
        for (int i = 0; i < units.count; i++) {
            const char *n = units.items[i]->strings[UNITNAME];
            if (streq(n, "text_is") || streq(n, "text_stop") || streq(n, "text_push") || streq(n, "text_win"))
                il_push(&allis, units.items[i]->fixed);
        }

        if (curris > 0 && curris < 8 && timer % 20 == 0 && curris <= allis.count) {
            Unit *unit = MF_getunit(allis.data[curris - 1]);
            int fid = spawn_flower("is", unit->x, unit->y);
            MF_getunit(fid)->values[10] = 2;

            char snd[STRLEN];
            snprintf(snd, sizeof snd, "intro_flower_%d", curris);
            MF_playsound(snd);

            if (curris == 7) {
                introdata->values[INTROPHASE] = 4;
                introdata->values[INTROTIMER] = 0;
            }
        }
        il_free(&allis);
    } else if (phase == 4) {
        int curris = timer / 20 - 1;
        IntList allis = {0};
        MF_findspecial("is", &allis);

        if (curris > 0 && curris < 8 && timer % 20 == 0 && curris <= allis.count) {
            MF_getunit(allis.data[curris - 1])->values[6] = 1;
            if (curris == 7) {
                introdata->values[INTROPHASE] = 5;
                introdata->values[INTROTIMER] = 0;
            }
        }
        il_free(&allis);
    } else if (phase == 5) {
        if (timer == 100) {
            set_specials("is", 2);
            for (int i = 0; i < units.count; i++) {
                const char *n = units.items[i]->strings[UNITNAME];
                if (streq(n, "text_is") || streq(n, "text_win") || streq(n, "text_stop") || streq(n, "text_push"))
                    units.items[i]->visible = true;
            }
            MF_playsound("intro_disappear_1");
            introdata->values[INTROPHASE] = 6;
            introdata->values[INTROTIMER] = 0;
        }
    } else if (phase == 6) {
        if (timer == 80) MF_playsound("intro_reverse_baba");

        if (timer == 110) {
            for (int i = 0; i < units.count; i++)
                if (streq(units.items[i]->strings[UNITNAME], "text_you")) {
                    int fid = spawn_flower("you", units.items[i]->x, units.items[i]->y);
                    Unit *flower = MF_getunit(fid);
                    flower->values[10] = 1;
                    flower->values[8] = 3;
                }
        } else if (timer == 280) {
            set_specials("you", 1);
        }

        if (timer > 380) shake_units("tile", true, 5, timer);

        if (timer == 620) {
            set_specials("you", 2);

            for (int i = 0; i < units.count; i++)
                if (streq(units.items[i]->strings[UNITNAME], "tile")) settle_unit(units.items[i]);

            for (int i = 0; i < units.count; i++) {
                Unit *u = units.items[i];
                if (streq(u->strings[UNITNAME], "text_you")) u->visible = true;
                u->values[VAL_A] = 0;
                u->values[VISUALDIR] = 0;
            }

            introdata->values[INTROPHASE] = 7;
            introdata->values[INTROTIMER] = 0;
            generaldata->values[IGNORE] = 0;

            MF_setfile("save", "ba.ba");
            MF_store("save", "baba", "firsttime", "1");

            char savefile[STRLEN];
            snprintf(savefile, sizeof savefile, "%dba.ba", VI(generaldata2, SAVESLOT));
            MF_setfile("save", savefile);

            MF_store("save", "baba", "intro", "1");
            MF_store("save", "baba", "firsttime", "1");
            MF_store("save", "baba", "0level_intro", "1");

            introdata->values[VERYFIRSTTIME] = 0;
        }
    } else if (phase == 7) {
        if (timer == 141) {
            introdata->values[INTROPHASE] = 0;
            introdata->values[INTROTIMER] = 0;
        }
    }
}