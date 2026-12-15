/* Run the complete phone player in the private folder made by smoke_test.py.
 * Only Windows input and VODKA's SDL controller routing are simulated.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <windows.h>
#include <xinput.h>
#include <stdio.h>
#include "../quiet_pad.h"

static WORD buttons;
static DWORD gamepad(DWORD slot, XINPUT_STATE *state)
{
    if (slot) return ERROR_DEVICE_NOT_CONNECTED;
    *state = (XINPUT_STATE){.Gamepad = {.wButtons = buttons}};
    return ERROR_SUCCESS;
}

#define quiet_pad(mode,held) ((void)&quiet_pad)
#define GetAsyncKeyState(k) ((void)(k),0)
#define XInputGetState gamepad
#include "../app.c"

#define CHECK(c) do { if (!(c)) { \
    fprintf(stderr, "smoke_test.c:%d: %s (catalog %d, video %d, time %d)\n", \
            __LINE__, #c, u.error, u.status.state, u.status.position_seconds); \
    exit(1); \
} } while (0)
#define WAIT_FOR(c) do { \
    ULONGLONG until = GetTickCount64() + 15000; \
    while (!(c) && GetTickCount64() < until) { Sleep(8); tick(0); } \
    CHECK(c); \
} while (0)

static const uint8_t *frame;
static unsigned pictures;
static uint32_t previous_hash;

/* Sample only the interior of the movie on the rendered phone. Changing
 * transport labels, time counters and progress bars must not count. */
static uint32_t picture_hash(void)
{
    uint32_t hash = 2166136261u;
    for (int y = 260; y < 650; y += 5)
        for (int x = 20; x < WIDTH - 20; x += 7) {
            const uint8_t *p = frame + 4 * (y * WIDTH + x);
            hash = (hash ^ (p[0] | p[1] << 8 | p[2] << 16)) * 16777619u;
        }
    return hash;
}

static void tick(WORD pad)
{
    buttons = pad;
    int result = plexvideo_update(1, &frame);
    CHECK((result == 2 && frame) || (!result && !frame));
    CHECK(!u.error && (!u.player || u.status.state != VIDEO_FAILED));
    if (frame && u.player && u.frame_ready && u.status.state == VIDEO_PLAYING) {
        CHECK(u.w == 864 && u.h == 486);
        uint32_t hash = picture_hash();
        if (!pictures || hash != previous_hash) ++pictures;
        previous_hash = hash;
    }
}

static void tap(WORD button)
{
    tick(button);
    CHECK(frame);
    tick(0);
}

int main(int argc, char **argv)
{
    /* Reject accidental use outside the isolated loopback fixture. */
    CHECK(argc == 2 && paths());
    int port = atoi(argv[1]);
    CHECK(port > 0 && port <= 65535);
    char path[MAX_PATH], url[64];
    snprintf(path, sizeof path, "%s\\plex.txt", root);
    snprintf(url, sizeof url, "http://127.0.0.1:%d", port);
    struct pv_config test;
    CHECK(!pv_config_read(path, &test) && !strcmp(test.base, url));
    CHECK(strstr(test.headers, "X-Plex-Token: synthetic-only\r\n"));
    const WORD a = XINPUT_GAMEPAD_A, b = XINPUT_GAMEPAD_B;
    tick(a);
    CHECK(frame && visible);
    tick(0);
    WAIT_FOR(!u.loading);
    CHECK(location(&u)->kind == LIBRARIES && !location(&u)->row && u.page.count == 1);
    CHECK(!strcmp(u.page.items[0].title, "Fixture movies"));
    tap(XINPUT_GAMEPAD_DPAD_DOWN);
    CHECK(location(&u)->row == 1);
    tap(a);
    WAIT_FOR(!u.loading && u.has_cover[0]);
    CHECK(location(&u)->kind == MOVIES && !location(&u)->row && u.page.count == 1);
    CHECK(!strcmp(u.page.items[0].title, "Silent patterns"));
    tap(a);
    CHECK(u.player && focused && !strcmp(u.selected.id, "42"));
    WAIT_FOR(u.status.has_position && u.status.position_seconds >= 5);
    CHECK(pictures >= 12 && u.status.state == VIDEO_PLAYING);
    tap(a);
    WAIT_FOR(u.status.state == VIDEO_PAUSED);
    CHECK(u.paused && u.saved == 1);
    Sleep(350);
    tick(0);
    int paused_at = u.status.position_seconds;
    Sleep(400);
    tick(0);
    CHECK(u.status.state == VIDEO_PAUSED && u.status.position_seconds == paused_at);
    tap(b);
    CHECK(!u.player && !focused && location(&u)->kind == MOVIES);
    CHECK(u.page.items[0].resume_seconds == paused_at);
    tap(b);
    WAIT_FOR(!u.loading);
    CHECK(location(&u)->kind == LIBRARIES && location(&u)->row == 1);
    buttons = b;
    CHECK(plexvideo_update(1, &frame) == -1 && !visible && !frame);
    plexvideo_shutdown();
    printf("Phone smoke passed with %u changing pictures and pause at %d s.\n", pictures, paused_at);
    return 0;
}
