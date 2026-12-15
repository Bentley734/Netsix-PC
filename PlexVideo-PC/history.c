// Asynchronous Plex playback history. GPL-3.0-or-later.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string.h>
#include "history.h"
#include "plex_video.h"

struct report {
    struct pv_config config;
    char id[40];
    enum pv_timeline_state state;
    int seconds;
    int64_t duration_ms;
};

enum { CAPACITY = 16 };
static struct report pending[CAPACITY];
static unsigned count;
static SRWLOCK lock = SRWLOCK_INIT;
static CONDITION_VARIABLE changed = CONDITION_VARIABLE_INIT;
static HANDLE worker;
static int finishing;

static void remove_at(unsigned index) {
    --count;
    if (index < count)
        memmove(pending + index, pending + index + 1, (count - index) * sizeof *pending);
    SecureZeroMemory(&pending[count], sizeof *pending);
}

static DWORD WINAPI history_main(void *unused) {
    (void)unused;
    for (;;) {
        AcquireSRWLockExclusive(&lock);
        while (!count && !finishing)
            SleepConditionVariableSRW(&changed, &lock, INFINITE, 0);
        if (!count) {
            ReleaseSRWLockExclusive(&lock);
            return 0;
        }
        struct report next = pending[0];
        remove_at(0);
        ReleaseSRWLockExclusive(&lock);
        pv_plex_timeline(&next.config, next.id, next.state,
                         (int64_t)next.seconds * 1000, next.duration_ms);
        SecureZeroMemory(&next, sizeof next);
    }
}

void history_send(const struct pv_config *cfg, const char *id, enum pv_timeline_state state,
                  int seconds, int64_t duration_ms) {
    if (!cfg || !id || !*id || (unsigned)state > PV_TIMELINE_STOPPED ||
        seconds < 0 || duration_ms < 0) return;
    size_t len = strnlen(id, sizeof pending[0].id);
    if (len == sizeof pending[0].id) return;
    AcquireSRWLockExclusive(&lock);
    if (finishing) goto done;
    if (!worker) {
        worker = CreateThread(NULL, 0, history_main, NULL, 0, NULL);
        if (!worker) goto done;
    }

    // Replace only consecutive progress for the same stream. Never move an
    // earlier playing update past a pause or stop when the server is slow.
    if (count && state == PV_TIMELINE_PLAYING) {
        struct report *tail = &pending[count - 1];
        if (tail->state == state && !strcmp(tail->id, id) &&
            !memcmp(&tail->config, cfg, sizeof *cfg)) {
            tail->seconds = seconds;
            tail->duration_ms = duration_ms;
            goto done;
        }
    }
    if (count == CAPACITY) {
        // Prefer a terminal position to a pause and a pause to a heartbeat.
        unsigned oldest = 0;
        for (unsigned i = 1; i < count; ++i)
            if (pending[i].state < pending[oldest].state) oldest = i;
        if (pending[oldest].state > state) goto done;
        remove_at(oldest);
    }
    struct report *r = &pending[count++];
    r->config = *cfg;
    memcpy(r->id, id, len + 1);
    r->state = state;
    r->seconds = seconds;
    r->duration_ms = duration_ms;
    WakeConditionVariable(&changed);
done:
    ReleaseSRWLockExclusive(&lock);
}

void history_finish(void) {
    AcquireSRWLockExclusive(&lock);
    if (finishing) {
        while (finishing) SleepConditionVariableSRW(&changed, &lock, INFINITE, 0);
        ReleaseSRWLockExclusive(&lock);
        return;
    }
    if (worker) {
        finishing = 1;
        WakeAllConditionVariable(&changed);
        ReleaseSRWLockExclusive(&lock);
        WaitForSingleObject(worker, INFINITE);
        AcquireSRWLockExclusive(&lock);
        CloseHandle(worker);
        worker = NULL;
        finishing = 0;
        WakeAllConditionVariable(&changed);
    }
    ReleaseSRWLockExclusive(&lock);
}
