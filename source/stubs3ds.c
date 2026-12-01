#include "platform3ds.h"

/* audio (to be wired to ndsp) */
void MF_playsound(const char *n) { (void)n; }
void MF_playsound_freq(const char *n, int f) { (void)n; (void)f; }
void MF_playsound_full(const char *n, int a, int b, int f) { (void)n; (void)a; (void)b; (void)f; }
void MF_playsound_musicvolume(const char *n, int v) { (void)n; (void)v; }
void MF_stopsound(const char *n) { (void)n; }
void MF_playmusic(const char *n, int a, int b, int c) { (void)n; (void)a; (void)b; (void)c; }
void MF_channelvolume(int c, int v) { (void)c; (void)v; }
void MF_musicstate(int s) { (void)s; }

/* effects and visuals */
void MF_particles(const char *n, double x, double y, double c, int c1, int c2, int l, int z) { (void)n; (void)x; (void)y; (void)c; (void)c1; (void)c2; (void)l; (void)z; }
int  MF_particle(const char *n, double x, double y, int c1, int c2, int l) { (void)n; (void)x; (void)y; (void)c1; (void)c2; (void)l; return 0; }
void MF_setbackcolour(void) {}
void MF_animframe(int id, int f) { (void)id; (void)f; }
void MF_levelrotation(int r) { (void)r; }
void MF_changesprite(int id, const char *s, bool r) { (void)id; (void)s; (void)r; }
void MF_restoredefaults(int id, const char *s, bool r) { (void)id; (void)s; (void)r; }
void MF_defaultsprite(int id, int a, int i, const char *k) { (void)id; (void)a; (void)i; (void)k; }
void MF_loadsprite(int id, const char *n, int f, bool r) { (void)id; (void)n; (void)f; (void)r; }
void MF_loadbackimage(const char *s) { (void)s; }
void MF_movebackimage(double x, double y) { (void)x; (void)y; }
void MF_gateeffect(int id, double a, int t) { (void)id; (void)a; (void)t; }
void MF_setart(int id, const char *t) { (void)id; (void)t; }
void MF_hack_removecredit(const char *n) { (void)n; }
void MF_hack_movecredit(const char *n, const char *a, const char *b, int d) { (void)n; (void)a; (void)b; (void)d; }

/* flow handled by the engine in the original */
void MF_loop(const char *n, int c) { (void)n; (void)c; }
/* MF_levelconversion(): main3ds.c */
void MF_allisdone(void) {}
void MF_intro(void) {}
void MF_debugmode(int on) { (void)on; }
void MF_setmapcursor(double a, double b, double c, double d) { (void)a; (void)b; (void)c; (void)d; }
void MF_savelevel(int id, int v) { Unit *u = MF_getunit(id); MF_store("save", generaldata->strings[WORLD], u->strings[U_LEVELFILE], v == 1 ? "1" : v == 2 ? "2" : "3"); }

/* editor (not available on 3DS) */
void MF_sublayer(int a, int x, int y, int d) { (void)a; (void)x; (void)y; (void)d; }
void MF_setsublayer(int a, int x, int y, int z, int d) { (void)a; (void)x; (void)y; (void)z; (void)d; }
void MF_leveldata(int id) { (void)id; }
void MF_filelist(const char *p, const char *pat, StrList *o) { (void)p; (void)pat; (void)o; }
void MF_dirlist(const char *pat, StrList *o) { (void)pat; (void)o; }