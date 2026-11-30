#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform3ds.h"

static C3D_RenderTarget *top, *bot;
static C2D_TextBuf tbuf;

#define COL(c1, c2) sprites_colour(c1, c2)

static void text(const char *s, float x, float y, float scale, u32 col, bool center) {
    C2D_Text t;
    C2D_TextParse(&t, tbuf, s);
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor | (center ? C2D_AlignCenter : 0), x, y, 0.5f, scale, scale, col);
}

void render_init(void) {
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    C2D_SetTintMode(C2D_TintMult);   /* white sprites x palette colour, as in the original */
    top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    tbuf = C2D_TextBufNew(8192);
    sprites_init();
}

void render_exit(void) {
    C2D_TextBufDelete(tbuf);
    C2D_Fini();
    C3D_Fini();
}

static int cmp_zlayer(const void *a, const void *b) {
    const Unit *ua = *(Unit *const *)a, *ub = *(Unit *const *)b;
    return VI(ua, ZLAYER) - VI(ub, ZLAYER);
}

static void draw_level_icon(Unit *u, float x, float y, float ts) {
    int st = VI(u, COMPLETED);
    if (st <= 0) return;                                  /* hidden */
    const char *col = st >= 3 ? u->strings[CLEARCOLOUR] : u->strings[COLOUR];
    const char *comma = strchr(col, ',');
    int c1 = comma ? atoi(col) : 1, c2 = comma ? atoi(comma + 1) : 3;

    C2D_DrawRectSolid(x + 1, y + 1, 0.25f, ts - 2, ts - 2, st >= 2 ? COL(c1, c2) : COL(0, 1));
    if (VI(u, VISUALSTYLE) == 0) {
        char num[8];
        snprintf(num, sizeof num, "%d", VI(u, VISUALLEVEL));
        text(num, x + ts * 0.5f, y + ts * 0.15f, ts / 40.0f, COL(0, 4), true);
    }
}

static void draw_level(void) {
    float ts = (float)(BASE_TILE * spritedata->values[TILEMULT]);
    float scale = ts / 24.0f;                             /* Baba sprites are 24x24 */
    int wobble = sprites_wobble_frame();

    /* border / solid map tiles (colours.edge) */
    for (int y = 0; y < roomsizey; y++)
        for (int x = 0; x < roomsizex; x++)
            if (MF_maptile(x, y) != 255)
                C2D_DrawRectSolid(Xoffset + x * ts, Yoffset + y * ts, 0.1f, ts, ts, COL(1, 0));

    /* units sorted by z layer: floor first, text and characters on top */
    Unit **list = malloc((size_t)(units.count > 0 ? units.count : 1) * sizeof *list);
    int n = 0;
    for (int i = 0; i < units.count; i++)
        if (units.items[i]->visible && host_obj(units.items[i]->fixed)) list[n++] = units.items[i];
    qsort(list, (size_t)n, sizeof *list, cmp_zlayer);

    for (int i = 0; i < n; i++) {
        Unit *u = list[i];
        HostObj *o = host_obj(u->fixed);
        float x = Xoffset + u->values[XPOS] * ts, y = Yoffset + u->values[YPOS] * ts;
        float depth = 0.2f + i * 0.0001f;

        if (streq(u->className, "level")) { draw_level_icon(u, x, y, ts); continue; }

        const C2D_Image *img = sprite_for_unit(u, wobble);
        if (img) {
            sprites_draw(img, x + ts * 0.5f, y + ts * 0.5f, scale, COL(o->c1, o->c2), depth);
        } else if (streq(u->strings[UNITTYPE], "text")) {    /* sprite missing: readable fallback */
            text(u->strings[NAME], x + ts * 0.5f, y + ts * 0.2f, ts / 48.0f, COL(o->c1, o->c2), true);
        } else {
            float in = ts * 0.15f;
            C2D_DrawRectSolid(x + in, y + in, depth, ts - 2 * in, ts - 2 * in, COL(o->c1, o->c2));
        }
    }
    free(list);

    /* map cursor */
    IntList cur = {0};
    MF_getmapcursor(&cur);
    for (int i = 0; i < cur.count; i++) {
        Unit *c = MF_getunit(cur.data[i]);
        float cx = Xoffset + c->values[XPOS] * ts, cy = Yoffset + c->values[YPOS] * ts;
        u32 col = COL(4, 2);
        C2D_DrawRectSolid(cx, cy, 0.9f, ts, 2, col);
        C2D_DrawRectSolid(cx, cy + ts - 2, 0.9f, ts, 2, col);
        C2D_DrawRectSolid(cx, cy, 0.9f, 2, ts, col);
        C2D_DrawRectSolid(cx + ts - 2, cy, 0.9f, 2, ts, col);
    }
    il_free(&cur);
}

static void draw_rules_and_touch(void) {
    if (show_rules) {
        float y = 4;
        for (int i = 0; i < visualfeatures.count && y < BOT_H - 52; i++) {
            Rule *r = visualfeatures.items[i];
            char line[STRLEN * 3];
            snprintf(line, sizeof line, "%s %s %s", r->base.target, r->base.verb, r->base.effect);
            text(line, 8, y, 0.5f, COL(0, 3), false);
            y += 14;
        }
    }
    int n;
    const char *const *labels;
    touch_buttons_game(&n, &labels);
    for (int i = 0; i < n; i++) {
        float x = 6 + i * 104;
        C2D_DrawRectSolid(x, BOT_H - 40, 0.5f, 100, 36, COL(3, 2));
        text(labels[i], x + 50, BOT_H - 32, 0.55f, COL(0, 3), true);
    }
}

/* Glyphs that the original game font redraws as icons, mapped to symbols the 3DS
   system font has (UTF-8). */
static const char *ui_glyph(const char *s) {
    switch ((unsigned char)s[0]) {
    case 0xA3: return "";                 /* clock icon (time): the "h:mm" is enough */
    case '@':  return "\xE2\x98\x85";     /* star: prizes */
    case 0xA4: return "\xE2\x97\x86";     /* diamond: cleared maps */
    case '{':  return "\xE2\x98\x86";     /* hollow star: game finished */
    case '}':  return "\xE2\x97\x8E";     /* double circle: everything done */
    default:   return s;
    }
}

static void draw_ui(bool top_screen) {
    const char *sel = menu3ds_selected();
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        HostObj *o = host_obj(id);
        if (!u->visible || o->top != top_screen) continue;

        if (streq(u->className, "Editor_editorbutton")) {
            float w = u->scaleX * BASE_TILE + 8, h = u->scaleY * BASE_TILE + 8;
            if (sel[0] && streq(u->strings[BUTTONFUNC], sel))
                C2D_DrawRectSolid(u->x - w / 2 - 2, u->y - h / 2 - 2, 0.3f, w + 4, h + 4, COL(0, 3));
            C2D_DrawRectSolid(u->x - w / 2, u->y - h / 2, 0.4f, w, h, COL(o->c1, o->c2));
        } else if (streq(u->className, "Editor_slider")) {
            float w = u->scaleX * BASE_TILE;
            double range = u->values[SLIDER_MAX] - u->values[SLIDER_MIN];
            float k = range > 0 ? (float)((u->values[SLIDER_CURR] - u->values[SLIDER_MIN]) / range) : 0;
            C2D_DrawRectSolid(u->x - w / 2, u->y - 2, 0.4f, w, 4, COL(o->c1, o->c2));
            C2D_DrawRectSolid(u->x - w / 2 + k * w - 4, u->y - 6, 0.45f, 8, 12, COL(1, 4));
        } else if (streq(u->className, "Letter")) {
            float x = u->x, y = u->y;
            int owner = VI(u, ONLINE);
            if (owner >= ID_BASE) {
                Unit *b = MF_getunit(owner);
                if (!b->visible) continue;
                x += b->x;
                y += b->y;
            }
            const char *g = ui_glyph(u->strings[1]);
            if (g[0]) text(g, x, y - 7, 0.5f, COL(o->c1, o->c2), false);
        }
    }
}

void render_frame(void) {
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_TextBufClear(tbuf);

    C2D_TargetClear(top, COL(0, 4));
    C2D_SceneBegin(top);
    if (in_game() || (menu.count > 0 && streq(menu.data[0], "pause"))) draw_level();
    else draw_ui(true);                       /* menus: top-screen elements (e.g. save slots) */

    C2D_TargetClear(bot, COL(0, 4));
    C2D_SceneBegin(bot);
    if (in_game()) draw_rules_and_touch();
    else draw_ui(false);

    C3D_FrameEnd(0);
}