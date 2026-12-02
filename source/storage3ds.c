#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform3ds.h"

typedef struct { char path[256]; StrMap groups; bool dirty, writable; } IniFile;   /* group -> StrMap* (key -> char*) */

static StrMap files;                               /* path -> IniFile* */
static IniFile *slot_level, *slot_world, *slot_save, *slot_lang, *slot_settings;

static void resolve(const char *slot, const char *name, char *out, size_t n, bool *writable) {
    *writable = false;
    if (streq(slot, "save") || streq(slot, "settings")) {
        snprintf(out, n, SAVE_DIR "/%s", name);
        *writable = true;
    } else if (streq(slot, "lang") && !strchr(name, '/')) {
        snprintf(out, n, ROMFS_DIR "Data/Languages/%s", name);
    } else {
        snprintf(out, n, ROMFS_DIR "%s", name);       /* "Data/Worlds/..." */
    }
}

static void free_strmap(void *p) { StrMap *m = p; sm_clear(m, free); free(m); }

static void ini_parse(IniFile *f) {
    FILE *fp = fopen(f->path, "r");
    if (!fp && f->writable) {
        /* power lost between removing the old file and renaming the new one (storage_flush):
           the complete new copy is still there as .tmp */
        char tmp[264];
        snprintf(tmp, sizeof tmp, "%s.tmp", f->path);
        fp = fopen(tmp, "r");
    }
    if (!fp) return;
    char line[1024];
    StrMap *group = NULL;

    while (fgets(line, sizeof line, fp)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '[') {
            char *end = strchr(line, ']');
            if (!end) continue;
            *end = 0;
            group = sm_get(&f->groups, line + 1);
            if (!group) { group = calloc(1, sizeof *group); sm_set(&f->groups, line + 1, group); }
        } else if (group) {
            char *eq = strchr(line, '=');
            if (!eq) continue;
            *eq = 0;
            free(sm_remove(group, line));
            sm_set(group, line, xstrdup(eq + 1));
        }
    }
    fclose(fp);
}

static IniFile *open_file(const char *slot, const char *name) {
    char path[256];
    bool writable;
    resolve(slot, name, path, sizeof path, &writable);

    IniFile *f = sm_get(&files, path);
    if (!f) {
        f = calloc(1, sizeof *f);
        snprintf(f->path, sizeof f->path, "%s", path);
        f->writable = writable;
        ini_parse(f);
        sm_set(&files, path, f);
    }
    return f;
}

static IniFile **slot_ptr(const char *slot) {
    if (streq(slot, "level")) return &slot_level;
    if (streq(slot, "world")) return &slot_world;
    if (streq(slot, "save")) return &slot_save;
    if (streq(slot, "lang")) return &slot_lang;
    if (streq(slot, "settings")) return &slot_settings;
    return NULL;
}

void storage_init(void) { memset(&files, 0, sizeof files); }

void MF_setfile(const char *slot, const char *path) {
    IniFile **p = slot_ptr(slot);
    if (p) *p = open_file(slot, path);
}

const char *MF_read(const char *slot, const char *group, const char *key) {
    IniFile **p = slot_ptr(slot);
    if (!p || !*p || !group || !key) return "";
    StrMap *g = sm_get(&(*p)->groups, group);
    const char *v = g ? sm_get(g, key) : NULL;
    return v ? v : "";
}

void MF_store(const char *slot, const char *group, const char *key, const char *value) {
    IniFile **p = slot_ptr(slot);
    if (!p || !*p || !(*p)->writable) return;   /* romfs data is read-only */
    StrMap *g = sm_get(&(*p)->groups, group);
    if (!g) { g = calloc(1, sizeof *g); sm_set(&(*p)->groups, group, g); }
    free(sm_remove(g, key));
    sm_set(g, key, xstrdup(value ? value : ""));
    (*p)->dirty = true;
}

/* SD writes are buffered: flushed at the end of a level, on settings changes and on exit */
void storage_flush(void) {
    SMIter it = sm_iter(&files);
    void *v;
    while (sm_next(&it, NULL, &v)) {
        IniFile *f = v;
        if (!f->dirty || !f->writable) continue;
        /* safe write: the whole file goes to <file>.tmp first; only if it was written completely
           does it replace the old one (rename does not overwrite on the SD, hence the remove).
           A crash, a closed lid or a flat battery mid-write never leaves a half-written save. */
        char tmp[264];
        snprintf(tmp, sizeof tmp, "%s.tmp", f->path);
        FILE *fp = fopen(tmp, "w");
        if (!fp) continue;

        SMIter gi = sm_iter(&f->groups);
        const char *gname;
        void *gv;
        while (sm_next(&gi, &gname, &gv)) {
            fprintf(fp, "[%s]\n", gname);
            SMIter ki = sm_iter((StrMap *)gv);
            const char *k;
            void *kv;
            while (sm_next(&ki, &k, &kv)) fprintf(fp, "%s=%s\n", k, (const char *)kv);
        }
        bool ok = !ferror(fp);
        if (fclose(fp) != 0) ok = false;
        if (!ok) { remove(tmp); continue; }            /* stays dirty: retried at the next flush */
        remove(f->path);
        if (rename(tmp, f->path) != 0) continue;
        f->dirty = false;
    }
}

void storage_erase(const char *savefile) {
    char path[256];
    bool writable;
    resolve("save", savefile, path, sizeof path, &writable);
    remove(path);
    char tmp[264];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    remove(tmp);                                       /* a leftover copy would come back */
    IniFile *f = sm_get(&files, path);
    if (f) sm_clear(&f->groups, free_strmap);
}

int MF_parsestring(const char *s, StrList *out) {
    char buf[USTRLEN * 2];
    snprintf(buf, sizeof buf, "%s", s ? s : "");
    char *start = buf;
    for (char *p = buf;; p++) {
        if (*p == ',' || *p == 0) {
            bool end = (*p == 0);
            *p = 0;
            if (*start || !end) sl_push(out, start);
            if (end) break;
            start = p + 1;
        }
    }
    return out->count;
}