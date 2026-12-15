/* Background Plex browsing, poster loading and episode lookup.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "catalog.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>

/* Two slots per type allow a new page to overtake a slow one. Further
 * requests coalesce to the latest selection instead of growing a queue. */
enum work_type { LIST, COVER_ART, NEXT, TYPES };
struct request {
    uint64_t generation;
    struct pv_config config;
    union {
        struct location at;
        struct { int row; char path[sizeof ((struct pv_item *)0)->thumb]; } cover;
        struct { struct pv_item item; struct pv_episode_position position; } from;
    };
};
struct worker {
    HANDLE handle;
    struct request request;
    int result;
    union {
        struct pv_watch_page list;
        struct pv_episode_next next;
        uint8_t pixels[COVER_BYTES];
    };
};
static struct worker jobs[TYPES][2];
static struct request page, upcoming;
static uint64_t page_generation, next_generation;
static struct pv_episode_position next_position;
static struct pv_watch_page fallback;
static int fallback_offset, cover_row = PV_PAGE_SIZE;

static int get_page(struct worker *job)
{
    const struct location *at = &job->request.at;
    const struct pv_config *cfg = &job->request.config;
    struct pv_page *out = &job->list.page;
    switch (at->kind) {
    case LIBRARIES:
        return pv_video_libraries(cfg, at->offset, out);
    case MOVIES: case SHOWS:
        return pv_library_items(cfg, at->parent.id, at->kind == MOVIES ? PV_MOVIE : PV_SHOW,
                                at->offset, out);
    case SEASONS: case EPISODES:
        return pv_children(cfg, at->parent.id, at->kind == SEASONS ? PV_SEASON : PV_EPISODE,
                           at->offset, out);
    case WATCH:
        return pv_plex_continue(cfg, at->offset, &job->list);
    }
    return PV_RESPONSE;
}

static DWORD WINAPI list_worker(void *arg)
{
    struct worker *job = arg;
    job->list = (struct pv_watch_page){0};
    job->result = get_page(job);
    /* Libraries and Continue Watching can shrink between page requests. */
    if (!job->result && job->request.at.offset && !job->list.page.count) {
        job->request.at.offset = 0;
        job->result = get_page(job);
    }
    return 0;
}

static DWORD WINAPI cover_worker(void *arg)
{
    struct worker *job = arg;
    job->result = load_cover(&job->request.config, job->request.cover.path, job->pixels);
    return 0;
}

static DWORD WINAPI next_worker(void *arg)
{
    struct worker *job = arg;
    const struct request *req = &job->request;
    job->result = pv_next_episode(&req->config, &req->from.position, &req->from.item, &job->next);
    return 0;
}

static void load_error(struct ui *u, int error)
{
    u->loading = 0;
    u->error = error;
    snprintf(u->message, sizeof u->message, "%s", pv_error_text(error));
}

static void snapshot_local(const struct pv_resume_store *store)
{
    fallback = (struct pv_watch_page){0};
    fallback_offset = page.at.offset;
    const char *server = page.config.base;
    pv_resume_page(store, server, fallback_offset, &fallback.page);
    if (fallback_offset && !fallback.page.count) {
        fallback_offset = 0;
        pv_resume_page(store, server, 0, &fallback.page);
    }
    for (int i = 0; i < fallback.page.count; ++i) {
        struct pv_item *item = &fallback.page.items[i];
        const struct pv_resume_entry *entry = pv_resume_find(store, server, item->id);
        if (!entry) continue;
        fallback.positions[i] = entry->position;
        item->resume_seconds = entry->seconds;
        item->has_watch_state = 0;
    }
}

static void show_page(struct ui *u, const struct worker *job)
{
    struct location *at = location(u);
    if (job->result && !(at->kind == WATCH && fallback.page.count)) {
        load_error(u, job->result);
        return;
    }
    u->loading = 0;
    u->local = job->result != PV_OK;
    const struct pv_watch_page *data = u->local ? &fallback : &job->list;
    u->page = data->page;
    memcpy(u->positions, data->positions, sizeof u->positions);
    at->offset = u->local ? fallback_offset : job->request.at.offset;
    int last = u->page.count - (at->kind != LIBRARIES);
    at->row = max(0, min(last, at->row));
    cover_row = 0;
}

static int dispatch(struct ui *u)
{
    int dirty = 0;
    for (int i = 0; i < 2; ++i) {
        struct worker *job = &jobs[LIST][i];
        if (!job->handle && page.generation) {
            job->request = page;
            page.generation = 0;
            job->handle = CreateThread(NULL, 0, list_worker, job, 0, NULL);
            if (!job->handle) { load_error(u, PV_OFFLINE); dirty = 1; }
        }
        job = &jobs[NEXT][i];
        if (!job->handle && upcoming.generation) {
            job->request = upcoming;
            upcoming.generation = 0;
            job->handle = CreateThread(NULL, 0, next_worker, job, 0, NULL);
            if (!job->handle) { u->next_ready = -1; dirty = 1; }
        }
        job = &jobs[COVER_ART][i];
        while (!job->handle && cover_row < u->page.count) {
            int row = cover_row++;
            const char *thumb = u->page.items[row].thumb;
            if (!thumb[0]) continue;
            job->request.generation = page_generation;
            job->request.config = page.config;
            job->request.cover.row = row;
            memcpy(job->request.cover.path, thumb, sizeof job->request.cover.path);
            job->handle = CreateThread(NULL, 0, cover_worker, job, 0, NULL);
        }
    }
    return dirty;
}

void catalog_cancel(void)
{
    ++page_generation;
    ++next_generation;
    SecureZeroMemory(&page, sizeof page);
    SecureZeroMemory(&upcoming, sizeof upcoming);
    cover_row = PV_PAGE_SIZE;
}

void catalog_load(struct ui *u, const struct pv_config *cfg, const struct pv_resume_store *store)
{
    catalog_cancel();
    u->loading = 1;
    u->error = u->local = 0;
    u->message[0] = '\0';
    u->page = (struct pv_page){0};
    memset(u->positions, 0, sizeof u->positions);
    memset(u->has_cover, 0, sizeof u->has_cover);
    if (!pv_usable_config(cfg)) { load_error(u, PV_CONFIG); return; }
    page = (struct request){.generation = page_generation, .config = *cfg, .at = *location(u)};
    if (page.at.kind == WATCH) snapshot_local(store);
    dispatch(u);
}

void catalog_next(struct ui *u, const struct pv_config *cfg)
{
    ++next_generation;
    upcoming.generation = 0;
    next_position = (struct pv_episode_position){0};
    u->next = (struct pv_item){0};
    u->next_ready = -1;
    if (u->selected.kind != PV_EPISODE || !pv_usable_config(cfg)) return;
    u->next_ready = 0;
    upcoming = (struct request){.generation = next_generation, .config = *cfg,
                                .from = {.item = u->selected, .position = u->current}};
    dispatch(u);
}

const struct pv_episode_position *catalog_next_position(void)
{
    return &next_position;
}

int catalog_poll(struct ui *u)
{
    int dirty = 0;
    for (int type = 0; type < TYPES; ++type) for (int i = 0; i < 2; ++i) {
        struct worker *job = &jobs[type][i];
        if (!job->handle || WaitForSingleObject(job->handle, 0) != WAIT_OBJECT_0) continue;
        CloseHandle(job->handle);
        job->handle = NULL;
        SecureZeroMemory(&job->request.config, sizeof job->request.config);
        if (job->request.generation != (type == NEXT ? next_generation : page_generation)) continue;
        if (type == LIST) {
            show_page(u, job);
        } else if (type == NEXT) {
            u->next_ready = -1;
            if (!job->result && job->next.episode.id[0]) {
                next_position = job->next.position;
                u->next = job->next.episode;
                u->next_ready = 1;
            }
        } else {
            int row = job->request.cover.row;
            if (job->result || row >= u->page.count) continue;
            memcpy(u->covers[row], job->pixels, COVER_BYTES);
            u->has_cover[row] = 1;
        }
        dirty = 1;
    }
    return dispatch(u) || dirty;
}

int catalog_finish(void)
{
    catalog_cancel();
    int ok = 1;
    for (int type = 0; type < TYPES; ++type) for (int i = 0; i < 2; ++i) {
        struct worker *job = &jobs[type][i];
        if (!job->handle) continue;
        if (WaitForSingleObject(job->handle, INFINITE) != WAIT_OBJECT_0) { ok = 0; continue; }
        CloseHandle(job->handle);
        job->handle = NULL;
        SecureZeroMemory(&job->request.config, sizeof job->request.config);
    }
    return ok;
}
