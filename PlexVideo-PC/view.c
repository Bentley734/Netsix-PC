// Native, opaque 864 x 1536 iFruit framebuffer. SPDX-License-Identifier: GPL-3.0-or-later
#include "ui.h"
#include <windows.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { BRAND, HEAD, TITLE, MED, BODY, SMALL, TAG, CLOCK, GLYPH, NF };
static HDC dc;
static HBITMAP bitmap,original;
static HFONT fonts[NF];
static uint32_t *pixels,*back;
static const uint8_t *icons[MENU_STYLES], *icon;
#include "themes.h"

static int cached_style=-1, cached_bottom;

static void label(int face,COLORREF c,int x,int y,int w,int h,const char *s,UINT flags)
{
    WCHAR text[512];
    if (!MultiByteToWideChar(CP_UTF8,0,s,-1,text,512)) return;
    RECT r={x*2,y*2,2*(x+w),2*(y+h)};
    SelectObject(dc,fonts[face]);
    SetTextColor(dc,c);
    DrawTextW(dc,text,-1,&r,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX|flags);
}

static void box(int x,int y,int w,int h,int r,COLORREF c)
{
    if (w<1 || h<1) return;
    SetDCBrushColor(dc,c);
    if (r>0) RoundRect(dc,2*x,2*y,2*(x+w)+1,2*(y+h)+1,r*4,r*4);
    else Rectangle(dc,2*x,2*y,2*(x+w)+1,2*(y+h)+1);
}

static void stroke(int x,int y,int x2,int y2,int width,COLORREF c)
{
    HPEN p=CreatePen(PS_SOLID,width,c);
    HGDIOBJ old=SelectObject(dc,p);
    MoveToEx(dc,2*x,2*y,NULL); LineTo(dc,2*x2,2*y2);
    SelectObject(dc,old);
    DeleteObject(p);
}

static void playmark(int x,int y,int size,COLORREF c)
{
    POINT p[]={{2*x-size,2*y-size-1},{2*x-size,2*y+size+1},{2*x+size+3,2*y}};
    SetDCBrushColor(dc,c);
    Polygon(dc,p,3);
}

static void brand_icon(const uint8_t *source,int x,int y,int size)
{
    if (!source) return;
    GdiFlush();
    for (int j=0;j<size*2;++j) for (int i=0;i<size*2;++i) {
        int red=0,green=0,blue=0,alpha=0,n=0;
        for (int yy=j*128/size; yy<(j+1)*128/size; ++yy)
            for (int xx=i*128/size; xx<(i+1)*128/size; ++xx) {
                const uint8_t *rgba=source+4*(xx+256*yy);
                red+=rgba[0]; green+=rgba[1]; blue+=rgba[2]; alpha+=rgba[3]; ++n;
            }
        uint32_t *p=pixels+(y*2+j)*WIDTH+x*2+i;
        *p=mix(*p,((red/n)<<16)|((green/n)<<8)|(blue/n),alpha,255*n);
    }
}

static void brand(int x,int y,int size)
{
    brand_icon(icon,x,y,size);
}

static int init(void)
{
    static const int sizes[NF]={22,33,21,18,16,14,13,16,22};
    HMODULE m;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        (LPCSTR)&dc,&m)) return 0;
    for (int i=0;i<MENU_STYLES;++i) {
        HRSRC r=FindResourceA(m,MAKEINTRESOURCEA(101+i),RT_RCDATA);
        if (!r || SizeofResource(m,r)!=256*256*4) return 0;
        icons[i]=LockResource(LoadResource(m,r));
        if (!icons[i]) return 0;
    }
    dc=CreateCompatibleDC(NULL);
    if (!dc) goto fail;
    BITMAPINFO info={.bmiHeader={sizeof(BITMAPINFOHEADER),WIDTH,-HEIGHT,1,32,BI_RGB,0,0,0,0,0}};
    bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void **)&pixels,NULL,0);
    if (!bitmap || !pixels) goto fail;
    original=SelectObject(dc,bitmap);
    SelectObject(dc,GetStockObject(NULL_PEN));
    SelectObject(dc,GetStockObject(DC_BRUSH));
    SetBkMode(dc,TRANSPARENT);
    for (int i=0;i<NF;++i) {
        int weight=i<=TITLE ? FW_BOLD : i==BODY || i==SMALL || i==GLYPH ? FW_NORMAL : FW_SEMIBOLD;
        fonts[i]=CreateFontW(-2*sizes[i],0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,
            ANTIALIASED_QUALITY,DEFAULT_PITCH,i==GLYPH ? L"Segoe MDL2 Assets" : L"Segoe UI");
        if (!fonts[i]) goto fail;
    }
    back=malloc(WIDTH*HEIGHT*4);
    if (!back) goto fail;
    return 1;
fail:
    view_destroy();
    return 0;
}

void view_destroy(void)
{
    if (original) SelectObject(dc,original);
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    for (int i=0;i<NF;++i) { if (fonts[i]) DeleteObject(fonts[i]); fonts[i]=NULL; }
    destroy_glass();
    destroy_coast();
    cached_style=-1;
    free(back);
    back=pixels=NULL; original=bitmap=NULL; dc=NULL;
}

// Panels and content share Digamma's palette. Keep Netsix's own icon,
// stream quality, navigation hints and media glyphs in every theme.
static void panel(int x,int y,int w,int h,int radius,int selected)
{
    if (is_glass(style)) lens(x,y,w,h,radius,selected);
    else if (is_coast(style)) coast_panel(x,y,w,h,radius,selected);
    else round_box(x,y,w,h,radius,selected ? look->focus : look->panel);
}

static void header(struct ui *u)
{
    int y=u->player ? 22 : 16;
    brand(22,y,38);
    label(BRAND,is_coast(style) ? INK(0xffffff) : look->text,70,y-2,200,40,"Netsix",0);
    int direct=u->high==2 && (!u->player || u->status.direct || u->status.state==VIDEO_OPENING);
    panel(316,y+2,94,33,16,0);
    for (int i=0;i<3;++i)
        round_box(330+5*i,y+25-5-4*i,3,5+4*i,1,i==2 && !u->high ? look->line : look->accent);
    label(CLOCK,look->text,347,y+1,55,33,direct ? "Direct" : u->high ? "720p" : "360p",DT_CENTER);
}

static void cap(int x,int y,int size,const char *button)
{
    round_box(x,y,size,26,is_glass(style) ? 13 : 8,look->key);
    label(CLOCK,look->accent,x,y-1,size,26,button,DT_CENTER);
}

static void key(int x,int y,int width,const char *button,const char *action)
{
    int size=strlen(button)>1 ? 53 : 27;
    cap(x,y,size,button);
    label(CLOCK,look->text,x+size+7,y-1,width-size-7,26,action,0);
}

static int fixed_icon(const struct ui *u)
{
    return u->icon_choice>0 && u->icon_choice<=MENU_STYLES;
}

static const char *icon_name(const struct ui *u)
{
    return fixed_icon(u) ? style_names[u->icon_choice-1] : "Match theme";
}

static void icon_picker(const struct ui *u)
{
    int choice=fixed_icon(u) ? u->icon_choice : 0;
    char count[16];
    snprintf(count,sizeof count,"%d / %d",choice+1,MENU_STYLES+1);
    label(MED,look->text,36,424,289,32,icon_name(u),0);
    label(CLOCK,look->accent,325,424,71,32,count,DT_RIGHT);
    for (int i=0;i<=MENU_STYLES;++i) {
        int x=36+40*i;
        if (choice==i) round_box(x,494,40,40,20,look->accent);
        // A constant base keeps the selection ring out of translucent pixels.
        round_box(x+2,496,36,36,18,look->panel);
        if (i) brand_icon(icons[i-1],x+2,496,36);
        else label(GLYPH,look->accent,x,494,40,40,"\uE71B",DT_CENTER);
    }
    label(SMALL,look->secondary,26,568,380,32,choice ?
        "Keep this icon when the menu style changes." : "The icon follows your menu style.",DT_CENTER);
}

static void style_picker(void)
{
    char count[16];
    snprintf(count,sizeof count,"%u / %d",(unsigned)style+1,MENU_STYLES);
    label(MED,look->text,36,424,289,32,style_names[style],0);
    label(CLOCK,look->accent,325,424,71,32,count,DT_RIGHT);
    for (int i=0;i<MENU_STYLES;++i) {
        const struct palette *p=palettes+i;
        int x=33+46*i;
        COLORREF top=p->background, bottom=top;
        if (is_coast(i)) { top=INK(shores[i].sky[0]); bottom=INK(shores[i].sky[3]); }
        if (is_glass(i)) top=i==LIQUID_GLASS ? INK(0x219bcb) : INK(0x5353b9);
        round_box(x-2,477,42,72,11,i==(int)style ? look->accent : look->line);
        surface(x+1,480,36,66,8,8,top,bottom);
        round_box(x+6,488,18,3,1,is_coast(i) ? INK(0xffffff) : p->text);
        round_box(x+5,497,28,12,4,p->focus);
        round_box(x+5,512,28,12,4,p->panel);
        round_box(x+11,530,16,9,4,p->accent);
    }
    label(SMALL,look->secondary,26,568,380,32,"The splash screen follows your menu style.",DT_CENTER);
}

static void settings_page(const struct ui *u)
{
    static const char *names[SET_COUNT]={"Menu style","App icon","Video quality","Volume"};
    static const char *symbols[SET_COUNT]={"\uE790","\uE8B9","\uE714","\uE995"};
    static const char *quality[]={"360p","720p","Direct"};
    static const char *detail[]={"Lower bandwidth at up to 1.5 Mbps.",
        "Stream at up to 4 Mbps.","Play the original file when supported."};
    char volume[12];
    snprintf(volume,sizeof volume,"%d%%",u->volume);
    int mode=(unsigned)u->high<3 ? u->high : 1;
    const char *values[SET_COUNT]={style_names[style],icon_name(u),quality[mode],volume};
    label(HEAD,is_coast(style) ? INK(0xffffff) : look->text,23,55,386,49,"Settings",0);
    label(BODY,is_coast(style) ? INK(0xfff1f1) : look->secondary,24,103,382,26,"Saved automatically",0);
    for (int i=0;i<SET_COUNT;++i) {
        int y=140+64*i, active=i==u->setting;
        COLORREF ink=active ? look->on_focus : look->accent;
        panel(18,y,396,56,18,active);
        label(GLYPH,ink,27,y,48,56,symbols[i],DT_CENTER);
        label(MED,active ? look->on_focus : look->text,79,y,145,56,names[i],0);
        label(CLOCK,ink,219,y,173,56,values[i],DT_RIGHT);
    }
    panel(18,405,396,218,23,0);
    if (u->setting==SET_ICON) icon_picker(u);
    else if (u->setting==SET_STYLE) style_picker();
    else if (u->setting==SET_VOLUME) {
        label(MED,look->text,36,424,277,32,"Netsix volume",0);
        label(CLOCK,look->accent,325,424,71,32,volume,DT_RIGHT);
        int fill=u->volume*300/100;
        round_box(66,510,300,8,4,look->line);
        if (fill) round_box(66,510,fill,8,4,look->accent);
        round_box(56+fill,504,20,20,10,look->accent);
        label(SMALL,look->secondary,26,568,380,32,"Changes video volume only.",DT_CENTER);
    } else {
        label(MED,look->text,36,424,329,32,"Video quality",0);
        for (int i=0;i<3;++i) {
            int x=36+122*i;
            round_box(x,489,116,50,16,i==mode ? look->focus : look->key);
            label(MED,i==mode ? look->on_focus : look->text,x,489,116,50,quality[i],DT_CENTER);
        }
        label(SMALL,look->secondary,26,568,380,32,detail[mode],DT_CENTER);
    }
    panel(15,644,402,109,23,0);
    key(30,661,162,u->pad ? "A" : "Enter","Change");
    key(224,661,160,u->pad ? "B" : "Bksp","Back");
    label(CLOCK,look->secondary,30,707,178,27,"↑↓  Select",0);
    label(CLOCK,look->secondary,224,707,173,27,"←→  Adjust",0);
}

static void settings_button(struct ui *u)
{
    int active=u->settings_focus;
    COLORREF ink=active ? look->on_focus : look->accent;
    panel(18,555,396,66,18,active);
    label(GLYPH,ink,36,555,50,66,"\uE713",DT_CENTER);
    label(MED,active ? ink : look->text,103,555,192,66,"Settings",0);
    cap(320,575,43,u->pad ? "R3" : "I");
    stroke(383,582,389,588,4,ink);
    stroke(389,588,383,594,4,ink);
}

static void hints(struct ui *u)
{
    int p=u->player;
    if (!p) {
        if (u->depth) {
            panel(15,574,402,179,23,0);
            key(29,593,217,u->pad ? "R3" : "I","Settings");
            box(30,636,372,1,0,look->line);
        } else panel(15,640,402,113,23,0);
    }
    const char *primary="Open";
    if (p) primary=u->status.state==VIDEO_FAILED || u->autoplay<0 ? "Retry" :
        u->status.state==VIDEO_EOF ? "Replay" : u->paused ? "Play" : "Pause";
    else if (location(u)->kind==MOVIES || location(u)->kind==EPISODES ||
             location(u)->kind==WATCH) primary="Play";
    int middle=u->pad ? 158 : 167, right=u->pad ? 289 : 296;
    int top=660, bottom=706;
    if (p || u->settings_focus || (!u->loading && !u->error && (u->page.count || !u->depth)))
        key(29,top,middle-29,u->pad ? "A" : "Enter",primary);
    key(middle,top,right-middle,u->pad ? "B" : "Bksp",p || u->depth ? "Back" : "Exit");
    key(right,top,411-right,"X",p ? "Restart" : "Quality");
    if (!p || u->next_ready==1) key(29,bottom,117,"Y",p ? "Next" : "Refresh");
    int left=p && u->next_ready!=1 ? 29 : middle;
    label(CLOCK,look->secondary,left,bottom-1,407-left,27,p ? "↑↓  Volume" : "↑↓  Browse",0);
    label(CLOCK,look->secondary,260,bottom-1,143,27,p ? "←→  Seek 10s" : "←→  Page",DT_RIGHT);
}

static void image_at(const uint8_t *src,int w,int h,int x,int y,int width,int height,int round)
{
    BITMAPINFO info={.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB,0,0,0,0,0}};
    HRGN clip=NULL;
    if (round) {
        clip=CreateRoundRectRgn(x*2,y*2,2*(x+width)+1,2*(y+height)+1,round*4,round*4);
        SelectClipRgn(dc,clip);
    }
    SetStretchBltMode(dc,round ? HALFTONE : COLORONCOLOR);
    StretchDIBits(dc,x*2,y*2,width*2,height*2,0,0,w,h,src,&info,DIB_RGB_COLORS,SRCCOPY);
    if (clip) { SelectClipRgn(dc,NULL); DeleteObject(clip); }
}

static void stamp(char *s,int seconds)
{
    if (seconds>=3600) snprintf(s,20,"%d:%02d:%02d",seconds/3600,seconds/60%60,seconds%60);
    else snprintf(s,20,"%d:%02d",seconds/60,seconds%60);
}

static void glyph(int x,int y,int kind,int watch,int active)
{
    int tv=kind!=PV_MOVIE;
    COLORREF fg=active ? look->on_focus : look->accent;
    COLORREF bg=look->key;
    if (is_coast(style)) {
        bg=active ? shores[style].badge : look->key;
        round_box(x-25,y-25,50,50,25,bg);
    } else if (!is_glass(style)) {
        COLORREF a=watch ? INK(0xffc052) : tv ? INK(0xe074ff) : INK(0x54c9ff);
        COLORREF b=watch ? INK(0xf16b11) : tv ? INK(0x8b3ae2) : INK(0x175aef);
        surface(x-25,y-25,50,50,12,12,a,b);
        fg=INK(0xffffff);
    }
    // Outlined media icons leave the panel or badge showing through.
    HPEN pen=CreatePen(PS_SOLID,4,fg);
    HGDIOBJ old_pen=SelectObject(dc,pen);
    HGDIOBJ old_fill=SelectObject(dc,GetStockObject(NULL_BRUSH));
    if (watch) Ellipse(dc,2*x-30,2*y-30,2*x+31,2*y+31);
    else if (tv) RoundRect(dc,2*x-33,2*y-26,2*x+34,2*y+20,10,10);
    else RoundRect(dc,2*x-30,2*y-27,2*x+31,2*y+28,8,8);
    SelectObject(dc,old_pen);
    SelectObject(dc,old_fill);
    DeleteObject(pen);
    if (!watch) {
        if (tv) round_box(x-8,y+13,16,2,1,fg);
        else for (int j=-10;j<11;j+=5) {
            box(x-12,y+j,2,3,0,fg); box(x+10,y+j,2,3,0,fg);
        }
    }
    playmark(x,watch || !tv ? y : y-2,watch ? 12 : 9,fg);
}

static void row(struct ui *u,int y,int h,int index)
{
    struct location *at=location(u);
    int watch=index<0, active=!u->settings_focus && index+(at->kind==LIBRARIES)==at->row;
    int center=y+h/2;
    COLORREF fg=active ? look->on_focus : look->text;
    COLORREF sub=active ? look->on_focus : look->secondary;
    struct pv_item *item=watch ? NULL : &u->page.items[index];
    if (is_glass(style) || is_coast(style)) {
        panel(18,y,396,h,is_glass(style) ? 24 : 17,active);
    } else {
        int first=index<=0, last=watch || index+1==u->page.count;
        COLORREF fill=active ? look->focus : look->panel;
        surface(18,y,396,h,first ? 17 : 0,last ? 17 : 0,fill,fill);
        if (!first && !active && (u->settings_focus || at->row!=index-1+(at->kind==LIBRARIES)))
            box(99,y,313,1,0,look->line);
    }
    int thumb=at->kind==LIBRARIES ? 56 : 76;
    if (!watch && u->has_cover[index]) image_at(u->covers[index],COVER,COVER,(at->kind==LIBRARIES ? 61 : 71)-thumb/2,center-thumb/2,thumb,thumb,13);
    else glyph(at->kind==LIBRARIES ? 61 : 71,center,item ? item->kind : 0,watch,active);
    int left=at->kind==LIBRARIES ? 103 : 122;
    label(MED,fg,left,center-25,370-left,27,watch ? "Continue Watching" : item->title,0);
    char detail[224];
    if (watch) strcpy(detail,"Pick up where you left off");
    else if (at->kind==LIBRARIES) strcpy(detail,item->kind==PV_MOVIE ? "Movie library" : "TV library");
    else if (item->kind==PV_SHOW) strcpy(detail,"Browse seasons");
    else if (item->kind==PV_SEASON) strcpy(detail,"Browse episodes");
    else {
        const char *type=item->kind==PV_MOVIE ? "Movie" : "Episode";
        if (at->kind==WATCH && u->positions[index].show_title[0]) type=u->positions[index].show_title;
        if (item->resume_seconds) {
            char t[20]; stamp(t,item->resume_seconds);
            snprintf(detail,sizeof detail,"Resume %s   ·   %s",t,type);
        } else if (item->duration_ms>0) snprintf(detail,sizeof detail,"%s   ·   %lld min",type,(long long)(item->duration_ms+59999)/60000);
        else snprintf(detail,sizeof detail,"%s",type);
    }
    label(BODY,sub,left,center+3,371-left,23,detail,0);
    if (item && item->duration_ms>0 && item->resume_seconds>0) {
        int w=(int)min(235LL,235000LL*item->resume_seconds/item->duration_ms);
        box(left,center+33,235,3,1,active ? look->faint : look->line);
        box(left,center+33,w,3,1,active ? fg : look->accent);
    }
    if (at->kind==MOVIES || at->kind==EPISODES || at->kind==WATCH) playmark(386,center,13,fg);
    else { stroke(383,center-6,389,center,4,fg); stroke(389,center,383,center+6,4,fg); }
}

static void library(struct ui *u)
{
    struct location *at=location(u);
    int home=at->kind==LIBRARIES;
    const char *title=home ? "Libraries" : at->kind==WATCH ? "Continue Watching" : at->parent.title;
    char info[180];
    COLORREF heading=is_coast(style) ? INK(0xffffff) : look->text;
    COLORREF subtitle=is_coast(style) ? INK(0xfff1f1) : look->secondary;
    label(strlen(title)>20 ? BRAND : HEAD,heading,23,55,home ? 238 : 387,49,title,0);
    const char *type=home ? "Your Plex server" : at->kind==MOVIES ? "Movies" : at->kind==SHOWS ? "TV shows" :
                    at->kind==SEASONS ? "Seasons" : at->kind==EPISODES ? "Episodes" : u->local ? "On this device" : "Recently played";
    if (u->error) strcpy(info,"Connection");
    else if (u->loading) strcpy(info,"Loading…");
    else if (at->kind==MOVIES || at->kind==SHOWS) {
        int count=u->page.total;
        snprintf(info,sizeof info,"%d title%s",count,count==1 ? "" : "s");
        if (count>4) snprintf(info+strlen(info),sizeof info-strlen(info),"   ·   Page %d of %d",at->offset/4+1,(count-1)/4+1);
    }
    else if (u->page.total>4) snprintf(info,sizeof info,"%s   ·   %d / %d",type,at->offset/4+1,(u->page.total-1)/4+1);
    else snprintf(info,sizeof info,"%s",type);
    label(BODY,subtitle,24,103,home ? 228 : 382,26,info,0);
    if (u->loading || u->error || !u->page.count) {
        if (home && !(u->loading || u->error)) row(u,138,72,-1);
        panel(18,247,396,243,23,0);
        brand(178,272,76);
        const char *headline=u->error ? u->error==PV_CONFIG ? "Connect to Plex" : "Can’t load this page" :
                              u->loading ? "Opening your library…" : "Nothing here yet";
        label(TITLE,look->text,28,358,376,36,headline,DT_CENTER);
        const char *detail=u->error ? u->message : u->loading ? "" : at->kind==WATCH ?
                           "Start a movie or episode to see it here." : "No videos found in this section.";
        label(BODY,look->secondary,28,399,376,30,detail,DT_CENTER);
        if (u->error) label(BODY,look->accent,29,436,374,27,"Press Y to try again",DT_CENTER);
    } else {
        int grouped=style==IPHONE || style==IPHONE_DARK;
        if (home) row(u,138,72,-1);
        for (int i=0;i<u->page.count;++i) {
            int h=home ? (grouped ? 80 : 74) : (grouped ? 101 : 95);
            row(u,(home ? 220 : 138)+i*(h+(grouped ? 0 : 8)),h,i);
        }
    }
}

static void background(void)
{
    if (is_coast(style)) {
        coast_background();
    } else if (is_glass(style)) {
        make_glass(style==LIQUID_GLASS_DARK);
        if (glass) memcpy(pixels,glass->full,sizeof glass->full);
        else box(0,0,432,768,0,look->background);
    } else {
        box(0,0,432,768,0,look->background);
    }
}

// Cache the frosted panels, icon and palm trees. No background effects
// depend on a decoded frame, and the film itself always has black bars.
static void player_base(struct ui *u,int lower)
{
    static int quality;
    int mode=u->high==2 && !u->status.direct && u->status.state!=VIDEO_OPENING ? 1 : u->high;
    if (cached_style==(int)style && cached_bottom==lower && quality==mode) {
        memcpy(pixels,back,WIDTH*HEIGHT*4);
        return;
    }
    background();
    header(u);
    box(0,84,432,lower-84,0,INK(0x000000));
    panel(12,lower+9,408,183,20,0);
    panel(15,649,402,102,23,0);
    GdiFlush();
    memcpy(back,pixels,WIDTH*HEIGHT*4);
    cached_style=(int)style;
    cached_bottom=lower;
    quality=mode;
}

static void playback(struct ui *u)
{
    struct video_status *s=&u->status;
    int end=s->state==VIDEO_EOF, failed=s->state==VIDEO_FAILED;
    int position=u->seek>=0 ? u->seek : s->position_seconds;
    int duration=u->selected.duration_ms>0 ? (int)(u->selected.duration_ms/1000) : s->duration_seconds;
    int width=432, height=243;
    if (u->frame_ready && u->w && u->h) {
        height=(int)(432.0*u->h/u->w+.5);
        if (height>366) { height=366; width=(int)(366.0*u->w/u->h+.5); }
    }
    int top=84, lower=top+max(height,287);
    player_base(u,lower);
    if (u->frame_ready && !failed && !end)
        image_at(u->pixels,u->w,u->h,(432-width)/2,(top+lower-height)/2,width,height,0);
    else {
        brand(184,(top+lower)/2-62,64);
        const char *txt=end ? (u->autoplay<0 ? "Playback interrupted" : "Finished") :
                        failed ? "Playback unavailable" : "Opening video…";
        label(TITLE,INK(0xffffff),15,(top+lower)/2+10,402,35,txt,DT_CENTER);
        if (failed) label(BODY,INK(0xd4d4dc),12,(top+lower)/2+48,408,29,s->message,DT_CENTER);
    }
    int y=lower+16;
    const char *status=u->seek>=0 ? "SEEKING" : failed ? "ERROR" : end ? "STOPPED" :
        u->paused ? "PAUSED" : s->state==VIDEO_OPENING ? "CONNECTING" : "NOW PLAYING";
    label(TAG,look->accent,27,y,151,23,status,0);
    const char *kind=u->selected.kind==PV_EPISODE ? u->current.show_title : "Movie";
    label(BODY,look->secondary,176,y-1,229,24,kind,DT_RIGHT);
    label(BRAND,look->text,26,y+23,380,36,u->selected.title,0);
    int progress=duration>0 ? min(378,(int)(378LL*position/duration)) : 0;
    round_box(27,y+75,378,6,3,look->line);
    if (progress) round_box(27,y+75,progress,6,min(3,progress/2),look->accent);
    round_box(21+progress,y+72,12,12,6,look->accent);
    char t[20],d[20];
    stamp(t,position); stamp(d,duration);
    label(CLOCK,look->text,27,y+86,160,23,t,0);
    label(CLOCK,look->secondary,244,y+86,161,23,duration>0 ? d : "--:--",DT_RIGHT);
    label(CLOCK,look->text,27,y+115,82,27,"Volume",0);
    round_box(105,y+126,233,6,3,look->line);
    if (u->volume) round_box(105,y+126,233*u->volume/100,6,min(3,u->volume),look->accent);
    snprintf(t,sizeof t,"%d%%",u->volume);
    label(CLOCK,look->text,341,y+115,64,27,t,DT_RIGHT);
    if (u->saved<0) label(SMALL,look->warning,27,y+144,386,25,"Couldn’t save the local resume point",0);
    else if (u->next_ready==1) {
        label(TAG,look->accent,27,y+144,71,25,"UP NEXT",0);
        label(CLOCK,look->text,99,y+143,305,26,u->next.title,0);
    } else if (y<435 && s->state==VIDEO_PLAYING && !s->audio_available) {
        label(SMALL,look->secondary,27,y+144,386,25,"No active audio track",0);
    }
}

const uint8_t *draw(struct ui *u)
{
    if (!dc && !init()) return NULL;
    GdiFlush();
    style=(unsigned)u->style<MENU_STYLES ? u->style : VICE_PINK_DARK;
    const uint8_t *selected=icons[fixed_icon(u) ? u->icon_choice-1 : (int)style];
    if (selected!=icon) {
        icon=selected;
        cached_style=-1;
    }
    look=&palettes[style];
    if (u->player) {
        playback(u);
    } else {
        background();
        header(u);
        if (u->settings) settings_page(u);
        else {
            library(u);
            if (!u->depth) settings_button(u);
        }
    }
    if (!u->settings || u->player) hints(u);
    GdiFlush();
    return (const uint8_t *)pixels;
}
