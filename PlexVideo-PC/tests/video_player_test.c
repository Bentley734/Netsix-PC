/* Real VLC decoder smoke test. Only synthetic localhost media. */
#include <windows.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "video_player.h"

static unsigned sequence, width, height;
static uint8_t frame[VIDEO_RGBA_BYTES];

static struct video_status snapshot(void)
{
    struct video_status s;
    video_status(&s);
    if (s.state == VIDEO_FAILED) {
        fprintf(stderr, "Playback failed: %s\n", s.message);
        exit(2);
    }
    return s;
}

static void expect_start(const struct pv_config *cfg, const char *id, int offset, int direct)
{
    assert(!video_start_at(cfg, id, offset));
    ULONGLONG since = GetTickCount64();
    struct video_status s;
    do {
        Sleep(10);
        s = snapshot();
    } while (GetTickCount64() - since < 14000 && (!s.has_position || !s.audio_available));
    printf("Stream %s direct=%d at %d s, started after %llu ms\n",
           id, s.direct, s.position_seconds, GetTickCount64() - since);
    assert(s.state == VIDEO_PLAYING && s.position_seconds >= offset && s.audio_available);
    assert(s.direct == direct && video_frame(&sequence, frame, &width, &height));
    video_stop();
}

int main(int argc, char **argv)
{
    assert(argc == 4);
    unsigned expected_w = (unsigned)atoi(argv[2]), expected_h = (unsigned)atoi(argv[3]);
    struct pv_config cfg = {.headers = "X-Plex-Token: synthetic-only\r\n"};
    assert(!strncmp(argv[1], "http://127.0.0.1:", 17));
    snprintf(cfg.base, sizeof cfg.base, "%s", argv[1]);
    video_set_volume(0);
    assert(!video_start(&cfg, "1"));
    ULONGLONG since = GetTickCount64();
    unsigned frames = 0, audio = 0, first = 0, changed = 0;
    static uint8_t reference[VIDEO_RGBA_BYTES];
    int elapsed = 0, paused = 0;
    while (GetTickCount64() - since < 15000) {
        struct video_status s = snapshot();
        if (video_frame(&sequence, frame, &width, &height)) {
            if (!frames) {
                printf("First frame at %llu ms, %ux%u\n", GetTickCount64()-since, width, height);
                first = (unsigned)(GetTickCount64() - since);
                memcpy(reference, frame, (size_t)width * height * 4);
            }
            if (memcmp(reference, frame, (size_t)width * height * 4)) changed = 1;
            ++frames;
            assert(frame[3] == 255 && frame[width * height * 4 - 1] == 255);
            assert(width <= VIDEO_WIDTH && height <= VIDEO_HEIGHT);
            assert(width == expected_w && height == expected_h);
        }
        if (s.audio_available) audio = 1;
        if (s.has_position) elapsed = s.position_seconds;
        if (elapsed >= 1 && !paused) {
            video_pause(1);
            Sleep(350);
            struct video_status before = snapshot();
            assert(before.state == VIDEO_PAUSED);
            Sleep(450);
            assert(snapshot().position_seconds == before.position_seconds);
            video_set_volume(30);
            video_pause(0);
            paused = 1;
        }
        if (s.state == VIDEO_EOF) break;
        Sleep(5);
    }
    ULONGLONG duration = GetTickCount64() - since - first;
    printf("%u frames, track=%u, final position=%d, duration incl. pause=%llu ms\n",
           frames, audio, elapsed, duration);
    assert(snapshot().state == VIDEO_EOF);
    assert(frames >= 55 && changed && audio && elapsed >= 3 && paused && duration >= 3900 && duration < 8500);
    assert(!video_start_at(&cfg, "2", 6));
    Sleep(20);
    video_stop();
    assert(!video_frame(&sequence, frame, &width, &height));
    assert(!video_start_at(&cfg, "3", 12));
    since = GetTickCount64();
    while (GetTickCount64() - since < 10000 && !snapshot().has_position) Sleep(10);
    assert(snapshot().state == VIDEO_PLAYING && snapshot().position_seconds >= 12);
    assert(video_frame(&sequence, frame, &width, &height));
    video_stop();
    assert(snapshot().state == VIDEO_IDLE && !video_frame(&sequence, frame, &width, &height));
    video_set_quality(PV_QUALITY_STANDARD);
    video_set_direct(1);
    expect_start(&cfg, "4", 0, 1);  // Direct MP4 with trailing index
    expect_start(&cfg, "5", 0, 0);  // 4K
    expect_start(&cfg, "6", 0, 0);  // Nonlocal key
    expect_start(&cfg, "7", 0, 0);  // Undecodable original
    expect_start(&cfg, "8", 0, 0);  // Multiple parts
    expect_start(&cfg, "9", 6, 0);  // Resume uses the 720p stream
    video_set_direct(0);
    expect_start(&cfg, "10", 0, 0); // Back to 360p
    video_shutdown();
    puts("VLC stream, pause, resume, offset, replacement, stop, direct and fallback verified.");
    return 0;
}
