/* metadata.c */
#include <stdio.h>
#include "baba.h"

void getmetadata(Unit *unit) {
    const char *realname = unit->className;
    if (streq(realname, "level") || streq(realname, "path") || streq(realname, "specialobject")) return;

    TileData *data = sm_get(&tileslist, realname);
    if (!data) { babalog("No metadata found for %s!", realname); return; }

    const char *name = data->name[0] ? data->name : "error";
    snprintf(unit->strings[UNITNAME], STRLEN, "%s", name);
    snprintf(unit->strings[NAME], STRLEN, "%s", strncmp(name, "text_", 5) == 0 ? name + 5 : name);
    snprintf(unit->strings[UNITTYPE], STRLEN, "%s", data->unittype[0] ? data->unittype : "object");

    unit->values[TILING] = data->tiling == UNSET_INT ? -1 : data->tiling;
    unit->values[TYPE]   = data->type   == UNSET_INT ? 0  : data->type;
    unit->values[ZLAYER] = data->layer  == UNSET_INT ? 10 : data->layer;
}