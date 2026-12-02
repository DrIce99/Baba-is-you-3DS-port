#include <string.h>
#include "platform3ds.h"

static u32 repeat_mask;
static int repeat_timer;

static int repeat_delay(void) {
    int d = atoi(MF_read("settings", "settings", "delay"));
    return d < 7 ? 7 : (d > 20 ? 20 : d);
}

/* true on the first frame, then after an initial pause, then every `delay` frames */
static bool fire(u32 mask, u32 down, u32 held) {
    if (down & mask) {
        repeat_mask = mask;
        repeat_timer = repeat_delay() + 8;
        return true;
    }
    if ((held & mask) && repeat_mask == mask) {
        if (--repeat_timer <= 0) {
            repeat_timer = repeat_delay();
            return true;
        }
    }
    return false;
}

static const char *const TOUCH_LABELS[] = { "undo", "restart", "menu" };

void touch_buttons_game(int *n, const char *const **labels) {
    *n = 3;
    *labels = TOUCH_LABELS;
}

/* bottom-screen touch buttons during play: three 100x40 boxes along the bottom edge */
static int touch_hit(const touchPosition *tp) {
    if (tp->py < BOT_H - 44) return -1;
    int i = (tp->px - 6) / 104;
    return (i >= 0 && i < 3) ? i : -1;
}

static void game_input(u32 down, u32 held, const touchPosition *tp) {
    if (down & BTN_PAUSE) { submenu("pause"); return; }
    if (down & BTN_RULES) show_rules = !show_rules;
    if (down & BTN_ZOOM) zoom_toggle();

    int touched = (down & KEY_TOUCH) ? touch_hit(tp) : -1;

    /* dragging the stylus above the buttons scrolls the rules panel */
    static int drag_y = -1;
    if ((held & KEY_TOUCH) && tp->py < BOT_H - 44) {
        if (!(down & KEY_TOUCH) && drag_y >= 0) rules_scroll_by((float)(drag_y - tp->py));
        drag_y = tp->py;
    } else drag_y = -1;
    if (touched == 2) { submenu("pause"); return; }

    /* map unlock / gate animation in progress: only the pause menu is allowed */
    if (VI(generaldata, IGNORE) == 1) return;

    if (touched == 0) { game_undo(); return; }
    if (touched == 1) { game_restart(false); return; }

    if ((down & BTN_IDLE) && map_enter()) return;   /* A on a map enters the level */
    if (down & BTN_RESTART) { game_restart(false); return; }
    if (fire(BTN_UNDO, down, held)) { game_undo(); return; }

    if (fire(DIR_RIGHT, down, held)) game_turn(K_RIGHT);
    else if (fire(DIR_UP, down, held)) game_turn(K_UP);
    else if (fire(DIR_LEFT, down, held)) game_turn(K_LEFT);
    else if (fire(DIR_DOWN, down, held)) game_turn(K_DOWN);
    else if (fire(BTN_IDLE, down, held)) game_turn(K_IDLE);

    if (host_restart_req) {
        host_restart_req = false;
        game_restart(false);
    }
}

void input_update(void) {
    u32 down = hidKeysDown(), held = hidKeysHeld();
    touchPosition tp;
    hidTouchRead(&tp);

    if (transition_active()) return;    /* level changing behind the blobs */
    if (sequences_active()) return;     /* intro / ending: they read the buttons they need */
    if (in_game()) game_input(down, held, &tp);
    else menu3ds_update(down, held, &tp);
}