#include <citro2d.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform3ds.h"

static C3D_RenderTarget *top, *bot;
static C2D_TextBuf tbuf;

#define COL(c1, c2) sprites_colour(c1, c2)

/* citro2d draws with the depth test on: what has the higher depth wins, whatever the order.
   Text is at 0.5 by default; something drawn over other shapes (the letter inside a control
   icon, the rules over the pause veil) raises it with text_depth. */
static float text_depth = 0.5f;

static void text(const char *s, float x, float y, float scale, u32 col, bool center) {
    C2D_Text t;
    C2D_TextParse(&t, tbuf, s);
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor | (center ? C2D_AlignCenter : 0), x, y, text_depth, scale, scale, col);
}

/* Game font (sprite_glyph): 8x24 glyphs, 7x13 visible, centred on the hotspot. FONT_ADV is the
   advance of writetext() (letterw = 10). A character without a glyph (e.g. '"', '#', UTF-8) uses
   the system font, so text is never lost. */
#define FONT_ADV 10.0f

static void font_char(unsigned char c, float cx, float cy, float scale, u32 col) {
    if (c == ' ') return;
    const C2D_Image *g = sprite_glyph(c);
    if (g) { sprites_draw(g, cx, cy, scale, col, text_depth); return; }
    if (c >= 0x80) return;                                  /* lone byte: not valid UTF-8 */
    char s[2] = { (char)c, 0 };
    text(s, cx, cy - 8 * scale, 0.5f * scale, col, true);
}

/* one game-font character centred on (cx, cy): writetext() letters drawn by other modules */
void text_glyph(unsigned char c, float cx, float cy, u32 col) { font_char(c, cx, cy, 1, col); }

/* a credits line: "$c1,c2" switches the colour of what follows; centred on cx, top at y */
void text_coded(const char *s, float cx, float y) {
    int n = 0;
    for (const char *p = s; *p; p++) {
        if (*p == '$' && p[1] && p[2] == ',' && p[3]) { p += 3; continue; }
        n++;
    }
    float x = cx - n * FONT_ADV * 0.5f;
    u32 col = COL(0, 3);
    for (const char *p = s; *p; p++) {
        if (*p == '$' && p[1] && p[2] == ',' && p[3]) { col = COL(p[1] - '0', p[3] - '0'); p += 3; continue; }
        font_char((unsigned char)*p, x + FONT_ADV * 0.5f, y + 6, 1, col);
        x += FONT_ADV;
    }
}

/* draws s with its top at y (like text()); scale 1 = pixel perfect, keep it an integer */
static void font_text(const char *s, float x, float y, float scale, u32 col, bool center) {
    float adv = FONT_ADV * scale;
    if (center) x -= strlen(s) * adv * 0.5f;
    for (; *s; s++, x += adv) font_char((unsigned char)*s, x + adv * 0.5f, y + 6 * scale, scale, col);
}

/* ---- stereoscopic 3D ----
   With the 3D slider up the top screen is drawn twice (left and right eye) and each layer is
   shifted horizontally in opposite directions: depth > 0 in front of the screen, < 0 behind.
   Level: background -1.5, level particles -0.5, objects and border 0, effects and cursor
   +0.6, words +1 (the rules stand out), snow +1.2. Menus: title background -1.5, title +1.
   Slider at 0 (or a 2DS): drawn once, exactly as before. */
static C3D_RenderTarget *top_right;
static float eye_sign;                   /* +1 left eye, -1 right eye, 0 mono */
static float stereo_k;                   /* pixels of shift per depth unit and per eye */
static bool second_eye;                  /* drawing the right eye: no state may advance */

static float stereo_shift(float depth) { return eye_sign * depth * stereo_k; }

void render_init(void) {
    gfxSet3D(true);                      /* the right-eye framebuffer exists from now on */
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS * 2);   /* 3D draws the top screen twice per frame */
    C2D_Prepare();
    C2D_SetTintMode(C2D_TintMult);   /* white sprites x palette colour, as in the original */
    top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    top_right = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
    bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    tbuf = C2D_TextBufNew(8192);
    sprites_init();
}

void render_exit(void) {
    C2D_TextBufDelete(tbuf);
    C2D_Fini();
    C3D_Fini();
}

/* drawing order: z layer, then object id. qsort is not stable: without the tie-break two
   objects on the same layer and tile could swap places from one frame to the next */
static int cmp_zlayer(const void *a, const void *b) {
    const Unit *ua = *(Unit *const *)a, *ub = *(Unit *const *)b;
    int d = VI(ua, ZLAYER) - VI(ub, ZLAYER);
    return d ? d : ua->fixed - ub->fixed;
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

    /* number / letter / dots: the images of the original (object Editor_levelnum, 16x16 for
       24 px tiles, frame = value; tools/extract_images.py). Without them: system font / circles. */
    if (style >= 0 && style <= 2) {
        int maxn = style == 0 ? 100 : style == 1 ? 25 : 9;
        char key[32];
        snprintf(key, sizeof key, "levelnum_%d_%d", style, num >= 0 && num <= maxn ? num : (style == 0 ? 100 : 0));
        const C2D_Image *img = sprite_ui(key);
        if (img) { sprites_draw(img, cx, cy, scale, dark, 0.26f); return; }
    }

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

/* ControlIcon (createcontrolicon): the original shows the bound key/gamepad button of an action
   (BUTTONNAME: idle, undo, restart, pause, move/right/up/left/down, "2" = second binding).
   The 3DS buttons are fixed (BTN_* in platform3ds.h), so the action is mapped directly. */
static const char *control_button(const char *action) {
    static const struct { const char *action, *button; } map[] = {
        { "idle", "A" }, { "confirm", "A" }, { "undo", "B" }, { "undo2", "L" },
        { "restart", "Y" }, { "restart2", "Y" }, { "pause", "START" }, { "pause2", "START" },
        { "move", "DPAD" },
        { "right", "DPAD" }, { "up", "DPAD" }, { "left", "DPAD" }, { "down", "DPAD" },
        { "right2", "DPAD" }, { "up2", "DPAD" }, { "left2", "DPAD" }, { "down2", "DPAD" },
    };
    for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
        if (streq(action, map[i].action)) return map[i].button;
    return "";
}

/* size: in drawing units; screen_size: the size it really has on screen (with the zoom), used to
   choose the game font (13 px glyphs) or the scalable system font for the letter */
static void draw_control_icon(const char *action, float cx, float cy, float size, float screen_size) {
    const char *b = control_button(action);
    u32 fg = COL(0, 3), bg = COL(0, 4);
    float z = 0.85f;
    if (!b[0]) return;
    float saved = text_depth;
    text_depth = z + 0.01f;                  /* letters ("START", "B"...) above their shape */

    if (streq(b, "DPAD")) {
        float t = size * 0.34f, l = size;
        C2D_DrawRectSolid(cx - l / 2, cy - t / 2, z, l, t, fg);
        C2D_DrawRectSolid(cx - t / 2, cy - l / 2, z, t, l, fg);
        /* a single direction ("right", "up2"...): dark notch on that arm */
        float d = size * 0.33f, dx = 0, dy = 0, k = t * 0.45f;
        if (strncmp(action, "right", 5) == 0) dx = d;
        else if (strncmp(action, "left", 4) == 0) dx = -d;
        else if (strncmp(action, "up", 2) == 0) dy = -d;
        else if (strncmp(action, "down", 4) == 0) dy = d;
        if (dx || dy) C2D_DrawRectSolid(cx + dx - k / 2, cy + dy - k / 2, z + 0.01f, k, k, bg);
    } else if (streq(b, "START")) {
        float w = size * 2.0f, h = size * 0.7f;
        C2D_DrawRectSolid(cx - w / 2 + h / 2, cy - h / 2, z, w - h, h, fg);
        C2D_DrawCircleSolid(cx - w / 2 + h / 2, cy, z, h / 2, fg);
        C2D_DrawCircleSolid(cx + w / 2 - h / 2, cy, z, h / 2, fg);
        text("START", cx, cy - h * 0.42f, h / 28.0f, bg, true);
        text_depth = saved;
    } else {
        if (streq(b, "L")) C2D_DrawRectSolid(cx - size * 0.65f, cy - size * 0.42f, z, size * 1.3f, size * 0.84f, fg);
        else C2D_DrawCircleSolid(cx, cy, z, size / 2, fg);
        if (screen_size >= 15) {                           /* game font glyphs are 13 px tall */
            const C2D_Image *g = sprite_glyph((unsigned char)b[0]);
            if (g) { sprites_draw(g, cx + 0.5f, cy, size / screen_size, bg, z + 0.01f); text_depth = saved; return; }
        }
        text(b, cx, cy - size * 0.36f, size / 36.0f, bg, true);
        text_depth = saved;
    }
}

/* ---- level background ----
   [images] of the .ld (only the main map: island + island_decor, and 200level: flower) and the
   ending (MF_loadbackimage / MF_movebackimage). Up to 4 images drawn in order, scaled like the
   sprites; offset in PC pixels (24 px tiles). */
#define BG_MAX 4
static char bg_names[BG_MAX][STRLEN];
static int bg_count;
static double bg_dx, bg_dy;

void MF_loadbackimage(const char *images) {   /* "a,b": comma-separated, "" = none */
    bg_count = 0;
    bg_dx = bg_dy = 0;
    const char *p = images;
    while (*p && bg_count < BG_MAX) {
        size_t n = strcspn(p, ",");
        if (n > 0) snprintf(bg_names[bg_count++], STRLEN, "%.*s", (int)n, p);
        p += n;
        if (*p == ',') p++;
    }
}

void MF_movebackimage(double x, double y) { bg_dx = x; bg_dy = y; }

void background_from_level(void) {
    char list[STRLEN * BG_MAX] = "", key[16];
    int total = atoi(MF_read("level", "images", "total"));
    for (int i = 0; i < total && i < BG_MAX; i++) {
        snprintf(key, sizeof key, "%d", i);
        const char *name = MF_read("level", "images", key);
        if (!name[0]) continue;
        if (list[0]) strncat(list, ",", sizeof list - strlen(list) - 1);
        strncat(list, name, sizeof list - strlen(list) - 1);
    }
    MF_loadbackimage(list);
}

static void draw_background(float ts, int wobble) {
    float k = ts / 24.0f;
    for (int i = 0; i < bg_count; i++) {
        const C2D_Image *img = sprite_image(bg_names[i], wobble);
        /* origin: first tile inside the border (the images are 33x18 for 35x20 rooms; the ending
           moves island_full by -24 to cover the border too) */
        if (img) C2D_DrawImageAt(*img, (float)(Xoffset + ts + bg_dx * k), (float)(Yoffset + ts + bg_dy * k), 0.05f, NULL, k, k);
    }
}

static int float_timer;                  /* bobbing of FLOAT objects */

/* ---- level view: scrolling and rotation ----
   LEVEL IS MOVE/FALL/YOU... scroll the room (MF_scrollroom changes Xoffset/Yoffset): the drawn
   view follows the logical offset smoothly. An offset set directly (level layout,
   MF_setroomoffset, undo) is taken at once (render_snap_view).
   LEVEL IS RIGHT/UP/LEFT: MF_levelrotation() sets ROOMROTATION (read by poscorrect() and the
   effects) and the whole level is drawn rotated around the room centre; at 90/270 degrees the
   room is shrunk to fit the 400x240 screen. Positive angle = the level's bottom turns towards
   the right (as poscorrect() computes positions). */
static float view_x, view_y;
static bool view_snap = true;

/* ---- zoom mode (R) ----
   With large rooms the tiles drop to 8-12 px and the words become hard to read. R toggles a
   zoomed view in which tiles are exactly 24 px (sprites 1:1, crisp) and the camera follows the
   YOU objects (on maps the cursor), smoothly and clamped to the room. No effect when the tiles
   are already >= 20 px, while the level is rotated, or during the intro / ending. The setting
   "disable zooming" is about the PC window scaling and is not used here. */
static bool zoom_on;
static float view_zoom = 1;              /* zoom factor of the current frame (1 = off) */
static float cam_x, cam_y;               /* camera centre, level pixels at the fitted scale */
static bool cam_snap = true;

void zoom_toggle(void) { zoom_on = !zoom_on; cam_snap = true; }

void render_snap_view(void) { view_snap = true; cam_snap = true; }

/* centre of the YOU objects (or of the map cursor), in tiles; false if there is none */
static bool zoom_target(float *tx, float *ty) {
    float sx = 0, sy = 0;
    int n = 0;
    MatchList you = {0};
    if (findfeature(NULL, "is", "you", &you))
        for (int k = 0; k < you.count; k++) {
            IntList all = {0};
            findall(you.items[k].name, you.items[k].conds, &all);
            for (int i = 0; i < all.count; i++) {
                HostObj *o = host_obj(all.data[i]);
                if (!o || !o->u.visible) continue;
                sx += o->placed ? o->px : (float)o->u.values[XPOS];
                sy += o->placed ? o->py : (float)o->u.values[YPOS];
                n++;
            }
            il_free(&all);
        }
    ml_free(&you);
    if (n == 0) {
        IntList cur = {0};
        MF_getmapcursor(&cur);
        for (int i = 0; i < cur.count; i++) {
            HostObj *o = host_obj(cur.data[i]);
            if (!o || !o->u.visible) continue;
            sx += o->placed ? o->px : (float)o->u.values[XPOS];
            sy += o->placed ? o->py : (float)o->u.values[YPOS];
            n++;
        }
        il_free(&cur);
    }
    if (n == 0) return false;
    *tx = sx / n + 0.5f;
    *ty = sy / n + 0.5f;
    return true;
}

/* outermost part of the view: scale around the camera; returns the zoom factor (1 = off) */
/* once per frame: camera position and zoom factor of this frame (zoom_cx/cy/z) */
static float zoom_cx, zoom_cy, zoom_z = 1;
static float zoom_update(float ts) {
    zoom_z = 1;
    if (!zoom_on || ts >= 20 || sequences_active() || VI(generaldata2, ROOMROTATION) != 0) return 1;
    float z = 24.0f / ts;
    float w = roomsizex * ts, h = roomsizey * ts;
    float tx, ty;
    if (zoom_target(&tx, &ty)) {
        float px = (float)Xoffset + tx * ts, py = (float)Yoffset + ty * ts;
        if (cam_snap) { cam_x = px; cam_y = py; cam_snap = false; }
        else if (in_game()) { cam_x += (px - cam_x) * 0.2f; cam_y += (py - cam_y) * 0.2f; }
    } else if (cam_snap) {
        cam_x = (float)Xoffset + w * 0.5f; cam_y = (float)Yoffset + h * 0.5f; cam_snap = false;
    }
    /* keep the visible area inside the room (centred if the room is smaller than the view) */
    float hw = TOP_W / (2 * z), hh = TOP_H / (2 * z);
    float x0 = (float)Xoffset, y0 = (float)Yoffset;
    zoom_cx = w > 2 * hw ? fminf(fmaxf(cam_x, x0 + hw), x0 + w - hw) : x0 + w * 0.5f;
    zoom_cy = h > 2 * hh ? fminf(fmaxf(cam_y, y0 + hh), y0 + h - hh) : y0 + h * 0.5f;
    zoom_z = z;
    return z;
}

static void zoom_matrix(void) {
    if (zoom_z == 1) return;
    C2D_ViewTranslate(TOP_W * 0.5f, TOP_H * 0.5f);
    C2D_ViewScale(zoom_z, zoom_z);
    C2D_ViewTranslate(-zoom_cx, -zoom_cy);
}

void MF_levelrotation(int r) { generaldata2->values[ROOMROTATION] = ((r % 360) + 360) % 360; }

static float lv_ts;

/* the whole level matrix; eye_dx (screen pixels) is outermost, so the 3D shift stays
   horizontal with zoom and rotation */
static void level_view_matrix(float eye_dx) {
    C2D_ViewReset();
    if (eye_dx != 0) C2D_ViewTranslate(eye_dx, 0);
    zoom_matrix();
    C2D_ViewTranslate(view_x - (float)Xoffset, view_y - (float)Yoffset);

    int rot = VI(generaldata2, ROOMROTATION);
    if (rot != 0) {
        float w = roomsizex * lv_ts, h = roomsizey * lv_ts;
        float cx = (float)Xoffset + w * 0.5f, cy = (float)Yoffset + h * 0.5f;
        float f = 1;
        if (rot == 90 || rot == 270) f = fminf(1.0f, fminf(TOP_H / w, TOP_W / h));
        C2D_ViewTranslate(cx, cy);
        C2D_ViewRotateDegrees((float)-rot);
        C2D_ViewScale(f, f);
        C2D_ViewTranslate(-cx, -cy);
    }
}

/* the layers that follow are drawn at this 3D depth */
static float level_depth_now;
static void level_depth(float depth) {
    if (depth == level_depth_now) return;
    level_depth_now = depth;
    level_view_matrix(stereo_shift(depth));
}

static void level_view_begin(float ts) {
    if (!second_eye) {                       /* state advances once per frame, not per eye */
        if (view_snap) { view_x = (float)Xoffset; view_y = (float)Yoffset; view_snap = false; }
        else if (in_game()) {
            view_x += ((float)Xoffset - view_x) * 0.35f;
            view_y += ((float)Yoffset - view_y) * 0.35f;
            if (fabsf((float)Xoffset - view_x) < 0.5f) view_x = (float)Xoffset;
            if (fabsf((float)Yoffset - view_y) < 0.5f) view_y = (float)Yoffset;
        }
        view_zoom = zoom_update(ts);
    }
    lv_ts = ts;
    level_depth_now = 0;
    level_view_matrix(stereo_shift(0));
}

static void draw_level(void) {
    float ts = (float)(BASE_TILE * spritedata->values[TILEMULT]);
    float scale = ts / 24.0f;                             /* Baba sprites are 24x24 */
    int wobble = sprites_wobble_frame();
    if (in_game() && !second_eye) float_timer++;
    level_view_begin(ts);

    level_depth(-1.5f);                                   /* 3D: background behind the screen */
    draw_background(ts, wobble);
    level_depth(0);

    /* settings "grid": lines between the tiles inside the border, in the edge colour (1,0),
       under the objects (the setting existed in the menu but nothing drew it) */
    if (atoi(MF_read("settings", "settings", "grid")) == 1) {
        u32 gc = COL(1, 0);
        float x0 = (float)Xoffset + ts, y0 = (float)Yoffset + ts;
        float w = (roomsizex - 2) * ts, h = (roomsizey - 2) * ts;
        for (int x = 1; x < roomsizex - 2; x++) C2D_DrawRectSolid(x0 + x * ts, y0, 0.12f, 1, h, gc);
        for (int y = 1; y < roomsizey - 2; y++) C2D_DrawRectSolid(x0, y0 + y * ts, 0.12f, w, 1, gc);
    }

    /* border / solid map tiles (colours.edge) */
    for (int y = 0; y < roomsizey; y++)
        for (int x = 0; x < roomsizex; x++)
            if (MF_maptile(x, y) != 255)
                C2D_DrawRectSolid(Xoffset + x * ts, Yoffset + y * ts, 0.1f, ts, ts, COL(1, 0));

    level_depth(-0.5f);
    levelparticles_draw(false);                           /* behind the objects */

    /* units sorted by z layer: floor first, text and characters on top. Sorted once per frame:
       the second eye (3D) reuses the list */
    static Unit **list;
    static int n, cap;
    if (!second_eye) {
        if (units.count > cap) { cap = units.count + 64; list = realloc(list, (size_t)cap * sizeof *list); }
        n = 0;
        for (int i = 0; i < units.count; i++)
            if (units.items[i]->visible && host_obj(units.items[i]->fixed)) list[n++] = units.items[i];
        qsort(list, (size_t)n, sizeof *list, cmp_zlayer);
    }

    for (int i = 0; i < n; i++) {
        Unit *u = list[i];
        HostObj *o = host_obj(u->fixed);
        /* drawn position: slides towards XPOS/YPOS (positions_update) */
        float x = Xoffset + (o->placed ? o->px : (float)u->values[XPOS]) * ts;
        float y = Yoffset + (o->placed ? o->py : (float)u->values[YPOS]) * ts;
        float depth = 0.2f + i * 0.0001f;
        level_depth(streq(u->strings[UNITTYPE], "text") ? 1.0f : 0);   /* 3D: words in front */

        if (streq(u->className, "level")) { draw_level_icon(u, x, y, ts, wobble); continue; }

        /* FLOAT: poscorrect() leaves y to the engine, which kept these objects raised and bobbing
           (reconstruction: 1/8 of a tile up, +-1/16 tile sine with a per-object phase) */
        if (VI(u, FLOAT) == 1) y += ts * (-0.125f + 0.0625f * sinf(float_timer * 0.06f + u->fixed * 1.7f));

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
    level_depth(0);

    /* DONE objects: out of the unit list, rising, spinning and fading (done_update) */
    for (int id = host_first(); id; id = host_next(id)) {
        HostObj *o = host_obj(id);
        Unit *u = &o->u;
        if (VI(u, FLOAT) != 2 || !u->flags[DEAD] || !o->placed || u->values[VAL_A] >= DONE_TICKS) continue;
        const C2D_Image *img = sprite_for_unit(u, wobble);
        if (!img) continue;
        float k = 1.0f - (float)u->values[VAL_A] / DONE_TICKS;
        u32 col = COL(o->c1, o->c2);
        col = (col & 0x00FFFFFF) | ((u32)(((col >> 24) & 0xFF) * k) << 24);
        C2D_ImageTint tint;
        C2D_PlainImageTint(&tint, col, 1.0f);
        C2D_DrawImageAtRotated(*img, Xoffset + (o->px + 0.5f) * ts, Yoffset + (o->py + 0.5f) * ts, 0.6f,
                               (float)(u->angle * M_PI / 180), &tint, scale, scale);
    }

    level_depth(1.2f);
    levelparticles_draw(true);                            /* snow */
    level_depth(0.6f);
    particles_draw();
    level_depth(1.0f);                                    /* crosses and tutorial icons: words */

    /* blocked rules: red cross on each word of a rule cancelled by "never" (ruleblockeffect(),
       rebuilt by every code()). Position of the word when the rules were last parsed. */
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (!u->visible || !streq(u->className, "Ingame_blocked")) continue;
        HostObj *o = host_obj(id);
        float cx = Xoffset + u->values[XPOS] * ts + ts * 0.5f, cy = Yoffset + u->values[YPOS] * ts + ts * 0.5f;
        char name[16];
        snprintf(name, sizeof name, "blocked_%d", wobble);
        const C2D_Image *img = sprite_ui(name);
        if (img) sprites_draw(img, cx, cy, scale, COL(o->c1, o->c2), 0.8f);
        else {                                             /* image not extracted: plain cross */
            float r = ts * 0.4f, th = ts >= 16 ? 2 : 1;
            C2D_DrawLine(cx - r, cy - r, COL(o->c1, o->c2), cx + r, cy + r, COL(o->c1, o->c2), th, 0.8f);
            C2D_DrawLine(cx - r, cy + r, COL(o->c1, o->c2), cx + r, cy - r, COL(o->c1, o->c2), th, 0.8f);
        }
    }

    /* tutorial button icons (level specials "controls,<action>"): created by handlespecial() at
       the tile centre, in top-screen coordinates. At least 16 px so the letter stays readable. */
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (!u->visible || !streq(u->className, "ControlIcon") || !streq(u->strings[BUTTONID], "InGame")) continue;
        /* one tile, so it does not cover the neighbouring objects (it was enlarged to 16 px);
           with the zoom (R) it becomes 24 px and uses the game font */
        draw_control_icon(u->strings[BUTTONNAME], (float)u->x, (float)u->y, ts, ts * view_zoom);
    }

    /* map cursor */
    level_depth(0.6f);
    IntList cur = {0};
    MF_getmapcursor(&cur);
    for (int i = 0; i < cur.count; i++) {
        Unit *c = MF_getunit(cur.data[i]);
        if (!c->visible) continue;
        HostObj *co = host_obj(cur.data[i]);
        float cx = (co && co->placed) ? co->px : (float)c->values[XPOS], cy = (co && co->placed) ? co->py : (float)c->values[YPOS];
        draw_cursor(Xoffset + cx * ts, Yoffset + cy * ts, ts, wobble);
    }
    il_free(&cur);
    C2D_ViewReset();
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

static bool undotooltip_shown(void);
static void draw_undotooltip(void);
#define TOOLTIP_H  30                    /* space the undo tooltip takes above the touch buttons */

/* ---- bottom screen during play ----
   Header: level number and name (as the pause menu builds them), or on a map the level under
   the cursor. Rules: the full text of writerules() (conditions, prefixes, NOT) via
   rule_text(), wrapped at 30 characters; if they do not fit, the panel scrolls by dragging the
   stylus over it (rules_scroll_by(), from input3ds.c), with small arrows when there is more.
   Touch buttons: 40 px high, with the icon of their button. */
#define BUTTONS_Y  (BOT_H - 44)           /* top of the touch buttons */
#define LINE_H     16
static float rules_scroll, rules_scroll_max;

void rules_scroll_by(float dy) {
    rules_scroll += dy;
    if (rules_scroll > rules_scroll_max) rules_scroll = rules_scroll_max;
    if (rules_scroll < 0) rules_scroll = 0;
}

static void draw_header(float *y) {
    char lid[USTRLEN], lname[USTRLEN];
    if (map_cursor_info(lid, sizeof lid, lname, sizeof lname)) {        /* map: under the cursor */
        if (lid[0]) { font_text(lid, BOT_W * 0.5f, *y, 1, COL(0, 1), true); *y += LINE_H; }
        *y = text_wrapped(lname, *y, COL(0, 3), 30, LINE_H) + 6;
        return;
    }
    if (VI(editor, LEVELTYPE) == 1) return;                             /* map without cursor */
    /* same rule as pause_enter(): the number only when it is a real one */
    if ((int)strlen(generaldata->strings[LEVELNUMBER_NAME]) > leveltree.count) {
        font_text(generaldata->strings[LEVELNUMBER_NAME], BOT_W * 0.5f, *y, 1, COL(0, 1), true);
        *y += LINE_H;
    }
    *y = text_wrapped(generaldata->strings[LEVELNAME], *y, COL(0, 3), 30, LINE_H) + 6;
}

/* the rules as lines of at most `width` characters (a long rule continues indented); 0 lines
   with TEXT IS HIDE, as writerules() */
#define RULE_LINES_MAX 96
static int rule_lines(char lines[][48], int width) {
    MatchList texthide = {0};
    bool hidden = findfeature("text", "is", "hide", &texthide);
    ml_free(&texthide);
    if (hidden) return 0;
    int n = 0;
    for (int i = 0; i < visualfeatures.count && n < RULE_LINES_MAX; i++) {
        char text[USTRLEN * 2];
        rule_text(visualfeatures.items[i], text, sizeof text);
        const char *p = text;
        bool first = true;
        while (*p && n < RULE_LINES_MAX) {
            int w = first ? width : width - 2, len = (int)strlen(p);
            if (len > w) {
                len = w;
                while (len > 0 && p[len] != ' ') len--;
                if (len == 0) len = w;
            }
            snprintf(lines[n++], 48, "%s%.*s", first ? "" : "  ", len, p);
            p += len;
            while (*p == ' ') p++;
            first = false;
        }
    }
    return n;
}

/* Pause: the rules list of writerules() did not fit the bottom screen with many rules. It is
   drawn on the top screen instead, over the level dimmed by a dark veil: one column of 38
   characters, two of 19 if they do not fit, "..." if even those are not enough. */
static void draw_pause_rules(void) {
    static char lines[RULE_LINES_MAX][48];
    C2D_DrawRectSolid(0, 0, 0.96f, TOP_W, TOP_H, C2D_Color32(0, 0, 0, 170));
    float saved = text_depth;
    text_depth = 0.97f;                      /* above the veil (depth test) */
    char title[USTRLEN];
    langtext("rules", title, sizeof title);
    strncat(title, ":", sizeof title - strlen(title) - 1);
    float sx = stereo_shift(1.0f);           /* 3D: the list in front of the dimmed level */
    font_text(title, TOP_W * 0.5f + sx, 6, 1, COL(0, 1), true);

    const float top = 26, lh = 14;
    int per_col = (int)((TOP_H - top - 4) / lh);
    int n = rule_lines(lines, 38), cols = 1;
    if (n > per_col) { n = rule_lines(lines, 19); cols = 2; }
    int shown = n > per_col * cols ? per_col * cols - 1 : n;
    for (int i = 0; i < shown; i++) {
        float x = (cols == 1 ? 10 : 6 + (i / per_col) * (TOP_W / 2)) + sx;
        font_text(lines[i], x, top + (i % per_col) * lh, 1, COL(0, 3), false);
    }
    if (shown < n) font_text("...", 6 + (TOP_W / 2) + sx, top + (per_col - 1) * lh, 1, COL(0, 1), false);
    text_depth = saved;
}

static void draw_rules_and_touch(void) {
    float y = 4;
    draw_header(&y);

    /* gallery: caption of the selected artwork, above the touch buttons */
    const char *art = art_text();
    float rules_end = BUTTONS_Y - 4;
    float above = undotooltip_shown() ? TOOLTIP_H : 0;   /* the tooltip sits above the buttons */
    rules_end -= above;
    if (art[0]) {
        text_wrapped(art, BUTTONS_Y - 3 * LINE_H - 4 - above, COL(0, 3), 30, LINE_H);
        rules_end -= 3 * LINE_H + 4;
    }

    if (show_rules) {
        static char lines[RULE_LINES_MAX][48];
        int n = rule_lines(lines, 30);
        float top = y, room = rules_end - top;
        rules_scroll_max = fmaxf(0, n * LINE_H - room);
        if (rules_scroll > rules_scroll_max) rules_scroll = rules_scroll_max;
        for (int i = 0; i < n; i++) {
            float ly = top + i * LINE_H - rules_scroll;
            if (ly < top - 1 || ly + LINE_H > rules_end + 1) continue;   /* only whole lines */
            font_text(lines[i], 8, ly, 1, COL(0, 3), false);
        }
        /* more above / below: small arrows on the right edge */
        u32 ac = COL(0, 1);
        if (rules_scroll > 0)
            C2D_DrawTriangle(BOT_W - 10, top + 2, ac, BOT_W - 15, top + 9, ac, BOT_W - 5, top + 9, ac, 0.6f);
        if (rules_scroll < rules_scroll_max)
            C2D_DrawTriangle(BOT_W - 10, rules_end - 2, ac, BOT_W - 15, rules_end - 9, ac, BOT_W - 5, rules_end - 9, ac, 0.6f);
    } else rules_scroll_max = 0;

    if (undotooltip_shown()) draw_undotooltip();

    /* touch buttons: 100x40, icon of the real button on the left, label on the right */
    static const char *const icon_action[] = { "undo", "restart", "pause" };
    int n;
    const char *const *labels;
    touch_buttons_game(&n, &labels);
    for (int i = 0; i < n; i++) {
        float x = 6 + i * 104;
        C2D_DrawRectSolid(x, BUTTONS_Y, 0.5f, 100, 40, COL(3, 2));
        bool pill = i == 2;                                  /* START is wider */
        if (i < 3) draw_control_icon(icon_action[i], x + (pill ? 19 : 15), BUTTONS_Y + 20, pill ? 13 : 18, pill ? 13 : 18);
        font_text(labels[i], x + (pill ? 68 : 62), BUTTONS_Y + 14, 1, COL(0, 3), true);
    }
}

/* selection frame: 2 px border drawn ON TOP of what it surrounds (it used to be a bigger
   rectangle behind the button, visible only at the edges and punched by the letters) */
static void draw_frame(float x, float y, float w, float h, u32 col) {
    const float t = 2, z = 0.47f;
    C2D_DrawRectSolid(x - t, y - t, z, w + 2 * t, t, col);
    C2D_DrawRectSolid(x - t, y + h, z, w + 2 * t, t, col);
    C2D_DrawRectSolid(x - t, y, z, t, h, col);
    C2D_DrawRectSolid(x + w, y, z, t, h, col);
}

/* Menus, in two passes. The depth test is on and a letter is a 24 px high image, mostly
   transparent, that still writes its depth: drawn before the button below it, it punched
   letter-shaped holes in that button (the dark marks under the letters). So: every
   rectangle (buttons, sliders, selection frames) first, then letters and icons. Buttons are
   18 px high for one tile (they were 16, touching the next one); menudata.c spaces them by
   MSTEP. A selected slider gets a frame too (before, nothing showed it was selected). */
/* half-width of a button's label: its letters are placed relative to the button (owner) */
static float label_halfwidth(int buttonid) {
    float m = 0;
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *l = MF_getunit(id);
        if (streq(l->className, "Letter") && VI(l, ONLINE) == buttonid && fabs(l->x) > m) m = (float)fabs(l->x);
    }
    return m + FONT_ADV * 0.5f;
}

static float button_width(int id) {
    Unit *u = MF_getunit(id);
    float w = u->scaleX * BASE_TILE + 8;
    float lw = 2 * label_halfwidth(id) + 8;   /* at least as wide as its label */
    return lw > w ? lw : w;
}

static void draw_ui(bool top_screen) {
    const char *sel = menu3ds_selected();
    u32 selcol = COL(0, 3);

    /* all the buttons of a screen as wide as the widest one (label included) */
    float bw = 0;
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (u->visible && host_obj(id)->top == top_screen && streq(u->className, "Editor_editorbutton")) {
            float w = button_width(id);
            if (w > bw) bw = w;
        }
    }
    for (int pass = 0; pass < 2; pass++)
        for (int id = host_first(); id; id = host_next(id)) {
            Unit *u = MF_getunit(id);
            HostObj *o = host_obj(id);
            if (!u->visible || o->top != top_screen) continue;
            bool selected = sel[0] && streq(u->strings[BUTTONFUNC], sel);

            if (pass == 0) {
                if (streq(u->className, "Editor_editorbutton")) {
                    float w = bw, h = u->scaleY * BASE_TILE + 10;   /* see bw above */
                    C2D_DrawRectSolid(u->x - w / 2, u->y - h / 2, 0.4f, w, h, COL(o->c1, o->c2));
                    if (selected) draw_frame(u->x - w / 2, u->y - h / 2, w, h, selcol);
                } else if (streq(u->className, "Editor_slider")) {
                    float w = u->scaleX * BASE_TILE;
                    double range = u->values[SLIDER_MAX] - u->values[SLIDER_MIN];
                    float k = range > 0 ? (float)((u->values[SLIDER_CURR] - u->values[SLIDER_MIN]) / range) : 0;
                    C2D_DrawRectSolid(u->x - w / 2, u->y - 2, 0.4f, w, 4, COL(o->c1, o->c2));
                    C2D_DrawRectSolid(u->x - w / 2 + k * w - 4, u->y - 6, 0.45f, 8, 12, COL(1, 4));
                    if (selected) draw_frame(u->x - w / 2 - 4, u->y - 9, w + 8, 18, selcol);   /* inside 320 px */
                }
                continue;
            }

            if (streq(u->className, "ControlIcon")) {   /* controls menu: button of each action */
                /* the tutorial icons of the level ("InGame") and the undo tooltip are drawn by
                   draw_level() / draw_rules_and_touch(): in the pause menu they ended up here */
                if (streq(u->strings[BUTTONID], "InGame") || streq(u->strings[BUTTONID], "UndoTooltip")) continue;
                draw_control_icon(u->strings[BUTTONNAME], (float)u->x, (float)u->y, 16, 16);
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

/* undo/restart tooltip (undotooltip() in menu.c). Created in game-screen coordinates (screenw =
   320, top centre). It used to be drawn on top of the level; now it goes on the bottom screen,
   right above the undo/restart touch buttons it refers to (same 320 px width, moved down by
   TOOLTIP_DY), so it never covers the level. Icons via draw_control_icon(), the "undo"/"restart"
   words are the customsprites button_undo_0 / button_restart_0, scaled like the 16 px tiles. */
#define TOOLTIP_Y  (BUTTONS_Y - 16)       /* centre line of the tooltip on the bottom screen */

static bool undotooltip_shown(void) { return VI(generaldata2, UNDOTOOLTIP) == 1; }

static void draw_undotooltip(void) {
    int wobble = sprites_wobble_frame();
    float dy = TOOLTIP_Y - BASE_TILE * 0.8f;   /* undotooltip() puts it at y = tilesize * 0.8 */
    for (int id = host_first(); id; id = host_next(id)) {
        Unit *u = MF_getunit(id);
        if (!u->visible || !streq(u->strings[2], "UndoTooltip")) continue;
        if (streq(u->className, "ControlIcon")) {
            draw_control_icon(u->strings[BUTTONNAME], (float)u->x, (float)u->y + dy, 16, 16);
        } else if (streq(u->className, "customsprite") && u->strings[CUSTOMSPRITE_NAME][0]) {
            char name[USTRLEN + 8];
            snprintf(name, sizeof name, "%s_%d", u->strings[CUSTOMSPRITE_NAME], wobble);
            const C2D_Image *img = sprite_named(name, u->flags[CUSTOMSPRITE_ROOT] ? true : false);
            HostObj *o = host_obj(id);
            float sc = BASE_TILE / 24.0f;
            /* XPOS/YPOS: centre of the word, 1.6 tiles right of its button */
            if (img) sprites_draw(img, (float)u->values[XPOS], (float)u->values[YPOS] + dy, sc, COL(o->c1, o->c2), 0.9f);
        }
    }
}

/* Menus: the top screen was black. It shows the title of the PC version (objects Title_*:
   the level scene of Title_background and "BABA IS YOU" in 36x120 letters that wobble; from
   tools/extract_images.py), unless a menu uses the top screen itself (the save slots). */
static void draw_title(void) {
    for (int id = host_first(); id; id = host_next(id)) {
        HostObj *o = host_obj(id);
        if (o->top && o->u.visible) return;             /* the top screen is in use */
    }
    const C2D_Image *bg = sprite_ui("title_background");
    if (bg) {
        float k = TOP_H / (float)bg->subtex->height;    /* 432 -> 240, the sides are cut */
        C2D_DrawImageAt(*bg, (TOP_W - bg->subtex->width * k) * 0.5f + stereo_shift(-1.5f), 0, 0.1f, NULL, k, k);
        C2D_DrawRectSolid(0, 0, 0.15f, TOP_W, TOP_H, C2D_Color32(0, 0, 0, 90));   /* letters stand out */
    }
    static const char word[] = "baba is you";
    const float adv = 34, gap = 20;
    float x = (TOP_W - (9 * adv + 2 * gap)) * 0.5f + adv * 0.5f;
    int wobble = sprites_wobble_frame();
    for (const char *p = word; *p; p++) {
        if (*p == ' ') { x += gap; continue; }
        char name[16];
        snprintf(name, sizeof name, "title_%c_%d", *p, (wobble - 1) % 3);
        const C2D_Image *img = sprite_ui(name);
        bool is = (p - word) >= 5 && (p - word) <= 6;    /* "is" white, "baba" and "you" pink */
        if (img) sprites_draw(img, x + stereo_shift(1.0f), TOP_H * 0.5f, 1, is ? COL(0, 3) : COL(4, 1), 0.5f);
        x += adv;
    }
}

void render_frame(void) {
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_TextBufClear(tbuf);

    sprites_tick();                           /* wobble: one step per frame, whatever draws it */
    bool seq = sequences_active(), full = sequences_fullscreen();

    float slider = osGet3DSliderState();
    int eyes = slider > 0.01f ? 2 : 1;
    stereo_k = slider * 3.0f;
    for (int e = 0; e < eyes; e++) {
        eye_sign = eyes == 1 ? 0 : (e == 0 ? 1.0f : -1.0f);
        second_eye = e == 1;
        C3D_RenderTarget *t = e == 0 ? top : top_right;
        C2D_TargetClear(t, COL(0, 4));
        C2D_SceneBegin(t);
        if (seq || in_game() || (menu.count > 0 && streq(menu.data[0], "pause"))) {
            draw_level();
            sequences_draw_top();             /* intro flowers, ending objects, credits roll */
            if (!seq && !in_game()) draw_pause_rules();   /* pause menu: rules over the dimmed level */
        } else {
            draw_title();                     /* if the menu leaves the top screen free */
            draw_ui(true);                    /* menus: top-screen elements (e.g. save slots) */
        }
        transition_draw();
    }
    eye_sign = 0;
    second_eye = false;

    C2D_TargetClear(bot, COL(0, 4));
    C2D_SceneBegin(bot);
    if (full) { /* ending / ALL IS DONE: bottom screen left empty */ }
    else if (in_game()) draw_rules_and_touch();
    else {
        draw_ui(false);
        credits_menu_draw();
        const char *warn = audio_warning();
        if (warn[0] && menu.count > 0 && streq(menu.data[0], "main"))
            text(warn, BOT_W * 0.5f, BOT_H - 16, 0.42f, COL(2, 2), true);
    }

    C3D_FrameEnd(0);
}