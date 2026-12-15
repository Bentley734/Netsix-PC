/* Plex Video PC. Windows playback through the public LibVLC 3 C API.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "video_player.h"
#include "direct.h"
#include "net.h"

#include <windows.h>
#include <limits.h>
#include <malloc.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Resolve only the functions needed from a local x64 VLC 3 installation.
 * VLC headers, an import library and a separate player window are unnecessary. */
typedef struct libvlc_instance_t vlc_instance;
typedef struct libvlc_media_t vlc_media;
typedef struct libvlc_media_player_t vlc_player;
enum { VLC_PLAYING = 3, VLC_PAUSED, VLC_STOPPED, VLC_ENDED, VLC_ERROR };
struct vlc_api {
    const char *(*get_version)(void);
    vlc_instance *(*new)(int, const char *const *);
    void (*release)(vlc_instance *);
    vlc_media *(*media_new_callbacks)(vlc_instance *, int (*)(void *, void **, uint64_t *),
        ptrdiff_t (*)(void *, unsigned char *, size_t), int (*)(void *, uint64_t),
        void (*)(void *), void *);
    void (*media_release)(vlc_media *);
    vlc_player *(*media_player_new_from_media)(vlc_media *);
    void (*media_player_release)(vlc_player *);
    void (*video_set_callbacks)(vlc_player *, void *(*)(void *, void **),
        void (*)(void *, void *, void *const *), void (*)(void *, void *), void *);
    void (*video_set_format_callbacks)(vlc_player *,
        unsigned (*)(void **, char *, unsigned *, unsigned *, unsigned *, unsigned *),
        void (*)(void *));
    int (*media_player_play)(vlc_player *);
    void (*media_player_stop)(vlc_player *);
    void (*media_player_set_pause)(vlc_player *, int);
    int (*media_player_get_state)(vlc_player *);
    int (*video_get_size)(vlc_player *, unsigned, unsigned *, unsigned *);
    int64_t (*media_player_get_time)(vlc_player *);
    int64_t (*media_player_get_length)(vlc_player *);
    int (*audio_set_volume)(vlc_player *, int);
    void (*audio_set_mute)(vlc_player *, int);
    int (*audio_get_track)(vlc_player *);
};

static struct vlc_api api;
static HMODULE vlc_library;
static vlc_instance *engine;

static const char *init_vlc(void)
{
    if (engine) return NULL;
    const char *missing = "Install VLC 3 (64-bit) in Program Files.";
    wchar_t path[MAX_PATH];
    DWORD count = ExpandEnvironmentStringsW(L"%ProgramFiles%\\VideoLAN\\VLC\\libvlc.dll",
                                            path, ARRAYSIZE(path));
    if (!count || count > ARRAYSIZE(path)) return missing;
    if (!vlc_library) {
        vlc_library = LoadLibraryExW(path, NULL,
                                    LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!vlc_library) return missing;
    }
#define GET(name) do { \
    api.name = (__typeof__(api.name))GetProcAddress(vlc_library, "libvlc_" #name); \
    if (!api.name) return missing; \
} while (0)
    GET(get_version);
    if (strncmp(api.get_version(), "3.", 2)) return missing;
    GET(new); GET(release); GET(media_new_callbacks); GET(media_release);
    GET(media_player_new_from_media); GET(media_player_release);
    GET(video_set_callbacks); GET(video_set_format_callbacks);
    GET(media_player_play); GET(media_player_stop); GET(media_player_set_pause);
    GET(media_player_get_state); GET(media_player_get_time); GET(media_player_get_length);
    GET(video_get_size);
    GET(audio_set_volume); GET(audio_set_mute); GET(audio_get_track);
#undef GET
    /* DirectSound uses per-buffer gain. Avoid endpoints that can change the
     * volume of other streams in the game process. Start silent until the
     * worker has applied this player's volume. */
    const char *args[] = {
        "--ignore-config", "--quiet", "--no-interact", "--no-video-title-show",
        "--no-osd", "--no-sub-autodetect-file", "--no-spu", "--no-metadata-network-access",
        "--avcodec-hw=none", "--aout=directsound,none", "--no-volume-save", "--directx-volume=0.01"
    };
    engine = api.new((int)ARRAYSIZE(args), args);
    return engine ? NULL : "Cannot start VLC. Check the 64-bit VLC installation.";
}

/* Commands replace one another. Neither HTTP nor decoder calls run under
 * this lock. A previous stream can drain without publishing into a new one. */
struct job {
    struct pv_config config;
    char id[40];
    int offset, direct;
    enum pv_quality quality;
    unsigned serial;
};

static struct {
    SRWLOCK lock;
    CONDITION_VARIABLE changed;
    HANDLE thread;
    int pending, quit, pause, direct;
    unsigned volume;
    enum pv_quality quality;
    struct job job;
    struct video_status status;
    unsigned generation, width, height;
} player = {
    .lock = SRWLOCK_INIT, .changed = CONDITION_VARIABLE_INIT,
    .volume = 50, .quality = PV_QUALITY_HIGH
};

static uint8_t decoded_frame[VIDEO_RGBA_BYTES];

static int cancelled(unsigned serial)
{
    AcquireSRWLockShared(&player.lock);
    int done = player.job.serial != serial;
    ReleaseSRWLockShared(&player.lock);
    return done;
}

/* The media source is an opaque callback, never a token-bearing URL.
 * LibVLC's memory input needs a seek callback for normal pacing and pause.
 * Service small demuxer rewinds from a bounded window. User seeks start a
 * new Plex transcode at the requested second, never a large byte skip. */
struct stream_context {
    struct pv_video_request request;
    unsigned serial;
    int direct;
    atomic_int error;
    atomic_uint visible_size;
};
struct reader {
    struct stream_context *owner;
    net_stream *http;
    uint64_t start, pos, end, length;
    uint8_t window[256 * 1024];
};

static int open_media(void *opaque, void **data, uint64_t *size)
{
    struct stream_context *ctx = opaque;
    if (cancelled(ctx->serial)) return -1;
    struct reader *r = calloc(1, sizeof *r);
    if (!r) {
        atomic_store(&ctx->error, PV_RESPONSE);
        return -1;
    }
    int rc = net_open(ctx->request.url, ctx->request.headers, &r->http);
    if (rc) {
        atomic_store(&ctx->error, rc == 401 || rc == 403 ? PV_AUTH :
                                  rc < 0 ? PV_OFFLINE : PV_TRANSCODE);
        free(r);
        return -1;
    }
    r->owner = ctx;
    *data = r;
    *size = UINT64_MAX;
    if (ctx->direct) {
        long long length = net_length(r->http);
        if (length <= 0) {
            atomic_store(&ctx->error, PV_RESPONSE);
            net_close(r->http);
            free(r);
            *data = NULL;
            return -1;
        }
        *size = r->length = (uint64_t)length;
    }
    return 0;
}

static ptrdiff_t read_media(void *data, unsigned char *dst, size_t count)
{
    struct reader *r = data;
    if (cancelled(r->owner->serial) || (r->length && r->pos == r->length)) return 0;
    size_t slot = r->pos % sizeof r->window;
    count = min(count, sizeof r->window - slot);
    if (r->pos < r->end) {
        count = min(count, r->end - r->pos);
        memcpy(dst, r->window + slot, count);
    } else {
        long n = net_read(r->http, dst, min(count, 65536u));
        if (n < 0) atomic_store(&r->owner->error, PV_OFFLINE);
        if (n <= 0) return n;
        count = (size_t)n;
        memcpy(r->window + slot, dst, count);
        r->end += count;
    }
    r->pos += count;
    return (ptrdiff_t)count;
}

static int seek_media(void *data, uint64_t offset)
{
    struct reader *r = data;
    if (offset >= r->start && offset <= r->end && r->end - offset <= sizeof r->window) {
        r->pos = offset;
        return 0;
    }
    // MP4 files can have the index at the end. Open a verified byte range
    // without handing a URL to the decoder or buffering the intervening data.
    struct stream_context *ctx = r->owner;
    if (!ctx->direct || offset > r->length || cancelled(ctx->serial)) return -1;
    net_stream *range = NULL;
    if (offset < r->length && net_open_range(ctx->request.url, ctx->request.headers,
                                             offset, r->length, &range)) {
        atomic_store(&ctx->error, PV_RESPONSE);
        return -1;
    }
    net_close(r->http);
    r->http = range;
    r->start = r->pos = r->end = offset;
    return 0;
}

static void close_media(void *data)
{
    struct reader *r = data;
    net_close(r->http);
    free(r);
}

/* LibVLC's vmem module calls display when the audio/video clock reaches
 * each picture. The phone takes only the most recent completed frame. */
struct surface {
    unsigned serial, width, height, pitch;
    uint8_t *pixels;
};

static unsigned setup_picture(void **opaque, char *chroma, unsigned *w, unsigned *h,
                              unsigned *pitch, unsigned *lines)
{
    struct stream_context *ctx = *opaque;
    if (!*w || !*h || *w > 32768 || *h > 32768 || cancelled(ctx->serial)) return 0;
    /* LibVLC may include the decoder's chroma/alignment padding here.
     * Use visible dimensions read by the worker, outside callback locks. */
    unsigned visible = atomic_load(&ctx->visible_size);
    if (visible) {
        *w = visible >> 16;
        *h = visible & 65535u;
    }
    unsigned edge = max(*w, *h);
    if (edge > VIDEO_WIDTH) {
        *w = max(1u, (*w * VIDEO_WIDTH + edge/2) / edge);
        *h = max(1u, (*h * VIDEO_WIDTH + edge/2) / edge);
    }
    *pitch = (*w * 4 + 31u) & ~31u;
    *lines = (*h + 31u) & ~31u;
    struct surface *s = malloc(sizeof *s);
    if (!s) return 0;
    *s = (struct surface){ctx->serial, *w, *h, *pitch, _aligned_malloc(*pitch * *lines, 32)};
    if (!s->pixels) {
        free(s);
        return 0;
    }
    memcpy(chroma, "RV32", 4);
    *opaque = s;
    return 1;
}

static void clean_picture(void *data)
{
    struct surface *s = data;
    _aligned_free(s->pixels);
    free(s);
}

static void *lock_picture(void *data, void **planes)
{
    struct surface *s = data;
    *planes = s->pixels;
    return s;
}

static void display_picture(void *data, void *picture)
{
    (void)picture;
    struct surface *s = data;
    AcquireSRWLockExclusive(&player.lock);
    if (s->serial == player.job.serial) {
        for (unsigned y = 0; y < s->height; ++y) {
            const uint32_t *src = (const uint32_t *)(s->pixels + y * s->pitch);
            uint32_t *out = (uint32_t *)decoded_frame + y * s->width;
            for (unsigned x = 0; x < s->width; ++x) out[x] = src[x] | 0xff000000u;
        }
        player.width = s->width;
        player.height = s->height;
        if (!++player.generation) ++player.generation;
    }
    ReleaseSRWLockExclusive(&player.lock);
}

static const char *pump(vlc_player *mp, const struct job *job, struct stream_context *ctx)
{
    int applied_pause = 0, applied_volume = -1;
    int64_t origin = -1;
    ULONGLONG first = GetTickCount64();
    for (;;) {
        AcquireSRWLockShared(&player.lock);
        int stop = player.job.serial != job->serial;
        int paused = player.pause, volume = (int)player.volume;
        int ready = player.width != 0;
        ReleaseSRWLockShared(&player.lock);
        if (stop) return NULL;

        int state = api.media_player_get_state(mp);
        int problem = atomic_load(&ctx->error);
        if (problem) return pv_error_text(problem);
        if (state == VLC_ERROR || state == VLC_STOPPED) return "VLC could not play this stream.";
        if (state == VLC_ENDED) return ready ? NULL : "Plex sent no playable video.";
        if (!ready && GetTickCount64() - first > (ctx->direct ? 10000u : 30000u))
            return "Video startup timed out.";
        if (state == VLC_PLAYING || state == VLC_PAUSED) {
            if (!atomic_load(&ctx->visible_size)) {
                unsigned w, h;
                if (!api.video_get_size(mp, 0, &w, &h) && w && h && w <= 32768 && h <= 32768)
                    atomic_store(&ctx->visible_size, (w << 16) | h);
            }
            if (paused != applied_pause && (ready || !paused)) {
                api.media_player_set_pause(mp, paused);
                applied_pause = paused;
            }
            int audio = api.audio_get_track(mp) >= 0;
            int level = paused ? 0 : volume;
            if (audio && level != applied_volume) {
                if (!level) {
                    api.audio_set_mute(mp, 1);
                    applied_volume = 0;
                } else if (!api.audio_set_volume(mp, level)) {
                    api.audio_set_mute(mp, 0);
                    applied_volume = level;
                }
            }
            int64_t clock = api.media_player_get_time(mp);
            int64_t length = api.media_player_get_length(mp);
            if (ready && clock >= 0 && origin < 0) origin = clock;
            AcquireSRWLockExclusive(&player.lock);
            if (player.job.serial == job->serial && ready) {
                struct video_status *s = &player.status;
                s->state = player.pause ? VIDEO_PAUSED : VIDEO_PLAYING;
                s->message[0] = 0;
                s->direct = ctx->direct;
                s->audio_available = audio;
                if (origin >= 0 && clock >= origin) {
                    int64_t now = job->offset + (clock - origin) / 1000;
                    s->position_seconds = (int)min(now, INT_MAX);
                    s->has_position = 1;
                }
                if (length > 0)
                    s->duration_seconds = (int)min(job->offset + length / 1000, INT_MAX);
            }
            ReleaseSRWLockExclusive(&player.lock);
        }
        AcquireSRWLockExclusive(&player.lock);
        if (player.job.serial == job->serial && player.pause == paused && player.volume == (unsigned)volume)
            SleepConditionVariableSRW(&player.changed, &player.lock, ready ? 25 : 5, 0);
        ReleaseSRWLockExclusive(&player.lock);
    }
}

static const char *play_stream(const struct job *job, int direct)
{
    const char *error = NULL;
    struct stream_context ctx = {.serial = job->serial, .direct = direct};
    int result = direct ? pv_video_prepare_direct(&job->config, job->id, &ctx.request) :
        pv_video_prepare_quality(&job->config, job->id, job->offset, job->quality, &ctx.request);
    if (result != PV_OK) return pv_error_text(result);

    if (!cancelled(job->serial)) {
        vlc_media *media = api.media_new_callbacks(engine, open_media, read_media, seek_media,
                                                  close_media, &ctx);
        vlc_player *mp = media ? api.media_player_new_from_media(media) : NULL;
        if (media) api.media_release(media);
        error = "VLC could not start playback.";
        if (mp) {
            api.video_set_callbacks(mp, lock_picture, NULL, display_picture, &ctx);
            api.video_set_format_callbacks(mp, setup_picture, clean_picture);
            if (!api.media_player_play(mp)) error = pump(mp, job, &ctx);
            api.media_player_stop(mp);
            api.media_player_release(mp);
        }
    }
    if (!direct) pv_video_stop_session(&ctx.request);
    SecureZeroMemory(&ctx.request, sizeof ctx.request);
    return error;
}

static const char *play(const struct job *job)
{
    const char *error = init_vlc();
    if (error || cancelled(job->serial)) return error;
    if (job->direct && !job->offset) {
        error = play_stream(job, 1);
        if (!error) return NULL;
        // A slow or unsupported original can fall back exactly once. Never
        // restart a title that already displayed a frame or was superseded.
        AcquireSRWLockExclusive(&player.lock);
        int retry = player.job.serial == job->serial && !player.width;
        if (retry) strcpy(player.status.message, "Opening 720p stream");
        ReleaseSRWLockExclusive(&player.lock);
        if (!retry) return error;
    }
    return play_stream(job, 0);
}

static DWORD WINAPI worker(void *unused)
{
    (void)unused;
    for (;;) {
        AcquireSRWLockExclusive(&player.lock);
        while (!player.pending && !player.quit)
            SleepConditionVariableSRW(&player.changed, &player.lock, INFINITE, 0);
        if (player.quit) {
            ReleaseSRWLockExclusive(&player.lock);
            break;
        }
        struct job job = player.job;
        player.pending = 0;
        SecureZeroMemory(&player.job.config, sizeof player.job.config);
        ReleaseSRWLockExclusive(&player.lock);
        const char *error = play(&job);
        SecureZeroMemory(&job.config, sizeof job.config);
        AcquireSRWLockExclusive(&player.lock);
        if (player.job.serial == job.serial) {
            player.status.state = error ? VIDEO_FAILED : VIDEO_EOF;
            snprintf(player.status.message, sizeof player.status.message, "%s", error ? error : "");
            player.status.audio_available = 0;
        }
        ReleaseSRWLockExclusive(&player.lock);
    }
    if (engine) api.release(engine);
    engine = NULL;
    if (vlc_library) FreeLibrary(vlc_library);
    vlc_library = NULL;
    return 0;
}

int video_start(const struct pv_config *config, const char *id)
{
    return video_start_at(config, id, 0);
}

int video_start_at(const struct pv_config *config, const char *id, int seconds)
{
    if (!config || !id || !*id || strlen(id) >= sizeof player.job.id || seconds < 0) return -1;
    AcquireSRWLockExclusive(&player.lock);
    if (!player.thread) player.thread = CreateThread(NULL, 0, worker, NULL, 0, NULL);
    if (!player.thread) {
        player.status = (struct video_status){.state = VIDEO_FAILED, .message = "Cannot start video worker."};
        ReleaseSRWLockExclusive(&player.lock);
        return -1;
    }
    ++player.job.serial;
    player.job.config = *config;
    player.job.offset = seconds;
    player.job.direct = player.direct;
    player.job.quality = player.direct ? PV_QUALITY_HIGH : player.quality;
    strcpy(player.job.id, id);
    player.pause = player.width = 0;
    player.pending = 1;
    player.status = (struct video_status){.state = VIDEO_OPENING, .message = "Opening Plex video",
                                         .position_seconds = seconds};
    WakeConditionVariable(&player.changed);
    ReleaseSRWLockExclusive(&player.lock);
    return 0;
}

void video_pause(int paused)
{
    AcquireSRWLockExclusive(&player.lock);
    if (player.status.state == VIDEO_PLAYING || player.status.state == VIDEO_OPENING ||
        player.status.state == VIDEO_PAUSED) {
        player.pause = !!paused;
        WakeConditionVariable(&player.changed);
    }
    ReleaseSRWLockExclusive(&player.lock);
}

void video_set_volume(unsigned volume)
{
    AcquireSRWLockExclusive(&player.lock);
    player.volume = min(volume, 100u);
    WakeConditionVariable(&player.changed);
    ReleaseSRWLockExclusive(&player.lock);
}

void video_set_quality(enum pv_quality quality)
{
    if (quality != PV_QUALITY_HIGH && quality != PV_QUALITY_STANDARD) return;
    AcquireSRWLockExclusive(&player.lock);
    player.quality = quality;
    ReleaseSRWLockExclusive(&player.lock);
}

void video_set_direct(int active)
{
    AcquireSRWLockExclusive(&player.lock);
    player.direct = !!active;
    ReleaseSRWLockExclusive(&player.lock);
}

void video_stop(void)
{
    AcquireSRWLockExclusive(&player.lock);
    ++player.job.serial;
    player.pending = player.width = player.pause = 0;
    SecureZeroMemory(&player.job.config, sizeof player.job.config);
    player.status = (struct video_status){.state = VIDEO_IDLE};
    WakeConditionVariable(&player.changed);
    ReleaseSRWLockExclusive(&player.lock);
}

void video_shutdown(void)
{
    video_stop();
    AcquireSRWLockExclusive(&player.lock);
    HANDLE old = player.thread;
    player.quit = 1;
    WakeConditionVariable(&player.changed);
    ReleaseSRWLockExclusive(&player.lock);
    if (old) {
        WaitForSingleObject(old, INFINITE);
        CloseHandle(old);
    }
    AcquireSRWLockExclusive(&player.lock);
    player.quit = 0;
    player.thread = NULL;
    ReleaseSRWLockExclusive(&player.lock);
}

void video_status(struct video_status *out)
{
    if (!out) return;
    AcquireSRWLockShared(&player.lock);
    *out = player.status;
    ReleaseSRWLockShared(&player.lock);
}

int video_frame(unsigned *generation, uint8_t *bgra, unsigned *width, unsigned *height)
{
    if (!generation || !bgra || !width || !height) return 0;
    AcquireSRWLockShared(&player.lock);
    int changed = player.width && player.generation != *generation;
    if (changed) {
        *width = player.width;
        *height = player.height;
        *generation = player.generation;
        memcpy(bgra, decoded_frame, (size_t)*width * *height * 4);
    }
    ReleaseSRWLockShared(&player.lock);
    return changed;
}
