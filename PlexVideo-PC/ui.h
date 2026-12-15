// Native iFruit pages. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include "video_player.h"
enum { WIDTH=864, HEIGHT=1536, COVER=160, COVER_BYTES=COVER*COVER*4 };
// Match the PC Digamma menu order. These numbers are stored in prefs.bin.
enum menu_style {
    IPHONE, IPHONE_DARK, LIQUID_GLASS, LIQUID_GLASS_DARK, GOLDEN_HOUR, VICE_PINK,
    GOLDEN_HOUR_DARK, VICE_PINK_DARK, MENU_STYLES
};
enum shelf { LIBRARIES, MOVIES, SHOWS, SEASONS, EPISODES, WATCH };
enum setting { SET_STYLE, SET_ICON, SET_QUALITY, SET_VOLUME, SET_COUNT };
struct location {
    enum shelf kind;
    int offset, row;
    struct pv_item parent;
};
struct ui {
    struct location stack[4];
    enum menu_style style;
    uint8_t icon_choice; // 0 follows the theme, 1..MENU_STYLES pins a specific icon.
    int settings, setting, settings_focus;
    int depth, loading, error, local, player, paused, pad, volume, high;
    int frame_ready, seek, next_ready, autoplay, saved;
    char message[128];
    struct pv_page page;
    struct pv_episode_position positions[PV_PAGE_SIZE], current;
    struct pv_item selected, next;
    struct video_status status;
    unsigned w,h;
    uint8_t pixels[864*864*4];
    uint8_t covers[PV_PAGE_SIZE][COVER_BYTES];
    int has_cover[PV_PAGE_SIZE];
};
static inline struct location *location(struct ui *u) {return &u->stack[u->depth];}
int load_cover(const struct pv_config *config,const char *path,uint8_t *out);
const uint8_t *draw(struct ui *u);
void view_destroy(void);
