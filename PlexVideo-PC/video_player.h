// Plex Video for Windows. GPL-3.0-or-later.
#pragma once

#include <stdint.h>
#include "plex_video.h"

#define VIDEO_WIDTH 864
#define VIDEO_HEIGHT 864
#define VIDEO_RGBA_BYTES (VIDEO_WIDTH * VIDEO_HEIGHT * 4)

enum video_state {
    VIDEO_IDLE,
    VIDEO_OPENING,
    VIDEO_PLAYING,
    VIDEO_PAUSED,
    VIDEO_EOF,
    VIDEO_FAILED,
    VIDEO_STOPPING
};

struct video_status {
    enum video_state state;
    int audio_available;
    char message[128];
    // Playback position in the original title, updated at video presentation.
    int position_seconds;
    int has_position;
    int duration_seconds;  // May be zero on a live transcode. Prefer the Plex metadata.
    int direct;            // The current picture comes from the original file.
};

// Start, stop, and shutdown are called by the UI thread. Start copies the
// configuration and returns immediately. A prior stop may still be draining I/O.
int video_start(const struct pv_config *config, const char *movie_id);
int video_start_at(const struct pv_config *config, const char *movie_id, int seconds);
void video_pause(int paused);
// 0 through 100, initially 50. Only the player's audio buffer changes.
void video_set_volume(unsigned volume);
// Applies when the next stream starts.
void video_set_quality(enum pv_quality quality);
// Opt-in. Resumes, seeks and failed direct starts use the 720p transcode.
void video_set_direct(int active);
void video_stop(void);
void video_shutdown(void);
void video_status(struct video_status *out);

// Pass VIDEO_RGBA_BYTES of storage and a generation initially set to zero.
// A new frame is packed BGRA with stride width * 4. Zero means no change.
int video_frame(unsigned *generation, uint8_t *bgra, unsigned *width, unsigned *height);
