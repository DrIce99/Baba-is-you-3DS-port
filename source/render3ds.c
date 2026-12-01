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

/* Game font (sprite_glyph): 8x24 glyphs, 7x13 visible, centred on the hotspot. FONT_ADV is the
   advance of writetext() (letterw = 10). A character without a glyph (e.g. '"', '#', UTF-8) uses
   the system font, so text is never lost. */
#define FONT_ADV 10.0f

static void font_char(unsigned char c, float cx, float cy, float scale, u32 col) {
    if (c == ' ') return;
    const C2D_Image *g = sprite_glyph(c);
    if (g) { sprites_draw(g, cx, cy, scale, col, 0.5f); return; }
    if (c >= 0x80) return;                                  /* lone byte: not valid UTF-8 */
    char s[2] = { (char)c, 0 };
    text(s, cx, cy - 8 * scale, 0.5f * scale, col, true);
}

/* draws s with its top at y (like text()); scale 1 = pixel perfect, keep it an integer */
static void font_text(const char *s, float x, float y, float scale, u32 col, bool center) {
    float adv = FONT_ADV * scale;
    if (center) x -= strlen(s) * adv * 0.5f;
    for (; *s; s++, x += adv) font_char((unsigned char)*s, x + adv * 0.5f, y + 6 * scale, scale, col);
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

/* VISUALSTYLE dots: number 0-9 = 1-10 dots; 10 (only used by special levels) = a single dot */
static void draw_dots(int number, float cx, float cy, float ts, u32 col) {
    int n = (number >= 0 && number < 10) ? number + 1 : 1;
    int cols = n <= 5 ? n : (n + 1) / 2, rows = n <= 5 ? 1 : 2;
    float step = ts * 0.17f, r = ts * 0.06f + 0.5f;
    for (int i = 0; i < n; i++) {
        int row = i / cols, c = i % cols;
        int inrow = (row == rows - 1) ? n - row * cols : cols;
        float dx = (c - (inrow - 1) * 0.5f) * step, dy = (row - (rows - 1) * 0.5f) * step;
        C2D_DrawCircleSolid(cx + dx, cy + dy, 0.27f, n == 1 ? r * 1.6f : r, col);
    }
}

/* Map level icons, as in the original:
   VISUALSTYLE -1 = icon from [icons] of the map .ld (VISUALLEVEL = index), drawn on its own;
   otherwise the "default" blob in the level colour with, on top, 0 = number, 1 = letter, 2 = dots. */
static void draw_level_icon(Unit *u, float x, float y, float ts, int wobble) {
    int st = VI(u, COMPLETED);
    if (st <= 0) return;                                  /* hidden */
    const char *colstr = st >= 3 ? u->strings[CLEARCOLOUR] : u->strings[COLOUR];
    const char *comma = strchr(colstr, ',');
    int c1 = comma ? atoi(colstr) : 1, c2 = comma ? atoi(comma + 1) : 3;
    u32 col = st >= 2 ? COL(c1, c2) : COL(0, 1);          /* visible but locked: grey */
    u32 dark = COL(0, 4);
    float cx = x + ts * 0.5f, cy = y + ts * 0.5f, scale = ts / 24.0f;
    int style = VI(u, VISUALSTYLE), num = VI(u, VISUALLEVEL);
    char name[STRLEN];

    if (style == -1) {
        char key[24];
        snprintf(key, sizeof key, "%dfile", num);
        const char *file = MF_read("level", "icons", key);
        snprintf(key, sizeof key, "%droot", num);
        const C2D_Image *icon = file[0] ? sprite_named(file, atoi(MF_read("level", "icons", key)) == 1) : NULL;
        if (icon) { sprites_draw(icon, cx, cy, scale, col, 0.25f); return; }
    }

    snprintf(name, sizeof name, "default_%d", wobble);
    const C2D_Image *blob = sprite_named(name, true);
    if (blob) sprites_draw(blob, cx, cy, scale, col, 0.25f);
    else C2D_DrawRectSolid(x + 1, y + 1, 0.25f, ts - 2, ts - 2, col);

    if (style == 0 || style == 1) {
        char label[8];
        if (style == 0) snprintf(label, sizeof label, "%d", num);
        else snprintf(label, sizeof label, "%c", 'a' + (num >= 0 && num < 26 ? num : 0));
        float sc = ts / (strlen(label) > 1 ? 44.0f : 36.0f);
        text(label, cx, cy - ts * 0.33f, sc, dark, true);
    } else if (style == 2) {
        draw_dots(num, cx, cy + ts * 0.04f, ts, dark);
    }
}

/* Map cursor: the original selector sprite is an MMF asset, not in Data/. Four corner brackets
   in the cursor colour, pulsing with the wobble frame. */
static void draw_cursor(float x, float y, float ts, int wobble) {
    u32 col = COL(4, 2);
    float th = ts >= 16 ? 2 : 1, len = ts * 0.34f, o = (wobble == 2) ? 1 : 0;
    float l = x - o, t = y - o, r = x + ts + o, b = y + ts + o;
    C2D_DrawRectSolid(l, t, 0.9f, len, th, col);          C2D_DrawRectSolid(l, t, 0.9f, th, len, col);
    C2D_DrawRectSolid(r - len, t, 0.9f, len, th, col);    C2D_DrawRectSolid(r - th, t, 0.9f, th, len, col);
    C2D_DrawRectSolid(l, b - th, 0.9f, len, th, col);     C2D_DrawRectSolid(l, b - len, 0.9f, th, len, col);
    C2D_DrawRectSolid(r - len, b - th, 0.9f, len, th, col); C2D_DrawRectSolid(r - th, b - len, 0.9f, th, len, col);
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

        if (streq(u->className, "level")) { draw_level_icon(u, x, y, ts, wobble); continue; }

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
        if (!c->visible) continue;
        draw_cursor(Xoffset + c->values[XPOS] * ts, Yoffset + c->values[YPOS] * ts, ts, wobble);
    }
    il_free(&cur);
}

/* draws s centred in the game font, wrapped on spaces at `width` characters; returns the y after
   the last line */
static float text_wrapped(const char *s, float y, u32 col, int width, float lineh) {
    char line[USTRLEN];
    const char *p = s;
    while (*p) {
        int n = (int)strlen(p);
        if (n > width) {
            n = width;
            while (n > 0 && p[n] != ' ') n--;
            if (n == 0) n = width;                         /* one long word: hard cut */
        }
        snprintf(line, sizeof line, "%.*s", n, p);
        font_text(line, BOT_W * 0.5f, y, 1, col, true);
        y += lineh;
        p += n;
        while (*p == ' ') p++;
    }
    return y;
}

static void draw_rules_and_touch(void) {
    float y = 4;

    /* map: level under the cursor */
    char lid[USTRLEN], lname[USTRLEN];
    if (map_cursor_info(lid, sizeof lid, lname, sizeof lname)) {
        if (lid[0]) { font_text(lid, BOT_W * 0.5f, y, 1, COL(0, 1), true); y += 16; }
        y = text_wrapped(lname, y, COL(0, 3), 30, 16) + 6;
    }

    /* gallery: caption of the selected artwork, above the touch buttons */
    const char *art = art_text();
    float rules_end = BOT_H - 56;
    if (art[0]) {
        text_wrapped(art, BOT_H - 40 - 3 * 16 - 4, COL(0, 3), 30, 16);
        rules_end -= 3 * 16 + 4;
    }

    if (show_rules) {
        for (int i = 0; i < visualfeatures.count && y < rules_end; i++) {
            Rule *r = visualfeatures.items[i];
            char line[STRLEN * 3];
            snprintf(line, sizeof line, "%s %s %s", r->base.target, r->base.verb, r->base.effect);
            font_text(line, 8, y, 1, COL(0, 3), false);
            y += 16;
        }
    }
    int n;
    const char *const *labels;
    touch_buttons_game(&n, &labels);
    for (int i = 0; i < n; i++) {
        float x = 6 + i * 104;
        C2D_DrawRectSolid(x, BOT_H - 40, 0.5f, 100, 36, COL(3, 2));
        font_text(labels[i], x + 50, BOT_H - 29, 1, COL(0, 3), true);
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
            /* game font: the glyph's hotspot (its centre) is the letter position, as in the MMF.
               The icons of the slot labels (£ @ ¤ { }) are glyphs of the same font. */
            font_char((unsigned char)u->strings[1][0], x, y, 1, COL(o->c1, o->c2));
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
    else {
        draw_ui(false);
        const char *warn = audio_warning();
        if (warn[0] && menu.count > 0 && streq(menu.data[0], "main"))
            text(warn, BOT_W * 0.5f, BOT_H - 16, 0.42f, COL(2, 2), true);
    }

    C3D_FrameEnd(0);
}