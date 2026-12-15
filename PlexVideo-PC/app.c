// Netsix for the VODKA iFruit phone. SPDX-License-Identifier: GPL-3.0-or-later
#include <windows.h>
#include <xinput.h>
#include <stdio.h>
#include "catalog.h"
#include "history.h"
#include "quiet_pad.h"

static struct ui u;
static int initialized;
static struct pv_config cfg;
static struct pv_resume_store store;
static char root[MAX_PATH], resume_path[MAX_PATH], prefs[MAX_PATH], music_path[MAX_PATH];
static int visible, armed, focused, stopped, dirty;
static unsigned generation, previous;
static ULONGLONG now, check_pad, repeat_at, seek_at, update_at;
static void (*music_focus)(int);

static int paths(void)
{
    HMODULE module;
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)&u,&module)) return 0;
    DWORD n = GetModuleFileNameA(module,root,sizeof root);
    if (!n || n>=sizeof root) return 0;
    char *slash = strrchr(root,'\\');
    if (!slash || slash-root>MAX_PATH-42) return 0;
    *slash = 0;
    snprintf(resume_path,sizeof resume_path,"%s\\resume.txt",root);
    snprintf(prefs,sizeof prefs,"%s\\prefs.bin",root);
    char path[MAX_PATH];
    snprintf(path,sizeof path,"%s\\..\\Plexify\\Player.dll",root);
    n = GetFullPathNameA(path,sizeof music_path,music_path,NULL);
    if (!n || n>=sizeof music_path) music_path[0]=0;
    return 1;
}

static void preferences(int write)
{
    FILE *f=fopen(prefs,write ? "wb" : "rb");
    if (!f) return;
    if (write) {
        fputc(u.high,f);
        fputc(u.volume,f);
        fputc(u.style,f);
        fputc(u.icon_choice,f);
    } else {
        // Older profiles have quality and volume, with an optional menu style.
        int q=fgetc(f), v=fgetc(f), style=fgetc(f), icon=fgetc(f);
        if (q>=0 && q<=2 && v>=0 && v<=100) { u.high=q; u.volume=v; }
        u.style=style>=0 && style<MENU_STYLES ? (enum menu_style)style : VICE_PINK_DARK;
        u.icon_choice=icon>0 && icon<=MENU_STYLES ? (uint8_t)icon : 0;
    }
    fclose(f);
}

static void refresh(void)
{
    u.settings_focus=0;
    const char *files[]={"plex.txt","..\\Plexify\\plex.txt","..\\Spotify\\plex.txt"};
    struct pv_config next={0};
    for (size_t i=0;i<sizeof files/sizeof *files;++i) {
        char path[MAX_PATH];
        snprintf(path,sizeof path,"%s\\%s",root,files[i]);
        if (GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES) continue;
        if (pv_config_read(path,&next)) SecureZeroMemory(&next,sizeof next);
        break; // Do not silently switch accounts on an invalid override.
    }
    if (strcmp(cfg.base,next.base) || strcmp(cfg.headers,next.headers)) {
        u.depth=0;
        u.stack[0]=(struct location){0};
    }
    cfg=next;
    SecureZeroMemory(&next,sizeof next);
    catalog_load(&u,&cfg,&store);
}

static void focus(int active)
{
    if (active==focused) return;
    if (active && music_path[0]) {
        HMODULE music=GetModuleHandleA(music_path);
        if (music) music_focus=(void *)GetProcAddress(music,"plexify_video_focus");
    }
    if (music_focus) music_focus(active);
    focused=active;
}

static int64_t duration(void)
{
    return u.selected.duration_ms>0 ? u.selected.duration_ms : (int64_t)u.status.duration_seconds*1000;
}

// Only report timestamps confirmed by the decoder. A pending seek, a failed
// start or merely opening the player must never replace a resume point.
static void checkpoint(enum pv_timeline_state state,int complete)
{
    if (stopped || !u.status.has_position) return;
    int t=u.status.position_seconds;
    update_at=now+10000;
    int64_t ms=duration();
    if (complete && ms>0) t=(int)((ms+999)/1000);
    if (t<5 && !complete) return;
    history_send(&cfg,u.selected.id,state,t,ms);
    int changed=complete ? pv_resume_remove(&store,cfg.base,u.selected.id) :
        pv_resume_put(&store,cfg.base,&u.selected,&u.current,t);
    if (changed) u.saved=pv_resume_save(resume_path,&store)==0 ? 1 : -1;
    for (int i=0;i<u.page.count;++i) {
        struct pv_item *item=&u.page.items[i];
        if (item->kind==u.selected.kind && !strcmp(item->id,u.selected.id)) {
            item->resume_seconds=complete ? 0 : t;
            item->has_watch_state=1;
        }
    }
}

static void start_stream(int seconds,int pause)
{
    focus(1);
    generation=0;
    stopped=u.frame_ready=u.autoplay=0;
    u.paused=pause;
    u.seek=-1;
    update_at=now+5000;
    video_set_volume(u.volume);
    video_set_quality(u.high ? PV_QUALITY_HIGH : PV_QUALITY_STANDARD);
    video_set_direct(u.high==2);
    video_start_at(&cfg,u.selected.id,seconds);
    if (pause) video_pause(1);
    video_status(&u.status);
    dirty=1;
}

static void play(struct pv_item item,struct pv_episode_position pos,int start)
{
    u.player=1;
    u.selected=item;
    u.current=pos;
    u.saved=0;
    start_stream(start,0);
    catalog_next(&u,&cfg);
}

static void close_video(int returning)
{
    checkpoint(PV_TIMELINE_STOPPED,0);
    video_stop();
    focus(0);
    u.player=u.frame_ready=0;
    u.seek=-1;
    if (returning && location(&u)->kind==WATCH) catalog_load(&u,&cfg,&store);
}

static void advance(void)
{
    if (u.next_ready!=1) return;
    struct pv_episode_position pos=*catalog_next_position();
    struct pv_item next=u.next;
    checkpoint(PV_TIMELINE_STOPPED,0);
    play(next,pos,0);
}

static void poll_player(void)
{
    if (u.seek>=0 && now>=seek_at) {
        checkpoint(PV_TIMELINE_STOPPED,0);
        start_stream(u.seek,u.paused);
    }
    struct video_status s;
    video_status(&s);
    if (s.state!=u.status.state || s.position_seconds!=u.status.position_seconds ||
        s.audio_available!=u.status.audio_available) dirty=1;
    u.status=s;
    if (video_frame(&generation,u.pixels,&u.w,&u.h)) u.frame_ready=dirty=1;
    if (!stopped && u.seek<0 && (s.state==VIDEO_EOF || s.state==VIDEO_FAILED)) {
        int64_t ms=duration();
        int ended=s.state==VIDEO_EOF && s.has_position &&
            ms>0 && ((int64_t)s.position_seconds+4)*1000>=ms;
        checkpoint(PV_TIMELINE_STOPPED,ended);
        stopped=1;
        if (!ended && s.state==VIDEO_EOF) u.autoplay=-1;
        if (ended && u.next_ready>=0) u.autoplay=1;
        else focus(0);
        dirty=1;
    }
    if (u.autoplay==1) {
        if (u.next_ready==1) advance();
        else if (u.next_ready<0) { u.autoplay=0; focus(0); dirty=1; }
    }
    if (!stopped && now>=update_at && s.has_position && u.seek<0) {
        checkpoint(u.paused ? PV_TIMELINE_PAUSED : PV_TIMELINE_PLAYING,0);
    }
}

static void open_row(void)
{
    struct location *at=location(&u);
    enum shelf kind=WATCH;
    struct pv_item item={0};
    int i=at->row-(at->kind==LIBRARIES);
    if (i>=0) {
        if (i>=u.page.count) return;
        item=u.page.items[i];
        if (at->kind==LIBRARIES) kind=item.kind==PV_SHOW ? SHOWS : MOVIES;
        else if (at->kind==SHOWS) kind=SEASONS;
        else if (at->kind==SEASONS) kind=EPISODES;
        else {
            struct pv_episode_position pos={0};
            if (at->kind==WATCH) pos=u.positions[i];
            else if (at->kind==EPISODES) {
                const struct location *show=at-1;
                strcpy(pos.show_id,show->parent.id);
                strcpy(pos.show_title,show->parent.title);
                pos.season=at->parent;
                pos.season_index=show->offset+show->row;
                pos.episode_index=at->offset+i;
            }
            play(item,pos,item.resume_seconds);
            return;
        }
    }
    if (u.depth>=3) return;
    ++u.depth;
    *location(&u)=(struct location){.kind=kind,.parent=item};
    catalog_load(&u,&cfg,&store);
}

enum key { UP=1, DOWN=2, LEFT=4, RIGHT=8, OK=16, BACK=32, EXTRA=64, RELOAD=128, EXIT_APP=256,
           PREV_STYLE=512, NEXT_STYLE=1024, OPEN_SETTINGS=2048 };

static void adjust(enum setting setting,int step)
{
    switch (setting) {
    case SET_STYLE:
        u.style=(enum menu_style)((u.style+MENU_STYLES+step)%MENU_STYLES);
        break;
    case SET_ICON:
        u.icon_choice=(u.icon_choice+MENU_STYLES+1+step)%(MENU_STYLES+1);
        break;
    case SET_QUALITY:
        u.high=(u.high+3+step)%3;
        break;
    case SET_VOLUME:
        u.volume=max(0,min(100,u.volume+5*step));
        if (u.player) video_set_volume(u.volume);
        break;
    default: return;
    }
    preferences(1);
}

static int navigate(unsigned key)
{
    dirty=1;
    struct location *at=location(&u);
    if (key==EXIT_APP) return -1;
    if (key==BACK) {
        if (u.settings) u.settings=0;
        else if (u.player) close_video(1);
        else if (u.depth) { --u.depth; catalog_load(&u,&cfg,&store); }
        else return -1;
        return 0;
    }
    if (u.player) {
        switch (key) {
        case OK:
            if (stopped) {
                int retry=u.status.state==VIDEO_FAILED || u.autoplay<0;
                start_stream(retry ? u.status.position_seconds : 0,0);
            } else {
                u.paused=!u.paused;
                video_pause(u.paused);
                checkpoint(u.paused ? PV_TIMELINE_PAUSED : PV_TIMELINE_PLAYING,0);
            }
            break;
        case UP: case DOWN:
            adjust(SET_VOLUME,key==UP ? 1 : -1);
            break;
        case LEFT: case RIGHT: {
            int t=u.seek>=0 ? u.seek : u.status.position_seconds;
            int limit=duration()>1000 ? (int)(duration()/1000)-1 : 2592000;
            u.seek=max(0,min(limit,t+(key==RIGHT ? 10 : -10)));
            seek_at=now+300;
            break;
        }
        case EXTRA:
            checkpoint(PV_TIMELINE_STOPPED,0);
            start_stream(0,0);
            break;
        case RELOAD: advance(); break;
        }
        return 0;
    }
    // Settings sits outside the catalog stack. Pending loads may finish in
    // the background, and Back never reloads or pops the underlying page.
    if (u.settings) {
        if (key==UP || key==DOWN)
            u.setting=(u.setting+SET_COUNT+(key==UP ? -1 : 1))%SET_COUNT;
        else if (key==LEFT || key==RIGHT || key==OK)
            adjust(u.setting,key==LEFT ? -1 : 1);
        return 0;
    }
    if (key==OPEN_SETTINGS || (key==OK && u.settings_focus)) {
        u.settings=1;
        u.setting=SET_ICON;
        return 0;
    }
    if (key==RELOAD) { refresh(); return 0; }
    if (key==EXTRA) { adjust(SET_QUALITY,1); return 0; }
    if (key==PREV_STYLE || key==NEXT_STYLE) {
        adjust(SET_STYLE,key==NEXT_STYLE ? 1 : -1);
        return 0;
    }
    int root_page=at->kind==LIBRARIES, count=u.page.count+root_page;
    if (u.settings_focus) {
        if (key==UP) u.settings_focus=0;
        if (key!=LEFT && key!=RIGHT) return 0;
    }
    if (u.loading || u.error) {
        if (root_page && key==DOWN) u.settings_focus=1;
        return 0;
    }
    if (key==OK) { open_row(); return 0; }
    if (key==UP && at->row>0) --at->row;
    else if (key==DOWN && at->row+1<count) ++at->row;
    else if ((key==RIGHT || key==DOWN) && at->offset+u.page.count<u.page.total && u.page.count) {
        u.settings_focus=0;
        at->offset+=PV_PAGE_SIZE;
        at->row=root_page;
        catalog_load(&u,&cfg,&store);
    } else if ((key==LEFT || key==UP) && at->offset>=PV_PAGE_SIZE) {
        u.settings_focus=0;
        at->offset-=PV_PAGE_SIZE;
        at->row=key==UP ? PV_PAGE_SIZE-1+root_page : root_page;
        catalog_load(&u,&cfg,&store);
    } else if (root_page && key==DOWN) u.settings_focus=1;
    return 0;
}

static int controls(void)
{
    unsigned keys=0, pad=0;
    static const int commands[]={VK_UP,VK_DOWN,VK_LEFT,VK_RIGHT,VK_RETURN,VK_BACK,'X','Y',VK_ESCAPE};
    for (unsigned i=0;i<sizeof commands/sizeof *commands;++i)
        if (GetAsyncKeyState(commands[i])<0) keys|=1u<<i;
    if (GetAsyncKeyState(VK_SPACE)<0) keys|=OK;
    if (!u.player) {
        if (GetAsyncKeyState('Q')<0) keys|=PREV_STYLE;
        if (GetAsyncKeyState('E')<0) keys|=NEXT_STYLE;
        if (GetAsyncKeyState('I')<0) keys|=OPEN_SETTINGS;
    }
    for (DWORD i=0;i<XUSER_MAX_COUNT;++i) {
        XINPUT_STATE state;
        if (XInputGetState(i,&state)) continue;
        unsigned buttons=state.Gamepad.wButtons;
        pad|=(buttons&15) | ((buttons&0xf000)>>8);
        if (!u.player) {
            if (buttons&XINPUT_GAMEPAD_LEFT_SHOULDER) pad|=PREV_STYLE;
            if (buttons&XINPUT_GAMEPAD_RIGHT_SHOULDER) pad|=NEXT_STYLE;
            if (buttons&XINPUT_GAMEPAD_RIGHT_THUMB) pad|=OPEN_SETTINGS;
        }
    }
    if (now>=check_pad) { quiet_pad(PAD_STICKS,0); check_pad=now+250; }
    unsigned held=keys|pad;
    if (!armed) { armed=!held; return 0; }
    if (held && u.pad!=!!pad) { u.pad=!!pad; dirty=1; }
    unsigned hit=held&~previous;
    if (held!=previous) repeat_at=now+400;
    else if (held && now>=repeat_at) { hit|=held&15; repeat_at=now+150; }
    previous=held;
    if (hit) {
        unsigned key=hit&EXIT_APP ? EXIT_APP : hit&BACK ? BACK : hit&-hit;
        if (key>=OK) { armed=0; previous=0; }
        return navigate(key);
    }
    return 0;
}

static void hide(void)
{
    if (!visible) return;
    u.settings=u.settings_focus=0;
    if (u.player) close_video(0);
    catalog_cancel();
    quiet_pad(PAD_NORMAL,0);
    visible=0;
}

// Both codes deliver a new frame and keep the controller locked to Netsix.
// The shared renderer reloads the saved icon on the style-change frame.
enum { FRAME_PAD_LOCKED=2, FRAME_MENU_STYLE_CHANGED_LOCKED=4 };

__declspec(dllexport) int plexvideo_update_v2(int show,const uint8_t **frame)
{
    if (!show || !frame) { hide(); return 0; }
    *frame=NULL;
    now=GetTickCount64();
    if (!visible) {
        if (!paths()) return -1;
        if (!initialized) { u.pad=1; u.volume=50; u.high=1; u.seek=-1; u.style=VICE_PINK_DARK; initialized=1; }
        preferences(0);
        pv_resume_load(resume_path,&store);
        visible=dirty=1;
        previous=armed=0;
        check_pad=0;
        refresh();
    }
    int was_loading=u.loading;
    if (catalog_poll(&u)) dirty=1;
    if (was_loading && !u.loading && !u.error && location(&u)->kind!=LIBRARIES) {
        for (int i=0;i<u.page.count;++i) {
            struct pv_item *it=&u.page.items[i];
            if (it->has_watch_state || (it->kind!=PV_MOVIE && it->kind!=PV_EPISODE)) continue;
            const struct pv_resume_entry *entry=pv_resume_find(&store,cfg.base,it->id);
            if (entry) it->resume_seconds=entry->seconds;
        }
    }
    const enum menu_style previous_style=u.style;
    const uint8_t previous_icon=u.icon_choice;
    if (controls()<0) { hide(); return -1; }
    if (u.player) poll_player();
    if (!dirty) return 0;
    dirty=0;
    *frame=draw(&u);
    if (!*frame) { hide(); return -1; }
    return (u.style!=previous_style || u.icon_choice!=previous_icon)
        ? FRAME_MENU_STYLE_CHANGED_LOCKED : FRAME_PAD_LOCKED;
}

// Older phone renderers only recognize 2 as an input lock.
__declspec(dllexport) int plexvideo_update(int show,const uint8_t **frame)
{
    int result=plexvideo_update_v2(show,frame);
    return result==FRAME_MENU_STYLE_CHANGED_LOCKED ? FRAME_PAD_LOCKED : result;
}

__declspec(dllexport) void plexvideo_shutdown(void)
{
    hide();
    video_shutdown();
    catalog_finish();
    history_finish();
    view_destroy();
    SecureZeroMemory(&cfg,sizeof cfg);
}
