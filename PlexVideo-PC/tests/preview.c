// Synthetic artwork only. No network or user library access.
#include "ui.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
static struct ui screen;

static int snapshot(const char *file)
{
    const uint8_t *frame=draw(&screen);
    if (!frame) return 0;
    FILE *f=fopen(file,"wb");
    int ok=f && fwrite(frame,4,WIDTH*HEIGHT,f)==WIDTH*HEIGHT;
    if (f) fclose(f);
    return ok;
}

static void landscape(uint8_t *pixels,int w,int h,int seed)
{
    unsigned c1[]={0x4365a2,0x42173b,0x161638,0x12405c}, c2[]={0xffc497,0xff9456,0xfc6196,0x89c8bd};
    for (int y=0;y<h;++y) for (int x=0;x<w;++x) {
        double u=(double)x/h, v=(double)y/h;
        double dx=(x-w*(.61+.05*seed))/h, dy=v-.49;
        unsigned c=0;
        for (int j=0;j<3;++j) {
            int a=c1[seed]>>(8*j)&255, b=c2[seed]>>(8*j)&255;
            c|=(unsigned)(a+(b-a)*v)<<(8*j);
        }
        if (dx*dx+dy*dy<.042) c=0xffe4ad;
        if (v>.59+sin(u*7+seed)*.11+.03*cos(u*26)) c=0x583957;
        if (v>.70+sin(u*6+seed+3)*.10+.04*cos(u*23)) c=0x302848;
        if (v>.76+sin(u*7+seed+2)*.05+.015*cos(u*30)) c=0x191632;
        if (v>.83) c=y%8 ? 0x332848 : 0x522f56;
        if (v>.83 && y%6==0 && fabs(dx+.018*sin(v*210))<.15+cos(v*85)*.025) c=0xff9a7a;
        ((uint32_t *)pixels)[y*w+x]=c;
    }
}

// Compare complete native frames across styles and cache hits. The central
// video rectangle must stay bit-identical whichever chrome surrounds it.
static int themes(const char *page)
{
    uint64_t hashes[MENU_STYLES];
    for (int i=0;i<MENU_STYLES;++i) {
        screen.style=(enum menu_style)i;
        const uint8_t *p=draw(&screen);
        if (!p) return 0;
        uint64_t h=14695981039346656037ULL;
        for (int j=0;j<WIDTH*HEIGHT*4;j+=23) h=(h^p[j])*1099511628211ULL;
        for (int j=0;j<i;++j) if (hashes[j]==h) return 0;
        hashes[i]=h;
        if (screen.player) {
            // 864 x 486 synthetic sample, shown pixel for pixel.
            const uint8_t *picture=p+212*WIDTH*4;
            if (memcmp(picture,screen.pixels,WIDTH*486*4)) return 0;
            if (!draw(&screen) || memcmp(picture,screen.pixels,WIDTH*486*4)) return 0;
        }
        char file[80];
        snprintf(file,sizeof file,"build/%s-%d.bgra",page,i);
        if (!snapshot(file)) return 0;
    }
    screen.style=VICE_PINK_DARK;
    char name[80];
    snprintf(name,sizeof name,"build/%s.bgra",page);
    return snapshot(name);
}

// The icon row stays in place as the selection moves. Each slot should show
// different artwork, with exactly one accent ring around the current choice.
static int icon_picker(void)
{
    uint64_t tiles[MENU_STYLES+1];
    uint32_t accent=0;
    for (int choice=0;choice<=MENU_STYLES;++choice) {
        screen.icon_choice=(uint8_t)choice;
        const uint8_t *p=draw(&screen);
        if (!p) return 0;
        for (int i=0;i<=MENU_STYLES;++i) {
            int center=2*(56+40*i);
            uint32_t ring=((const uint32_t *)p)[2*495*WIDTH+center];
            if (!choice && !i) accent=ring;
            if ((ring==accent)!=(choice==i)) {
                fprintf(stderr,"Wrong ring at %d for choice %d\n",i,choice);
                return 0;
            }
            uint64_t hash=0;
            for (int y=2*505;y<2*523;++y)
                for (int x=center-18;x<center+18;++x)
                    hash=hash*131+((const uint32_t *)p)[y*WIDTH+x];
            if (!choice) {
                for (int j=0;j<i;++j) if (tiles[j]==hash) {
                    fprintf(stderr,"Duplicate icon slots %d and %d\n",i,j);
                    return 0;
                }
                tiles[i]=hash;
            } else if (tiles[i]!=hash) {
                fprintf(stderr,"Icon %d changed for choice %d\n",i,choice);
                return 0;
            }
        }
    }
    screen.pad=0;
    screen.icon_choice=LIQUID_GLASS_DARK+1;
    int ok=snapshot("build/fixed-icon.bgra");
    screen.pad=1;
    screen.icon_choice=0;
    return ok;
}

// Changing the icon alone must invalidate the cached playback header, even
// when the player returns to the same title with unchanged theme and quality.
static int pinned_icons(void)
{
    uint64_t headers[MENU_STYLES+1];
    for (int choice=0;choice<=MENU_STYLES;++choice) {
        screen.icon_choice=(uint8_t)choice;
        const uint8_t *p=draw(&screen);
        if (!p || memcmp(p+212*WIDTH*4,screen.pixels,WIDTH*486*4)) return 0;
        uint64_t hash=0;
        for (int y=44;y<120;++y)
            for (int x=44*4;x<120*4;++x) hash=hash*131+p[y*WIDTH*4+x];
        for (int prev=1;prev<choice;++prev) if (headers[prev]==hash) return 0;
        headers[choice]=hash;
    }
    screen.icon_choice=0;
    return headers[0]==headers[screen.style+1];
}

int main(void)
{
    screen.pad=1;
    screen.high=1;
    screen.seek=-1;
    screen.volume=50;
    screen.page=(struct pv_page){4,4,{{.title="Movies"},{.title="TV Shows",.kind=PV_SHOW},
        {.title="Documentaries"},{.title="Miniseries",.kind=PV_SHOW}}};
    if (!themes("home")) return 1;
    screen.settings_focus=1;
    if (!snapshot("build/settings-button.bgra")) return 1;
    screen.settings_focus=0;
    screen.settings=1;
    screen.setting=SET_ICON;
    if (!themes("settings") || !icon_picker()) return 1;
    for (int i=0; i<SET_COUNT; ++i) {
        screen.setting=i;
        char file[72];
        snprintf(file,sizeof file,"build/option-%d.bgra",i);
        if (!snapshot(file)) return 1;
    }
    screen.settings=0;
    screen.depth=1;
    screen.stack[1]=(struct location){.kind=MOVIES,.parent={.title="Movies"},.row=1};
    screen.page=(struct pv_page){4,28,{{.title="Beyond the Bay",.duration_ms=6490000},
        {.title="Chasing Daylight",.duration_ms=5870000,.resume_seconds=2036},
        {.title="Midnight Radio",.duration_ms=7200000},{.title="The Quiet Coast",.duration_ms=5140000}}};
    for (int i=0;i<4;++i) {screen.has_cover[i]=1; landscape(screen.covers[i],COVER,COVER,i);}
    if (!themes("list")) return 1;
    screen.player=screen.frame_ready=1;
    screen.selected=screen.page.items[1];
    screen.status=(struct video_status){.state=VIDEO_PLAYING,.audio_available=1,.position_seconds=2036};
    screen.w=864; screen.h=486;
    landscape(screen.pixels,864,486,1);
    if (!themes("player") || !pinned_icons()) return 1;
    screen.pad=0;
    screen.w=screen.h=864;
    screen.next_ready=1;
    strcpy(screen.next.title,"Island Lights");
    landscape(screen.pixels,864,864,3);
    if (!snapshot("build/square.bgra")) return 1;
    screen.player=0;
    screen.error=-2;
    strcpy(screen.message,"Plex refused access. Check your Plex token.");
    screen.page=(struct pv_page){0};
    for (int i=0;i<MENU_STYLES;++i) {
        screen.style=(enum menu_style)i;
        if (!draw(&screen)) return 1;
    }
    if (!snapshot("build/error.bgra")) return 1;
    puts("All eight Netsix themes verified in Libraries, Settings, title lists and playback. Video pixels unchanged.");
    view_destroy();
    return 0;
}
