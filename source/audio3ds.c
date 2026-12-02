/* Audio: sound effects (PCM16 from romfs/Data/Sounds/<name>.pcm) and streamed music
   (OGG Vorbis from romfs/Data/Music/<name>.ogg, decoded with Tremor in a thread).
   Both are produced by tools/convert_audio.py from the player's own copy of the game.

   ndsp needs the DSP firmware dump (sdmc:/3ds/dspfirm.cdc). Without it audio_init() fails,
   every function below becomes a no-op and the game runs silently. */
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform3ds.h"
#ifdef HAVE_VORBIS
#include <tremor/ivorbisfile.h>
#endif

#define SFX_FIRST   1          /* channel 0 is the music */
#define SFX_LAST    15
#define ORIG_RATE   48000      /* original samples when the .pcm header does not say (the game's audio is 48 kHz) */
#define MUSIC_DIM   0.35f      /* MF_musicstate(1): nothing is YOU, music gets quieter */

#define SFX_CACHE_MAX (8u << 20)   /* decoded effects kept in linear memory (the 153 total ~32 MB) */

typedef struct { s16 *data; u32 frames, rate, bytes, lastuse; u16 channels, origrate; } Sound;

static bool audio_ok;
static StrMap sounds;                              /* name -> Sound* (or &missing) */
static Sound missing;
static ndspWaveBuf sfxbuf[SFX_LAST + 1];
static char sfxname[SFX_LAST + 1][STRLEN];
static Sound *sfxsound[SFX_LAST + 1];              /* what each channel is playing (eviction) */
static int nextch = SFX_FIRST;
static u32 cache_bytes, use_clock;

static float vol_sound = 1, vol_music = 1, chan_music = 1;
static bool music_dim;

/* ======================= sound effects ======================= */
/* .pcm: "SND1", u32 rate, u16 channels, u16 original rate (0 = unknown), u32 frames,
   then s16 little-endian interleaved */
static Sound *sound_load(const char *name) {
    char path[USTRLEN];
    snprintf(path, sizeof path, ROMFS_DIR "Data/Sounds/%s.pcm", name);
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;

    unsigned char h[16];
    Sound *s = NULL;
    if (fread(h, 1, 16, fp) == 16 && memcmp(h, "SND1", 4) == 0) {
        u32 rate = h[4] | (h[5] << 8) | (h[6] << 16) | ((u32)h[7] << 24);
        u16 ch = h[8] | (h[9] << 8), orig = h[10] | (h[11] << 8);
        u32 frames = h[12] | (h[13] << 8) | (h[14] << 16) | ((u32)h[15] << 24);
        size_t bytes = (size_t)frames * ch * 2;
        if (rate > 0 && (ch == 1 || ch == 2) && frames > 0) {
            s = calloc(1, sizeof *s);
            s->data = linearAlloc(bytes);               /* the DSP reads from linear memory */
            if (s->data && fread(s->data, 1, bytes, fp) == bytes) {
                DSP_FlushDataCache(s->data, bytes);
                s->rate = rate; s->channels = ch; s->frames = frames; s->origrate = orig;
            } else {
                if (s->data) linearFree(s->data);
                free(s);
                s = NULL;
            }
        }
    }
    fclose(fp);
    if (s) s->bytes = (u32)((size_t)s->frames * s->channels * 2);
    return s;
}

#ifdef HAVE_VORBIS
/* Data/Sounds/<name>.ogg (extracted from Assets.dat by tools/extract_sounds.py): decoded whole
   with Tremor and mixed down to mono, at the original rate. Only on first use, then cached. */
static Sound *sound_load_ogg(const char *name) {
    char path[USTRLEN];
    snprintf(path, sizeof path, ROMFS_DIR "Data/Sounds/%s.ogg", name);
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;

    OggVorbis_File sv;
    if (ov_open(fp, &sv, NULL, 0) < 0) { fclose(fp); return NULL; }
    vorbis_info *vi = ov_info(&sv, -1);
    int ch = vi->channels;
    long long total = ov_pcm_total(&sv, -1);
    if (ch < 1 || ch > 2 || total <= 0 || total > 48000LL * 60) { ov_clear(&sv); return NULL; }

    Sound *s = calloc(1, sizeof *s);
    s->data = linearAlloc((size_t)total * 2);
    if (!s->data) { free(s); ov_clear(&sv); return NULL; }

    s16 tmp[2048];
    u32 frames = 0;
    int section, fails = 0;
    while (frames < (u32)total && fails < 4) {
        long r = ov_read(&sv, (char *)tmp, sizeof tmp, &section);
        if (r <= 0) { fails++; if (r == 0) break; continue; }
        int got = (int)(r / (2 * ch));
        for (int i = 0; i < got && frames < (u32)total; i++)
            s->data[frames++] = ch == 2 ? (s16)((tmp[2 * i] + tmp[2 * i + 1]) / 2) : tmp[i];
    }
    s->rate = s->origrate = (u32)vi->rate;
    s->channels = 1;
    s->frames = frames;
    s->bytes = frames * 2;
    ov_clear(&sv);
    if (frames == 0) { linearFree(s->data); free(s); return NULL; }
    DSP_FlushDataCache(s->data, s->bytes);
    return s;
}
#endif

static bool sound_playing(const Sound *s) {
    for (int c = SFX_FIRST; c <= SFX_LAST; c++)
        if (sfxsound[c] == s && ndspChnIsPlaying(c)) return true;
    return false;
}

/* frees the least recently used effects (not playing) until `need` more bytes fit the cache */
static void cache_make_room(u32 need) {
    while (cache_bytes + need > SFX_CACHE_MAX) {
        SMIter it = sm_iter(&sounds);
        const char *key, *victim = NULL;
        void *val;
        u32 oldest = 0xFFFFFFFFu;
        while (sm_next(&it, &key, &val)) {
            Sound *s = val;
            if (s == &missing || sound_playing(s) || s->lastuse >= oldest) continue;
            oldest = s->lastuse;
            victim = key;
        }
        if (!victim) return;                           /* everything is playing: go over the cap */
        Sound *s = sm_remove(&sounds, victim);
        for (int c = SFX_FIRST; c <= SFX_LAST; c++) if (sfxsound[c] == s) sfxsound[c] = NULL;
        cache_bytes -= s->bytes;
        linearFree(s->data);
        free(s);
    }
}

/* ---- background preloading ----
   Decoding an .ogg effect the first time it plays (Tremor, whole file) stalls the main thread,
   noticeably for the long sounds of the intro and the ending, even more on an emulator. A
   low-priority thread decodes the sounds a sequence is about to use; it runs while the main
   thread waits for the frame, and the results enter the cache in audio_update(). */
#define PRE_MAX 32
static char pre_queue[PRE_MAX][STRLEN];
static int pre_count;                                  /* queued, not started */
static char pre_busy[STRLEN];                          /* being decoded */
static struct { char name[STRLEN]; Sound *s; } pre_done[PRE_MAX];
static int pre_ndone;
static LightLock pre_lock;
static LightEvent pre_event;
static Thread pre_thread;
static volatile bool pre_quit;

static Sound *sound_decode(const char *name) {
    Sound *s = sound_load(name);
#ifdef HAVE_VORBIS
    if (!s) s = sound_load_ogg(name);
#endif
    return s;
}

static void pre_thread_fn(void *arg) {
    (void)arg;
    while (!pre_quit) {
        LightLock_Lock(&pre_lock);
        bool got = pre_count > 0;
        if (got) {
            snprintf(pre_busy, STRLEN, "%s", pre_queue[0]);
            memmove(pre_queue[0], pre_queue[1], (size_t)(pre_count - 1) * STRLEN);
            pre_count--;
        }
        LightLock_Unlock(&pre_lock);
        if (!got) { LightEvent_Wait(&pre_event); continue; }

        Sound *s = sound_decode(pre_busy);
        LightLock_Lock(&pre_lock);
        if (pre_ndone < PRE_MAX) {
            snprintf(pre_done[pre_ndone].name, STRLEN, "%s", pre_busy);
            pre_done[pre_ndone++].s = s;
        } else if (s) { linearFree(s->data); free(s); }
        pre_busy[0] = 0;
        LightLock_Unlock(&pre_lock);
    }
}

static void cache_add(const char *name, Sound *s) {
    if (!s) {
        babalog("DIAG audio: sound %s not found", name);   /* logged once, then cached */
        sm_set(&sounds, name, &missing);
        return;
    }
    cache_make_room(s->bytes);
    cache_bytes += s->bytes;
    s->lastuse = ++use_clock;
    sm_set(&sounds, name, s);
}

/* main thread: decoded sounds -> cache */
static void pre_collect(void) {
    if (!pre_thread) return;
    LightLock_Lock(&pre_lock);
    for (int i = 0; i < pre_ndone; i++) {
        if (sm_get(&sounds, pre_done[i].name)) {          /* already loaded meanwhile */
            if (pre_done[i].s) { linearFree(pre_done[i].s->data); free(pre_done[i].s); }
        } else cache_add(pre_done[i].name, pre_done[i].s);
    }
    pre_ndone = 0;
    LightLock_Unlock(&pre_lock);
}

void audio_preload(const char *const *names, int n) {
    if (!audio_ok || !pre_thread) return;
    LightLock_Lock(&pre_lock);
    for (int i = 0; i < n; i++) {
        if (sm_get(&sounds, names[i]) || streq(pre_busy, names[i])) continue;
        bool queued = false;
        for (int k = 0; k < pre_count; k++) if (streq(pre_queue[k], names[i])) queued = true;
        if (!queued && pre_count < PRE_MAX) snprintf(pre_queue[pre_count++], STRLEN, "%s", names[i]);
    }
    LightLock_Unlock(&pre_lock);
    LightEvent_Signal(&pre_event);
}

static Sound *sound_get(const char *name) {
    Sound *s = sm_get(&sounds, name);
    if (!s && pre_thread) {
        /* not ready: drop it from the queue (decoded here), or wait if it is being decoded */
        LightLock_Lock(&pre_lock);
        for (int k = 0; k < pre_count; k++)
            if (streq(pre_queue[k], name)) {
                memmove(pre_queue[k], pre_queue[k + 1], (size_t)(pre_count - k - 1) * STRLEN);
                pre_count--;
                break;
            }
        bool busy = streq(pre_busy, name);
        LightLock_Unlock(&pre_lock);
        while (busy) {
            svcSleepThread(1000000);                    /* 1 ms */
            LightLock_Lock(&pre_lock);
            busy = streq(pre_busy, name);
            LightLock_Unlock(&pre_lock);
        }
        pre_collect();
        s = sm_get(&sounds, name);
    }
    if (s) {
        if (s == &missing) return NULL;
        s->lastuse = ++use_clock;
        return s;
    }
    s = sound_decode(name);
    cache_add(name, s);
    return s;
}

/* freq > 0: play at freq Hz of the ORIGINAL sample (MMF "sample frequency"), i.e. at
   freq / original rate of the normal speed, whatever rate the .pcm was converted to */
static void sfx_play(const char *name, int freq, float vol) {
    if (!audio_ok || !name || !name[0]) return;
    Sound *s = sound_get(name);
    if (!s) return;

    int n = SFX_LAST - SFX_FIRST + 1, ch = -1;
    for (int i = 0; i < n && ch < 0; i++) {
        int c = SFX_FIRST + (nextch - SFX_FIRST + i) % n;
        if (!ndspChnIsPlaying(c)) ch = c;
    }
    if (ch < 0) ch = nextch;                            /* all busy: replace the oldest */
    nextch = ch + 1 > SFX_LAST ? SFX_FIRST : ch + 1;

    ndspChnReset(ch);
    ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
    float ratemult = freq > 0 ? freq / (float)(s->origrate ? s->origrate : ORIG_RATE) : 1.0f;
    ndspChnSetRate(ch, s->rate * ratemult);
    ndspChnSetFormat(ch, s->channels == 2 ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16);
    float mix[12] = {0};
    mix[0] = mix[1] = vol * vol_sound;
    ndspChnSetMix(ch, mix);

    memset(&sfxbuf[ch], 0, sizeof sfxbuf[ch]);
    sfxbuf[ch].data_vaddr = s->data;
    sfxbuf[ch].nsamples = s->frames;
    ndspChnWaveBufAdd(ch, &sfxbuf[ch]);
    snprintf(sfxname[ch], STRLEN, "%s", name);
    sfxsound[ch] = s;
}

void MF_playsound(const char *n) { sfx_play(n, 0, 1); }
void MF_playsound_freq(const char *n, int f) { sfx_play(n, f, 1); }
void MF_playsound_full(const char *n, int a, int b, int f) { (void)a; (void)b; MF_playsound_freq(n, f); }
/* the second argument is an MMF channel (the ending passes 4), not a volume: the sound is
   played at full volume, scaled by the music setting since it replaces the music there */
void MF_playsound_musicvolume(const char *n, int channel) { (void)channel; sfx_play(n, 0, vol_music); }

void MF_stopsound(const char *n) {
    if (!audio_ok) return;
    for (int c = SFX_FIRST; c <= SFX_LAST; c++)
        if (streq(sfxname[c], n)) { ndspChnWaveBufClear(c); sfxname[c][0] = 0; }
}

/* end of turn: the sounds chosen by setsoundname() during the turn */
void audio_turn_sounds(void) {
    MF_playsound(generaldata2->strings[TURNSOUND]);
    MF_playsound(generaldata2->strings[REMOVALSOUND]);
}

/* ======================= music ======================= */
static char music_name[STRLEN];

#ifdef HAVE_VORBIS
static float music_mix_applied = -1;
static float music_volume(void) { return vol_music * chan_music * (music_dim ? MUSIC_DIM : 1); }

#define MUS_CH     0
#define MUS_BUFS   3
#define MUS_FRAMES 4096                                 /* per buffer: ~0.13 s at 32 kHz */

static OggVorbis_File vf;
static bool vf_open;
static int mus_channels;
static s16 *musdata[MUS_BUFS];
static ndspWaveBuf muswb[MUS_BUFS];
static LightEvent mus_event;
static LightLock mus_lock;
static Thread mus_thread;
static volatile bool mus_quit;

/* decodes the next block into wb and queues it; loops back to the start at the end of the file */
static void mus_fill(ndspWaveBuf *wb) {
    char *out = (char *)wb->data_pcm16;
    int want = MUS_FRAMES * mus_channels * 2, got = 0, idle = 0;
    while (got < want && idle < 4) {
        int section;
        long r = ov_read(&vf, out + got, want - got, &section);
        if (r > 0) { got += (int)r; idle = 0; }
        else if (r == 0) { ov_pcm_seek(&vf, 0); idle++; }    /* end of track: loop */
        else idle++;                                          /* hole in the data: skip */
    }
    if (got == 0) return;
    wb->nsamples = (u32)(got / (mus_channels * 2));
    DSP_FlushDataCache(out, (u32)got);
    ndspChnWaveBufAdd(MUS_CH, wb);
}

static void mus_thread_fn(void *arg) {
    (void)arg;
    while (!mus_quit) {
        LightLock_Lock(&mus_lock);
        if (vf_open)
            for (int i = 0; i < MUS_BUFS; i++)
                if (muswb[i].status == NDSP_WBUF_DONE || muswb[i].status == NDSP_WBUF_FREE) mus_fill(&muswb[i]);
        LightLock_Unlock(&mus_lock);
        LightEvent_Wait(&mus_event);                          /* signalled by the ndsp frame callback */
    }
}

static void ndsp_frame_cb(void *data) { (void)data; LightEvent_Signal(&mus_event); }

static void music_close(void) {
    ndspChnReset(MUS_CH);
    if (vf_open) ov_clear(&vf);                               /* also closes the FILE */
    vf_open = false;
}

static void music_apply_mix(void) {
    float m[12] = {0};
    m[0] = m[1] = music_volume();
    ndspChnSetMix(MUS_CH, m);
    music_mix_applied = m[0];
}
#endif

/* plays Data/Music/<name>.ogg in a loop; the same track keeps playing without restarting */
void audio_music(const char *name) {
    if (!name) name = "";
    if (streq(name, music_name)) return;
    snprintf(music_name, sizeof music_name, "%s", name);
#ifdef HAVE_VORBIS
    if (!audio_ok) return;
    LightLock_Lock(&mus_lock);
    music_close();
    if (name[0]) {
        char path[USTRLEN];
        snprintf(path, sizeof path, ROMFS_DIR "Data/Music/%s.ogg", name);
        FILE *fp = fopen(path, "rb");
        if (!fp) babalog("DIAG audio: music %s not found", name);
        else if (ov_open(fp, &vf, NULL, 0) < 0) { fclose(fp); babalog("DIAG audio: music %s is not OGG Vorbis", name); }
        else {
            vorbis_info *vi = ov_info(&vf, -1);
            mus_channels = vi->channels >= 2 ? 2 : 1;
            babalog("DIAG audio: music %s, %ld Hz, %d ch, volume %.2f", name, (long)vi->rate, vi->channels, music_volume());
            vf_open = true;
            ndspChnSetInterp(MUS_CH, NDSP_INTERP_LINEAR);
            ndspChnSetRate(MUS_CH, (float)vi->rate);
            ndspChnSetFormat(MUS_CH, mus_channels == 2 ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16);
            music_apply_mix();
            for (int i = 0; i < MUS_BUFS; i++) {
                memset(&muswb[i], 0, sizeof muswb[i]);
                muswb[i].data_vaddr = musdata[i];
                mus_fill(&muswb[i]);
            }
        }
    }
    LightLock_Unlock(&mus_lock);
#endif
}

/* level / map music: "music=" in the .ld. Levels without it: the start map plays "map", every
   other level "baba" (default of the original: these names are an assumption, see README). */
void audio_level_music(const char *level) {
    const char *m = MF_read("level", "general", "music");
    if (!m[0]) m = streq(level, MF_read("world", "general", "start")) ? "map" : "baba";
    audio_music(m);
}

void MF_playmusic(const char *n, int a, int b, int c) { (void)a; (void)b; (void)c; audio_music(n); }
void MF_musicstate(int s) { music_dim = s == 1; }
/* MMF sound channels: the only caller is the ending, which silences channels 1 and 2 right
   after starting the "ending" music, so they are effect channels, not the music. Nothing to do
   here (effects are short); chan_music stays for a real music channel request. */
void MF_channelvolume(int c, int v) { (void)c; (void)v; }

/* ======================= init / per frame ======================= */
static const char *audio_warn = "";
const char *audio_warning(void) { return audio_warn; }   /* shown on the main menu, "" if fine */

void audio_init(void) {
    if (R_FAILED(ndspInit())) {
        host_log("audio: ndspInit failed (sdmc:/3ds/dspfirm.cdc missing?), running without sound");
        audio_warn = "no sound: sdmc:/3ds/dspfirm.cdc is missing";
        return;
    }
    audio_ok = true;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
#ifdef HAVE_VORBIS
    host_log("audio: ndsp ok, music enabled (Tremor)");
#endif
#ifdef HAVE_VORBIS
    for (int i = 0; i < MUS_BUFS; i++) musdata[i] = linearAlloc(MUS_FRAMES * 2 * sizeof(s16));
    LightEvent_Init(&mus_event, RESET_ONESHOT);
    LightLock_Init(&mus_lock);
    ndspSetCallback(ndsp_frame_cb, NULL);
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    mus_thread = threadCreate(mus_thread_fn, NULL, 32 * 1024, prio - 1, -1, false);
    /* preloading: below the main thread, so it only uses the time the main thread waits */
    LightLock_Init(&pre_lock);
    LightEvent_Init(&pre_event, RESET_ONESHOT);
    pre_thread = threadCreate(pre_thread_fn, NULL, 32 * 1024, prio + 1, -1, false);
#else
    host_log("audio: ndsp ok, but built without Tremor (3ds-libvorbisidec): music disabled");
    audio_warn = "no music/sounds: built without 3ds-libvorbisidec";
#endif
}

/* once per frame: volumes from the settings ("music" / "sound", 0-100) */
void audio_update(void) {
    if (!audio_ok) return;
    pre_collect();
    vol_sound = atoi(MF_read("settings", "settings", "sound")) / 100.0f;
    vol_music = atoi(MF_read("settings", "settings", "music")) / 100.0f;
#ifdef HAVE_VORBIS
    if (music_volume() != music_mix_applied) {
        LightLock_Lock(&mus_lock);
        if (vf_open) music_apply_mix();
        LightLock_Unlock(&mus_lock);
    }
#endif
}

static void free_sound(void *p) {
    Sound *s = p;
    if (!s || s == &missing) return;
    linearFree(s->data);
    free(s);
}

void audio_exit(void) {
    if (!audio_ok) return;
#ifdef HAVE_VORBIS
    mus_quit = true;
    LightEvent_Signal(&mus_event);
    if (mus_thread) { threadJoin(mus_thread, U64_MAX); threadFree(mus_thread); }
    if (pre_thread) {
        pre_quit = true;
        LightEvent_Signal(&pre_event);
        threadJoin(pre_thread, U64_MAX);
        threadFree(pre_thread);
        pre_thread = NULL;
        pre_collect();
    }
    music_close();
    for (int i = 0; i < MUS_BUFS; i++) linearFree(musdata[i]);
#endif
    for (int c = SFX_FIRST; c <= SFX_LAST; c++) ndspChnReset(c);
    sm_clear(&sounds, free_sound);
    ndspExit();
    audio_ok = false;
}
