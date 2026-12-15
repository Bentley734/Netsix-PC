// Asynchronous Plex playback history. GPL-3.0-or-later.
#pragma once

#include "plex_timeline.h"

// Copies the request before returning. No network I/O on the caller's thread.
void history_send(const struct pv_config *cfg, const char *id, enum pv_timeline_state state,
                  int seconds, int64_t duration_ms);

// Drain pending reports and join the worker. Only call at shutdown, off the UI thread.
void history_finish(void);
