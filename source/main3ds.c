#include <stdio.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#include "platform3ds.h"

bool host_won, host_bonus, host_restart_req, host_end;
char host_newclear[USTRLEN], host_mapclear[USTRLEN];
bool show_rules = true;
static FILE *logfile;
static bool log_dirty;

void host_log(const char *s) {
    if (logfile) { fputs(s, logfile); fputc('\n', logfile); log_dirty = true; }
}

/* once per frame: without it the lines stayed in the buffer and were lost when the emulator
   or the console was closed without going through the end of main() (log.txt stayed empty) */
static void log_flush(void) {
    if (log_dirty && logfile) { fflush(logfile); log_dirty = false; }
}

bool in_game(void) { return menu.count > 0 && streq(menu.data[0], "ingame"); }

/* Fits the level on the top screen. Menus use tilesize directly on the bottom screen. */
void layout_level(void) {
    double tm = fmin(TOP_W / (double)(roomsizex * BASE_TILE), TOP_H / (double)(roomsizey * BASE_TILE));
    spritedata->values[TILEMULT] = tm;
    spritedata->values[SPRITEMULT] = 1;
    generaldata2->values[ZOOM] = 1;
    Xoffset = (TOP_W - roomsizex * BASE_TILE * tm) * 0.5;
    Yoffset = (TOP_H - roomsizey * BASE_TILE * tm) * 0.5;
    map_resize(roomsizex, roomsizey);
    render_snap_view();
}

static void settings_default(const char *group, const char *key, const char *value) {
    if (!MF_read("settings", group, key)[0]) MF_store("settings", group, key, value);
}

static void settings_defaults(void) {
    MF_setfile("settings", "settings.txt");
    settings_default("settings", "music", "100");
    settings_default("settings", "sound", "100");
    settings_default("settings", "delay", "12");
    settings_default("settings", "grid", "0");
    settings_default("settings", "wobble", "0");
    settings_default("settings", "contrast", "0");
    settings_default("settings", "restartask", "0");
    settings_default("settings", "zoom", "1");

    /* button ids as reported by MF_gamepadprofilename(): 0=a 1=b 2=x 3=y 4=start 5=back 7=L 8=R.
       These only drive the button icons the game draws; the real mapping is BTN_* */
    settings_default("gamepad", "move", "dpad");
    settings_default("gamepad", "idle", "0");
    settings_default("gamepad", "undo", "1");
    settings_default("gamepad", "undo2", "7");
    settings_default("gamepad", "restart", "3");
    settings_default("gamepad", "confirm", "0");
    settings_default("gamepad", "pause", "4");
    storage_flush();
}

void game_boot(void) {
    int gd = MF_specialcreate("Generaldata");
    int gd2 = MF_specialcreate("Generaldata2");
    int sd = MF_specialcreate("Spritedata");
    int ed = MF_specialcreate("Editor");
    int ed2 = MF_specialcreate("Editor2");

    /* tile map is handled by objects3ds.c; 33x18 is the default room size */
    init(0, 33, 18, BASE_TILE, 0, 0, gd, gd2, sd, BOT_W, BOT_H);

    snprintf(generaldata->strings[WORLD], USTRLEN, "baba");
    snprintf(generaldata->strings[BUILD], USTRLEN, "n");       /* console profile of the original scripts */
    snprintf(generaldata->strings[LANG], USTRLEN, "en");

    MF_setfile("lang", "lang_en.txt");
    MF_setfile("world", "Data/Worlds/baba/world_data.txt");
    settings_defaults();

    worldinit();
    layout_level();
    setupmenu(ed, ed2);
    changemenu("main");
    audio_music("menu");   /* title music: name assumed, silent if the file is missing */
}

void slot_start(int slot) {
    char file[16];
    generaldata2->values[SAVESLOT] = slot;
    snprintf(file, sizeof file, "%dba.ba", slot);
    MF_setfile("save", file);

    objects_clear_ui();
    menu_init("ingame");
    snprintf(editor->strings[MENU], USTRLEN, "ingame");

    sl_free(&leveltree);
    sl_free(&leveltree_id);
    host_newclear[0] = host_mapclear[0] = 0;
    generaldata->strings[CURRLEVEL][0] = 0;
    firstlevel();

    /* Continuing a slot (first level already cleared): firstlevel() sets CURRLEVEL to the start map
       but, as in Lua, leaves the level tree empty, because the MMF restored it from the save.
       Without a root, winning a level or "return to map" had no parent to go back to. */
    if (leveltree.count == 0 && generaldata->strings[CURRLEVEL][0]) {
        char start[USTRLEN], prev[USTRLEN];
        snprintf(start, sizeof start, "%s", generaldata->strings[CURRLEVEL]);
        snprintf(prev, sizeof prev, "%s", MF_read("save", generaldata->strings[WORLD], "Previous"));
        sublevel(start, 0, 0);
        snprintf(generaldata2->strings[PREVIOUSLEVEL], USTRLEN, "%s", prev);   /* cursor on the last level played */
    }
    level_load(generaldata->strings[CURRLEVEL]);
}

void game_to_main(void) {
    storage_flush();
    clearunits();
    objects_clear_ui();
    menu_init("intro");
    changemenu("main");
    audio_music("menu");
}

/* --- turn resolution ---
   In the original, the MMF event sheet ran these steps after command(); they are not in the Lua
   scripts, so this order is a reconstruction (movement -> interactions -> level rules -> undo frame).
   block(true) is the reduced pass (destruction + WIN only, no MORE/MAKE/DONE/HIDE): after FALL it
   resolves what the falling objects landed on in the same turn (falling onto a flag wins, onto
   lava/skull destroys), instead of waiting for the next input. */
void MF_update(void) {
    block(false);
    fallblock(NULL);
    block(true);
    levelblock();
    u64 t0 = svcGetSystemTick();
    code();
    /* Old 3DS: how long rule parsing takes in levels with many words. Logged only when slow
       (> 8 ms, half a frame), with the number of rules, to find the levels worth optimising. */
    double ms = (double)(svcGetSystemTick() - t0) / (SYSCLOCK_ARM11 / 1000.0);
    if (ms > 8) babalog("DIAG slow code(): %.1f ms, %d rules, %d units, level %s", ms, features.count, units.count, generaldata->strings[CURRLEVEL]);
    levelconversion_check();   /* LEVEL IS X: saves the conversion and asks game_turn() to go up */
    findplayer();
    updateeffecthistory();
    checkturnsound();
    /* audio: play generaldata2->strings[TURNSOUND] / [REMOVALSOUND] here */
    newundo();   /* closes this turn's undo frame; undo() replays undobuffer[2] */
}

/* MF_levelconversion(): "LEVEL IS X" formed. dolevelconversions() has already saved the conversion
   and called uplevel(); the original MMF then moved to the parent map. Done in game_turn(). */
static bool host_levelconvert;
void MF_levelconversion(void) { host_levelconvert = true; }

/* safety net: never leave the player in a level without a parent (empty level tree) */
static void ensure_parent(const char *fromlevel, const char *why) {
    if (generaldata->strings[CURRLEVEL][0]) return;
    char start[USTRLEN];
    snprintf(start, sizeof start, "%s", MF_read("world", "general", "start"));
    babalog("DIAG %s: empty level tree, back to %s", why, start);
    sublevel(start, 0, 0);
    snprintf(generaldata2->strings[PREVIOUSLEVEL], USTRLEN, "%s", fromlevel);   /* cursor on that level */
}

void game_turn(int keyid) {
    static const char *names[] = { "right", "up", "left", "down", "idle" };
    if (VI(generaldata, IGNORE) == 1) return;

    /* the level being played: a level conversion changes CURRLEVEL during the turn */
    char playing[USTRLEN];
    snprintf(playing, sizeof playing, "%s", generaldata->strings[CURRLEVEL]);

    generaldata2->strings[TURNSOUND][0] = 0;
    generaldata2->strings[REMOVALSOUND][0] = 0;
    smallclear();

    /* CONVERTED is a per-turn flag: convert() skips flagged units, and units created by a
       conversion are born flagged (so they do not convert again in the same pass). The scripts
       never clear it, the MMF engine did: without this an object that came from a conversion
       (or was undone back) could never be converted again, e.g. X IS Y after breaking X IS X
       in "changeless" (the lake, level 9). */
    for (int i = 0; i < units.count; i++) units.items[i]->flags[CONVERTED] = false;

    command(keyid, names[keyid], 1);   /* movecommand() + MF_update() */
    animate();   /* next frame of animated objects (tiling 2-4): the MMF called it after newundo() */
    objects_gc();
    audio_turn_sounds();

    /* BONUS collected: counted once per level in <world>_bonus (key = level file, as the prize/clears
       groups use "total"). Saved immediately, so a later undo or restart doesn't take it back.
       <world>_bonus.total is read by gates (gate type 3) and by the pause menu. */
    if (host_bonus) {
        host_bonus = false;
        const char *world = generaldata->strings[WORLD];
        char grp[USTRLEN], v[16];
        snprintf(grp, sizeof grp, "%s_bonus", world);
        if (atoi(MF_read("save", grp, playing)) != 1) {
            MF_store("save", grp, playing, "1");
            snprintf(v, sizeof v, "%d", atoi(MF_read("save", grp, "total")) + 1);
            MF_store("save", grp, "total", v);
            storage_flush();
            babalog("DIAG bonus %s, total %s", playing, v);
        }
    }

    /* LEVEL IS X: back to the parent map, where the level's icon is converted
       (apply_saved_conversions() in level_load). Takes priority over a win in the same turn:
       CURRLEVEL is already the parent, so the win would be saved on the wrong level. */
    if (host_levelconvert) {
        host_levelconvert = false;
        host_won = false;
        babalog("DIAG levelconversion %s -> %s", playing, generaldata->strings[CURRLEVEL]);
        ensure_parent(playing, "levelconversion");
        storage_flush();
        transition_level(generaldata->strings[CURRLEVEL]);
        return;
    }

    if (host_won) {
        host_won = false;
        const char *world = generaldata->strings[WORLD];
        char level[USTRLEN], cp[USTRLEN];
        snprintf(level, sizeof level, "%s", generaldata->strings[CURRLEVEL]);
        snprintf(cp, sizeof cp, "%s", MF_read("level", "general", "customparent"));

        if (atoi(MF_read("save", world, level)) < 3) {     /* first clear: +1 prize, unlock animation */
            char grp[USTRLEN], v[16];
            snprintf(grp, sizeof grp, "%s_prize", world);
            snprintf(v, sizeof v, "%d", atoi(MF_read("save", grp, "total")) + 1);
            MF_store("save", grp, "total", v);
            snprintf(host_newclear, sizeof host_newclear, "%s", level);
        }
        MF_store("save", world, level, "3");

        if (cp[0]) handlecustomparent(cp);
        else uplevel();

        ensure_parent(level, "win");
        storage_flush();
        transition_level(generaldata->strings[CURRLEVEL]);
    }
}

void game_undo(void) {
    if (VI(generaldata, IGNORE) == 1) return;
    undo();
    updatecode = 1;
    code();
    statusblock(NULL, true);
    findplayer();
    animate();   /* as after a move: the MMF undo event ended with animate() too */
    objects_gc();
}

void game_restart(bool force) {
    if (!force && atoi(MF_read("settings", "settings", "restartask")) == 0) {
        submenu("restartconfirm");
        return;
    }
    level_load(generaldata->strings[CURRLEVEL]);
}

/* Undo/restart tooltip. From the MMF events in the executable (generaldata2 values):
   UNDOTOOLTIPTIMER goes back to 0 while playing with a YOU (MODE 0, NOPLAYER 0) and counts the
   ticks without one; at exactly 160 (~2.7 s) UNDOTOOLTIP = 1 and undotooltip(1) shows the undo
   and restart buttons; when the timer drops below 160 again (a YOU is back, e.g. after undo)
   undotooltip(0) removes them. */
static void undotooltip_update(void) {
    double *t = &generaldata2->values[UNDOTOOLTIPTIMER];
    /* maps (leveltype 1) have no YOU, only the cursor: never count there. The MMF event also
       compared a string (not decoded) before counting, most likely this same check. */
    bool map = VI(editor, LEVELTYPE) == 1;
    if (map || (VI(generaldata, MODE) == 0 && VI(generaldata2, NOPLAYER) == 0)) *t = 0;
    else if (VI(generaldata2, NOPLAYER) == 1 && *t < 1000) *t += 1;

    if ((int)*t == 160 && VI(generaldata2, UNDOTOOLTIP) != 1) {
        generaldata2->values[UNDOTOOLTIP] = 1;
        undotooltip(1);
    } else if (*t < 160 && VI(generaldata2, UNDOTOOLTIP) == 1) {
        generaldata2->values[UNDOTOOLTIP] = 0;
        undotooltip(0);
    }
}

/* ---- safe saving ----
   HOME (suspend): the hook runs on the main thread inside aptMainLoop(), so the SD is written
   there and then. Lid closed (sleep): the notification may come from another thread, so it only
   raises a flag and the main loop writes on the next frame. Plus a write every minute: the play
   time changes every second and was only written at the end of a level. */
static aptHookCookie apt_cookie;
static volatile bool flush_requested;

static void apt_hook(APT_HookType hook, void *param) {
    (void)param;
    if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONEXIT) storage_flush();
    else if (hook == APTHOOK_ONSLEEP) flush_requested = true;
}

static void periodic_flush(void) {
    static int frames;
    if (flush_requested || ++frames >= 60 * 60) {
        flush_requested = false;
        frames = 0;
        storage_flush();
    }
}

/* play time in seconds, as the original engine did (save group = world, key "time") */
static void track_playtime(void) {
    static int frames;
    if (!in_game() || ++frames < 60) return;
    frames = 0;
    const char *world = generaldata->strings[WORLD];
    char v[16];
    snprintf(v, sizeof v, "%d", atoi(MF_read("save", world, "time")) + 1);
    MF_store("save", world, "time", v);
}

int main(void) {
    gfxInitDefault();
    osSetSpeedupEnable(true);   /* New 3DS: 804 MHz and the extra cache; no effect on the old models */
    romfsInit();
    mkdir("sdmc:/3ds", 0777);
    mkdir(SAVE_DIR, 0777);
    logfile = fopen(SAVE_DIR "/log.txt", "w");

    storage_init();
    aptHook(&apt_cookie, apt_hook, NULL);
    render_init();
    audio_init();
    game_boot();

    while (aptMainLoop()) {
        hidScanInput();
        input_update();
        track_playtime();
        periodic_flush();
        audio_update();
        map_anim_update();
        transition_update();
        sequences_update();
        if (in_game()) {                 /* frozen while the pause menu is open */
            particles_effects();
            particles_update();
            levelparticles_update();
            positions_update();
            undotooltip_update();
        }
        objects_gc();
        render_frame();
        log_flush();
    }

    storage_flush();
    aptUnhook(&apt_cookie);
    audio_exit();
    render_exit();
    if (logfile) fclose(logfile);
    romfsExit();
    gfxExit();
    return 0;
}