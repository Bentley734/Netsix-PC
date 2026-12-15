// Menu colors and artwork from Digamma PC. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
enum { PC_WIDTH=WIDTH, PC_HEIGHT=HEIGHT };
#include "surfaces.h"

static enum menu_style style;
struct palette {
    COLORREF background, panel, line, faint, text, secondary, accent, focus, on_focus, key, warning;
};
static const struct palette palettes[] = {
    [IPHONE] = {
        INK(0xf2f2f7), INK(0xffffff), INK(0xdcdce1), INK(0x93939e), INK(0x121216),
        INK(0x5e5e69), INK(0x0065db), INK(0x0074ed), INK(0xffffff), INK(0xe1e3ed), INK(0x9e4300)
    },
    [IPHONE_DARK] = {
        INK(0x000000), INK(0x1c1c1e), INK(0x38383a), INK(0x919198), INK(0xfafafa),
        INK(0xbdbdc5), INK(0x64b5ff), INK(0x006de0), INK(0xffffff), INK(0x202d40), INK(0xffb34d)
    },
    [LIQUID_GLASS] = {
        INK(0x0a2045), INK(0x173765), INK(0x53779c), INK(0xb1d5f7), INK(0xffffff),
        INK(0xd9edff), INK(0xacfcff), INK(0xe0f6ff), INK(0x082554), INK(0x234976), INK(0xffdd92)
    },
    [LIQUID_GLASS_DARK] = {
        INK(0x070916), INK(0x191c39), INK(0x474d72), INK(0xb4b7db), INK(0xf9faff),
        INK(0xd3d8f8), INK(0xc9c0ff), INK(0xe3ddff), INK(0x191636), INK(0x2d2d53), INK(0xffbda3)
    },
    [GOLDEN_HOUR] = {
        INK(0xfff2e8), INK(0xfff6ee), INK(0xe2bdc4), INK(0x966381), INK(0x331839),
        INK(0x673759), INK(0x813055), INK(0x632967), INK(0xfffaf5), INK(0xffdbca), INK(0x9f322c)
    },
    [VICE_PINK] = {
        INK(0x310f42), INK(0x44154f), INK(0x86517d), INK(0xf4b1d6), INK(0xfff6fd),
        INK(0xffcee4), INK(0xffafd3), INK(0xffd9e7), INK(0x450e46), INK(0x682055), INK(0xffcb83)
    },
    [GOLDEN_HOUR_DARK] = {
        INK(0x0a0d1e), INK(0x17192e), INK(0x494362), INK(0xd2a995), INK(0xfff6eb),
        INK(0xe6cfcb), INK(0xffca80), INK(0xffbf72), INK(0x281526), INK(0x39293a), INK(0xffae87)
    },
    [VICE_PINK_DARK] = {
        INK(0x0e0614), INK(0x1c0d23), INK(0x593453), INK(0xe88cb8), INK(0xfff2fa),
        INK(0xeac4db), INK(0xff83bd), INK(0xff75ae), INK(0x280a20), INK(0x40172f), INK(0xffbe89)
    },
};

static int is_glass(enum menu_style s)
{
    return s == LIQUID_GLASS || s == LIQUID_GLASS_DARK;
}

static const struct palette *look;
#include "coast.h"
static const char *style_names[MENU_STYLES] = {
    "iPhone","iPhone Dark","Liquid Glass","Liquid Glass Dark","Golden Hour","Vice Pink",
    "Golden Hour Dark","Vice Pink Dark"
};

