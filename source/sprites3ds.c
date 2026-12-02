#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include "platform3ds.h"

typedef struct { C3D_Tex tex; Tex3DS_SubTexture sub; C2D_Image img; } SpriteTex;

static StrMap cache;                 /* file path -> SpriteTex* (or MISSING) */
static SpriteTex missing_mark;
#define MISSING (&missing_mark)

/* palette loaded from a .pal file: colour (c1, c2) = pixel (x = c1, y = c2) */
#define PAL_MAX 16
static unsigned char pal_rgb[PAL_MAX * PAL_MAX * 3];
static int pal_w, pal_h;
static bool pal_ok;

/* fallback if no .pal can be read (approximation of default.png) */
static const u32 FALLBACK[7][5] = {
    { 0x080808, 0x737373, 0xC3C3C3, 0xFFFFFF, 0x15181F },
    { 0x242424, 0x293141, 0x3E7688, 0x5F9DD1, 0x83C8E5 },
    { 0x421910, 0x82261C, 0xE5533B, 0xE49950, 0xEDE285 },
    { 0x3F2752, 0x603D73, 0x8E5E9C, 0xD9A6E3, 0xE6C8EE },
    { 0x682E4C, 0xD9396A, 0xEB91CA, 0xF2C0DA, 0xF7E0EC },
    { 0x303824, 0x4B5C1C, 0x5C8339, 0xA5B13F, 0xC9D49B },
    { 0x503F24, 0x90673E, 0xC29E46, 0xE0CFB0, 0xF0E6D2 },
};

static int frame_counter;

/* ======================= palette ======================= */
static bool palette_read(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;

    unsigned char hdr[8];
    bool ok = fread(hdr, 1, 8, fp) == 8 && memcmp(hdr, "PAL1", 4) == 0;
    if (ok) {
        pal_w = hdr[4] | (hdr[5] << 8);
        pal_h = hdr[6] | (hdr[7] << 8);
        ok = pal_w > 0 && pal_h > 0 && pal_w <= PAL_MAX && pal_h <= PAL_MAX &&
             fread(pal_rgb, 3, (size_t)(pal_w * pal_h), fp) == (size_t)(pal_w * pal_h);
    }
    fclose(fp);
    pal_ok = ok;
    return ok;
}

/* palette=default.png in the .ld; paletteroot=1 -> Data/Palettes, otherwise the world folder first */
static void palette_load(const char *file, bool root) {
    char base[USTRLEN], path[USTRLEN * 2];
    snprintf(base, sizeof base, "%s", file[0] ? file : "default.png");
    char *dot = strrchr(base, '.');
    if (dot) *dot = 0;

    if (!root) {
        snprintf(path, sizeof path, ROMFS_DIR "Data/Worlds/%s/Palettes/%s.pal", generaldata->strings[WORLD], base);
        if (palette_read(path)) return;
    }
    snprintf(path, sizeof path, ROMFS_DIR "Data/Palettes/%s.pal", base);
    if (palette_read(path)) return;
    snprintf(path, sizeof path, ROMFS_DIR "Data/Palettes/default.pal");
    palette_read(path);
}

u32 sprites_colour(int c1, int c2) {
    if (pal_ok && c1 >= 0 && c2 >= 0 && c1 < pal_w && c2 < pal_h) {
        const unsigned char *p = &pal_rgb[(c2 * pal_w + c1) * 3];
        return C2D_Color32(p[0], p[1], p[2], 255);
    }
    if (c1 < 0 || c1 > 6 || c2 < 0 || c2 > 4) return C2D_Color32(255, 0, 255, 255);
    u32 v = FALLBACK[c1][c2];
    return C2D_Color32((v >> 16) & 255, (v >> 8) & 255, v & 255, 255);
}

/* ======================= .spr textures ======================= */
static SpriteTex *spr_load(const char *path) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;

    unsigned char h[20];
    if (fread(h, 1, 20, fp) != 20 || memcmp(h, "SPR1", 4) != 0) { fclose(fp); return NULL; }

    unsigned w  = h[4] | (h[5] << 8), hh = h[6] | (h[7] << 8);
    unsigned tw = h[8] | (h[9] << 8), th = h[10] | (h[11] << 8);
    unsigned fmt = h[12];
    unsigned csize = h[16] | (h[17] << 8) | (h[18] << 16) | ((unsigned)h[19] << 24);
    if (fmt != 0 || tw < 8 || th < 8 || tw > 1024 || th > 1024) { fclose(fp); return NULL; }

    unsigned char *comp = malloc(csize);
    bool ok = comp && fread(comp, 1, csize, fp) == csize;
    fclose(fp);
    if (!ok) { free(comp); return NULL; }

    SpriteTex *s = calloc(1, sizeof *s);
    if (!C3D_TexInit(&s->tex, (u16)tw, (u16)th, GPU_RGBA8)) { free(comp); free(s); return NULL; }

    uLongf dlen = (uLongf)tw * th * 4;
    if (uncompress((Bytef *)s->tex.data, &dlen, comp, csize) != Z_OK) {
        free(comp);
        C3D_TexDelete(&s->tex);
        free(s);
        return NULL;
    }
    free(comp);

    C3D_TexFlush(&s->tex);                           /* make the CPU-written data visible to the GPU */
    C3D_TexSetFilter(&s->tex, GPU_NEAREST, GPU_NEAREST);
    C3D_TexSetWrap(&s->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);

    s->sub.width = (u16)w;
    s->sub.height = (u16)hh;
    s->sub.left = 0.0f;
    s->sub.top = 1.0f;
    s->sub.right = w / (float)tw;
    s->sub.bottom = 1.0f - hh / (float)th;
    s->img.tex = &s->tex;
    s->img.subtex = &s->sub;
    return s;
}

static SpriteTex *get_sprite(const char *name, bool root, int frame, int wobble) {
    char path[USTRLEN * 2];
    if (root) snprintf(path, sizeof path, ROMFS_DIR "Data/Sprites/%s_%d_%d.spr", name, frame, wobble);
    else snprintf(path, sizeof path, ROMFS_DIR "Data/Worlds/%s/Sprites/%s_%d_%d.spr",
                  generaldata->strings[WORLD], name, frame, wobble);

    SpriteTex *s = sm_get(&cache, path);
    if (s) return s == MISSING ? NULL : s;

    s = spr_load(path);
    sm_set(&cache, path, s ? s : MISSING);          /* remember missing files too: no retry every frame */
    return s;
}

/* UI sprites stored as "<name>.spr" (no frame/wobble suffix): default_1..3 (level icon blob),
   icon (dot), icon_lake_1 ... (map icons listed in [icons] of the .ld) */
const C2D_Image *sprite_named(const char *name, bool root) {
    char path[USTRLEN * 2];
    if (root) snprintf(path, sizeof path, ROMFS_DIR "Data/Sprites/%s.spr", name);
    else snprintf(path, sizeof path, ROMFS_DIR "Data/Worlds/%s/Sprites/%s.spr", generaldata->strings[WORLD], name);

    SpriteTex *s = sm_get(&cache, path);
    if (!s) {
        s = spr_load(path);
        sm_set(&cache, path, s ? s : MISSING);
    }
    if (s == MISSING && !root) return sprite_named(name, true);   /* world folder first, then root */
    return s == MISSING ? NULL : &s->img;
}

/* Game font: Data/Font/<hex>.spr, extracted from Assets.dat by tools/extract_font.py.
   Kept apart from the level cache (never freed): 61 small glyphs. Uppercase only, as in the
   original: lowercase uses the same glyphs. NULL if the character has no glyph. */
const C2D_Image *sprite_glyph(unsigned char c) {
    static SpriteTex *glyphs[256];
    static bool tried[256];
    if (c >= 'a' && c <= 'z') c = (unsigned char)(c - 'a' + 'A');
    else if (c >= 0xE0 && c <= 0xFE && c != 0xF7) c = (unsigned char)(c - 0x20);   /* Latin-1: ä -> Ä */
    else if (c == 0x9A) c = 0x8A;                                                   /* cp1252: š -> Š */
    if (!tried[c]) {
        char path[64];
        snprintf(path, sizeof path, ROMFS_DIR "Data/Font/%02x.spr", c);
        glyphs[c] = spr_load(path);
        tried[c] = true;
    }
    return glyphs[c] ? &glyphs[c]->img : NULL;
}

/* Level backgrounds ([images] of the .ld, MF_loadbackimage): Data/Worlds/<world>/Images/
   <name>_<wobble>.spr, 792x432 for a 33x18 room of 24 px tiles, already coloured. In the level
   cache: freed at the next level change (each one is a 1024x512 texture, 2 MB). */
const C2D_Image *sprite_image(const char *name, int wobble) {
    char path[USTRLEN * 2];
    snprintf(path, sizeof path, ROMFS_DIR "Data/Worlds/%s/Images/%s_%d.spr", generaldata->strings[WORLD], name, wobble);
    SpriteTex *s = sm_get(&cache, path);
    if (!s) {
        s = spr_load(path);
        sm_set(&cache, path, s ? s : MISSING);
    }
    if (s == MISSING && wobble != 1) return sprite_image(name, 1);
    return s == MISSING ? NULL : &s->img;
}

/* Interface sprites extracted from Assets.dat (Data/UI/<name>.spr, tools/extract_images.py),
   e.g. blocked_1..3. Few and small: kept for the whole session like the glyphs. */
const C2D_Image *sprite_ui(const char *name) {
    static StrMap uicache;
    char path[USTRLEN * 2];
    snprintf(path, sizeof path, ROMFS_DIR "Data/UI/%s.spr", name);
    SpriteTex *s = sm_get(&uicache, path);
    if (!s) {
        s = spr_load(path);
        sm_set(&uicache, path, s ? s : MISSING);
    }
    return s == MISSING ? NULL : &s->img;
}

static void free_sprite(void *p) {
    SpriteTex *s = p;
    if (!s || s == MISSING) return;
    C3D_TexDelete(&s->tex);
    free(s);
}

/* ======================= public API ======================= */
void sprites_init(void) {
    palette_load("default.png", true);
}

/* called by level_load(): frees the previous level's textures and loads its palette */
void sprites_new_level(void) {
    sm_clear(&cache, free_sprite);

    bool forcedefault = atoi(MF_read("settings", "settings", "contrast")) == 1;   /* "force default colours" */
    if (forcedefault) palette_load("default.png", true);
    else palette_load(MF_read("level", "general", "palette"), atoi(MF_read("level", "general", "paletteroot")) == 1);
}

/* once per frame (render_frame): sprites_wobble_frame() used to advance the counter at every
   call, and some frames call it several times, so the wobble ran faster on some screens */
void sprites_tick(void) { frame_counter++; }

int sprites_wobble_frame(void) {
    if (atoi(MF_read("settings", "settings", "wobble")) == 1) return 1;   /* "disable wobble effect" */
    return (frame_counter / 12) % 3 + 1;
}

static int sprite_frame(const Unit *u) {
    int d = VI(u, DIR), v = VI(u, VISUALDIR);
    switch (VI(u, TILING)) {
    case 1:  return u->direction & 15;               /* set by dynamictiling.c */
    case 0:  return d * 8;
    case 2:
    case 3:  return ((d * 8 + v) % 32 + 32) % 32;    /* v = -1 while sleeping */
    case 4:  return (v % 32 + 32) % 32;
    default: return 0;
    }
}

const C2D_Image *sprite_for_unit(const Unit *u, int wobble) {
    TileData *td = sm_get(&tileslist, u->className);
    if (!td) return NULL;

    ChangeData *ch = sm_get(&changes, u->className);
    const char *name = (ch && ch->image[0]) ? ch->image : td->sprite;
    if (!name[0]) return NULL;

    bool root = td->sprite_in_root;
    if (ch && ch->root >= 0) root = ch->root == 1;

    int frame = sprite_frame(u);
    SpriteTex *s = get_sprite(name, root, frame, wobble);
    if (!s && frame != 0) s = get_sprite(name, root, 0, wobble);     /* missing frame: base pose */
    if (!s && wobble != 1) s = get_sprite(name, root, frame, 1);
    return s ? &s->img : NULL;
}

void sprites_draw(const C2D_Image *img, float cx, float cy, float scale, u32 colour, float depth) {
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, colour, 1.0f);
    float w = img->subtex->width * scale, h = img->subtex->height * scale;
    C2D_DrawImageAt(*img, cx - w * 0.5f, cy - h * 0.5f, depth, &tint, scale, scale);
}