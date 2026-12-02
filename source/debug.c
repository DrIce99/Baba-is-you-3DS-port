#include <stdio.h>
#include <string.h>
#include "baba.h"

bool ruledebug = false;

void listrules(void) {
    babalog("Units: %d; Rules: %d; Code: %d; Map: %d", units.count, features.count, codeunits.count, mapcells());
    MF_print("Listing the rules:");

    for (int i = 0; i < features.count; i++) {
        Rule *r = features.items[i];
        char text[USTRLEN * 2];
        size_t L = (size_t)snprintf(text, sizeof text, "%s %s %s ", r->base.target, r->base.verb, r->base.effect);

        for (int a = 0; a < r->conds.count && L < sizeof text; a++) {
            L += (size_t)snprintf(text + L, sizeof text - L, "%s ", r->conds.items[a].name);
            for (int c = 0; c < r->conds.items[a].params.count && L < sizeof text; c++)
                L += (size_t)snprintf(text + L, sizeof text - L, "%s ", r->conds.items[a].params.data[c]);
        }
        MF_print(text);
    }

    for (int i = 0; i < leveltree.count; i++) {
        char msg[USTRLEN * 2];
        snprintf(msg, sizeof msg, "%s, %s", leveltree.data[i], i < leveltree_id.count ? leveltree_id.data[i] : "nil");
        MF_alert(msg);
    }

    updatecode = 1;
    code();
}

/* The Lua version walked the global table _G, which has no C equivalent.
   Main structure sizes are reported instead. */
void editordebug(void) {
    babalog("units %d, features %d, featureindex %d, unitlists %d, objectlist %d, changes %d",
            units.count, features.count, featureindex.count, unitlists.count, objectlist.count, changes.count);
}

void restore(void) {
    clearunits();
    IntList all = {0};
    MF_getunits(&all);
    for (int i = 0; i < all.count; i++) addunit(all.data[i]);
    il_free(&all);
    updatecode = 1;
    code();
}

void debugfunction(void) {
    if (ruledebug) {
        ruledebug = false;
        timedmessage("rule debugging disabled - timer on");
        MF_debugmode(0);
    } else {
        ruledebug = true;
        timedmessage("rule debugging enabled - timer off");
        MF_debugmode(1);
    }

    SMIter it = sm_iter(&changes);
    const char *cls;
    void *val;
    while (sm_next(&it, &cls, &val)) {
        ChangeData *c = val;
        char text[USTRLEN] = "";
        struct { const char *f; bool set; } f[] = {
            { "name", c->name[0] }, { "image", c->image[0] }, { "colour", c->colour[0] },
            { "tiling", c->tiling[0] }, { "type", c->type[0] }, { "unittype", c->unittype[0] },
            { "activecolour", c->activecolour[0] }, { "root", c->root >= 0 }, { "layer", c->layer[0] },
        };
        for (size_t k = 0; k < sizeof f / sizeof f[0]; k++)
            if (f[k].set) {
                size_t L = strlen(text);
                snprintf(text + L, sizeof text - L, "%s, ", f[k].f);
            }

        TileData *td = sm_get(&tileslist, cls);
        char msg[USTRLEN * 2];
        snprintf(msg, sizeof msg, "Changes for %s: %s", td ? td->name : "", text);
        MF_alert(msg);
    }
}

void timedmessage(const char *text) {
    writetext(text, -1, tilesize * 0.5, tilesize * 0.75, "timedmessage", false, 3, true, NULL, 0);
}