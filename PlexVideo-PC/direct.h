// Resolve a direct stream from the selected title's Plex metadata. GPL-3.0-or-later.
#pragma once
#include "plex_video.h"

int pv_video_prepare_direct(const struct pv_config *config, const char *video_id,
                            struct pv_video_request *request);
