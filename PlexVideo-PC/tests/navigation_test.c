/* Real phone update, controls, preferences and resume storage. The test
 * executable runs beside disposable fixtures and needs no game or Plex.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <windows.h>
#include <xinput.h>
#include <stdio.h>
#include "../quiet_pad.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr,"navigation_test.c:%d: %s\n",__LINE__,#c); exit(1); } } while (0)
static char fixture[MAX_PATH];
static ULONGLONG clock_ms=1000;
static WORD buttons;
static int key_down, loads, libraries=2;

static void cleanup(void)
{
    char path[MAX_PATH];
    snprintf(path,sizeof path,"%s\\prefs.bin",fixture);
    DeleteFileA(path);
    snprintf(path,sizeof path,"%s\\resume.txt",fixture);
    DeleteFileA(path);
    if (!RemoveDirectoryA(fixture)) fprintf(stderr,"Could not remove %s\n",fixture);
}

static void setup(void)
{
    char exe[MAX_PATH];
    DWORD n=GetModuleFileNameA(NULL,exe,sizeof exe);
    CHECK(n && n<sizeof exe && strrchr(exe,'\\'));
    *strrchr(exe,'\\')=0;
    CHECK(snprintf(fixture,sizeof fixture,"%s\\navigation-%lu",exe,GetCurrentProcessId())<MAX_PATH-42);
    CHECK(CreateDirectoryA(fixture,NULL));
    CHECK(!atexit(cleanup));
}

static DWORD gamepad(DWORD slot,XINPUT_STATE *state)
{
    if (slot!=2) return ERROR_DEVICE_NOT_CONNECTED;
    *state=(XINPUT_STATE){.Gamepad={.wButtons=buttons}};
    return ERROR_SUCCESS;
}

#define quiet_pad(mode,held) ((void)&quiet_pad)
#define GetAsyncKeyState(k) ((k)==key_down ? -1 : 0)
#define XInputGetState gamepad
#define GetTickCount64() clock_ms
#define GetModuleFileNameA(module,buf,len) ((void)(module),(DWORD)snprintf(buf,len,"%s\\Player.dll",fixture))
#define GetFileAttributesA(path) ((void)(path),FILE_ATTRIBUTE_NORMAL)
#include "../app.c"

static struct video_status decoded;
static enum pv_quality quality;
static int direct, volume, paused, starts, focus_state, reports, reported_seconds;
static int64_t reported_ms;
static enum pv_timeline_state reported_state;
static struct pv_episode_position following;
static const uint8_t *frame;

int pv_config_read(const char *path,struct pv_config *out)
{
    CHECK(strstr(path,"\\plex.txt"));
    *out=(struct pv_config){.base="https://fixture.invalid"};
    return PV_OK;
}

static struct pv_item item(enum pv_item_kind kind,int index)
{
    struct pv_item it={.kind=kind,.duration_ms=120000};
    snprintf(it.id,sizeof it.id,"%d",100*(kind+1)+index);
    snprintf(it.title,sizeof it.title,"Fixture %s",it.id);
    return it;
}

void catalog_load(struct ui *ui,const struct pv_config *config,const struct pv_resume_store *data)
{
    ++loads;
    struct location *at=location(ui);
    struct pv_page *page=&ui->page;
    if (at->kind==WATCH) {
        pv_resume_page(data,config->base,at->offset,page);
        for (int i=0;i<page->count;i++) {
            const struct pv_resume_entry *entry=pv_resume_find(data,config->base,page->items[i].id);
            CHECK(entry);
            page->items[i].resume_seconds=entry->seconds;
            ui->positions[i]=entry->position;
        }
    } else if (at->kind==LIBRARIES) {
        page->total=libraries;
        page->count=min(PV_PAGE_SIZE,libraries-at->offset);
        for (int i=0;i<page->count;++i)
            page->items[i]=item(i%2 ? PV_SHOW : PV_MOVIE,at->offset+i/2);
    } else {
        static const enum pv_item_kind kinds[]={PV_MOVIE,PV_MOVIE,PV_SHOW,PV_SEASON,PV_EPISODE};
        CHECK(at->kind>=MOVIES && at->kind<=EPISODES);
        page->total=7;
        page->count=min(PV_PAGE_SIZE,page->total-at->offset);
        for (int i=0;i<page->count;i++) page->items[i]=item(kinds[at->kind],at->offset+i);
    }
    at->row=max(0,min(at->row,page->count-(at->kind!=LIBRARIES)));
}
int catalog_poll(struct ui *ui) { (void)ui; return 0; }
void catalog_cancel(void) {}
int catalog_finish(void) { return 1; }
void catalog_next(struct ui *ui,const struct pv_config *config)
{
    (void)config;
    ui->next_ready=ui->selected.kind==PV_EPISODE ? 0 : -1;
}
const struct pv_episode_position *catalog_next_position(void) { return &following; }
static void next_ready(void)
{
    CHECK(!u.next_ready);
    following=u.current;
    u.next=item(PV_EPISODE,++following.episode_index);
    u.next_ready=1;
}

void history_send(const struct pv_config *config,const char *id,enum pv_timeline_state state,
                  int seconds,int64_t duration_ms)
{
    CHECK(config==&cfg && !strcmp(id,u.selected.id));
    reported_ms=duration_ms;
    ++reports;
    reported_state=state;
    reported_seconds=seconds;
}
void history_finish(void) {}
static void music(int active) { CHECK(active!=focus_state); focus_state=active; }
int video_start_at(const struct pv_config *config,const char *id,int seconds)
{
    CHECK(config==&cfg && !strcmp(id,u.selected.id) && focus_state);
    decoded=(struct video_status){.state=VIDEO_OPENING,.position_seconds=seconds};
    paused=0;
    ++starts;
    return 0;
}
void video_pause(int pause) { paused=pause; }
void video_set_volume(unsigned v) { CHECK(v<=100); volume=(int)v; }
void video_set_quality(enum pv_quality q) { quality=q; }
void video_set_direct(int active) { direct=active; }
void video_stop(void) { decoded.state=VIDEO_IDLE; }
void video_shutdown(void) {}
void video_status(struct video_status *out) { *out=decoded; }
int video_frame(unsigned *seq,uint8_t *pixels,unsigned *w,unsigned *h)
{
    (void)seq; (void)pixels; (void)w; (void)h;
    return 0;
}
const uint8_t *draw(struct ui *ui) { return ui->pixels; }
void view_destroy(void) {}

static void tick(WORD pad)
{
    buttons=pad;
    clock_ms+=10;
    int was_visible=visible;
    enum menu_style old_style=u.style;
    uint8_t old_icon=u.icon_choice;
    int result=plexvideo_update_v2(1,&frame);
    if (was_visible && (old_style!=u.style || old_icon!=u.icon_choice)) {
        CHECK(result==4 && frame==u.pixels && !u.player);
        // The icon callback reads these bytes immediately on return.
        FILE *saved_prefs=fopen(prefs,"rb");
        CHECK(saved_prefs && fgetc(saved_prefs)==u.high && fgetc(saved_prefs)==u.volume);
        CHECK(fgetc(saved_prefs)==(int)u.style && fgetc(saved_prefs)==u.icon_choice);
        CHECK(!fclose(saved_prefs));
    } else {
        CHECK((result==2 && frame==u.pixels) || (!result && !frame));
    }
}
static void tap(WORD button) { tick(button); tick(0); }
static void keyboard(int key) { key_down=key; tick(0); key_down=0; tick(0); }

static void check_styles(void)
{
    const WORD lb=XINPUT_GAMEPAD_LEFT_SHOULDER,rb=XINPUT_GAMEPAD_RIGHT_SHOULDER;
    CHECK(u.style==VICE_PINK_DARK);
    CHECK(!plexvideo_update(0,NULL));
    FILE *file=fopen(prefs,"wb");
    CHECK(file && fputc(2,file)==2 && fputc(63,file)==63 && !fclose(file));
    u.style=IPHONE;
    tick(0);
    CHECK(u.style==VICE_PINK_DARK && !u.icon_choice && u.high==2 && u.volume==63);
    int initial=loads;
    // The legacy export keeps the controller locked even on theme changes.
    buttons=rb;
    CHECK(plexvideo_update(1,&frame)==2 && frame==u.pixels && u.style==IPHONE);
    tick(0);
    tap(lb); CHECK(u.style==VICE_PINK_DARK);
    tick(rb);
    CHECK(frame && u.style==IPHONE && u.pad);
    clock_ms+=500;
    tick(rb); CHECK(!frame && u.style==IPHONE);
    tick(0);
    tap(lb); CHECK(u.style==VICE_PINK_DARK);
    u.loading=1;
    keyboard('E'); CHECK(u.style==IPHONE && !u.pad && u.loading);
    u.loading=0;
    u.error=PV_OFFLINE;
    keyboard('Q'); CHECK(u.style==VICE_PINK_DARK && u.error==PV_OFFLINE);
    u.error=0;
    for (int i=0;i<MENU_STYLES;++i) {
        tap(rb); CHECK((int)u.style==i);
    }
    keyboard('Q');
    CHECK(u.style==GOLDEN_HOUR_DARK && loads==initial && !starts);
    CHECK(!plexvideo_update(0,NULL));
    u.style=IPHONE;
    u.volume=u.high=0;
    tick(0);
    CHECK(u.style==GOLDEN_HOUR_DARK && u.high==2 && u.volume==63);
    CHECK(!plexvideo_update(0,NULL));
    file=fopen(prefs,"wb");
    CHECK(file && fwrite("\x01\x32\xff",1,3,file)==3 && !fclose(file));
    tick(0);
    CHECK(u.style==VICE_PINK_DARK && !u.icon_choice && u.high==1 && u.volume==50);
}
static void check_settings(void)
{
    const WORD r3=XINPUT_GAMEPAD_RIGHT_THUMB,a=XINPUT_GAMEPAD_A,b=XINPUT_GAMEPAD_B;
    const WORD up=XINPUT_GAMEPAD_DPAD_UP,down=XINPUT_GAMEPAD_DPAD_DOWN;
    const WORD left=XINPUT_GAMEPAD_DPAD_LEFT,right=XINPUT_GAMEPAD_DPAD_RIGHT;
    int initial=loads;
    tick(r3); CHECK(u.settings && u.setting==SET_ICON && !u.icon_choice && u.pad);
    clock_ms+=500;
    tick(r3); CHECK(!frame && !u.icon_choice);
    tick(0);
    tap(left); CHECK(u.icon_choice==MENU_STYLES);
    tap(a); CHECK(!u.icon_choice);
    for (int i=1;i<=MENU_STYLES+1;++i) {
        tap(right);
        CHECK(u.icon_choice==i%(MENU_STYLES+1) && u.style==VICE_PINK_DARK);
    }
    tap(a); tap(a); CHECK(u.icon_choice==2);
    tap(up); CHECK(u.setting==SET_STYLE);
    tap(right); CHECK(u.style==IPHONE && u.icon_choice==2);
    tap(up); CHECK(u.setting==SET_VOLUME);
    tap(left); CHECK(u.volume==45);
    tap(up); CHECK(u.setting==SET_QUALITY);
    tap(left); tap(left); CHECK(u.high==2);
    tap(XINPUT_GAMEPAD_Y); tap(XINPUT_GAMEPAD_X); keyboard('E');
    CHECK(u.settings && u.high==2 && u.style==IPHONE && loads==initial && !starts);
    // Hiding the phone dismisses Settings, preserving all four preferences.
    CHECK(!plexvideo_update_v2(0,NULL));
    u.icon_choice=u.volume=u.high=0;
    tick(0); CHECK(!u.settings && !u.settings_focus && u.icon_choice==2 && u.style==IPHONE);
    CHECK(u.high==2 && u.volume==45);
    keyboard('I'); CHECK(u.settings && u.setting==SET_ICON && !u.pad);
    keyboard(VK_DOWN); keyboard(VK_RETURN); CHECK(!u.high);
    keyboard(VK_DOWN); keyboard(VK_RIGHT); CHECK(u.volume==50);
    keyboard(VK_DOWN); keyboard(VK_LEFT); CHECK(u.setting==SET_STYLE && u.style==VICE_PINK_DARK);
    keyboard(VK_BACK); CHECK(!u.settings && !u.depth);
    CHECK(loads==initial+1 && !starts);
    CHECK(!plexvideo_update_v2(0,NULL));
    FILE *file=fopen(prefs,"wb");
    CHECK(file && fwrite("\x01\x32\x07\x09",1,4,file)==4 && !fclose(file));
    tick(0); CHECK(!u.icon_choice && u.style==VICE_PINK_DARK);

    // Down pages through the root list before reaching Settings. Focusing
    // the button never consumes a library index or changes Continue Watching.
    libraries=6;
    tap(XINPUT_GAMEPAD_Y);
    initial=loads;
    for (int i=0;i<5;++i) tap(down);
    CHECK(!u.settings_focus && location(&u)->offset==4 && location(&u)->row==1);
    tap(down); tap(down); CHECK(u.settings_focus && location(&u)->row==2);
    tap(a); CHECK(u.settings && u.setting==SET_ICON && !u.depth);
    tap(b); CHECK(!u.settings && u.settings_focus && loads==initial+1);
    tap(up); CHECK(!u.settings_focus && location(&u)->row==2);
    tap(down); tap(left); CHECK(!u.settings_focus && !location(&u)->offset && location(&u)->row==1);
    tap(up); CHECK(!location(&u)->row);

    libraries=0;
    tap(XINPUT_GAMEPAD_Y);
    initial=loads;
    tap(down); tap(a); CHECK(u.settings && !location(&u)->row);
    tap(b); tap(up); CHECK(!u.settings_focus);
    u.loading=1;
    keyboard('I'); CHECK(u.settings && u.loading);
    u.loading=0;
    u.error=PV_OFFLINE;
    keyboard(VK_BACK); CHECK(!u.settings && u.error==PV_OFFLINE);
    tap(down); tap(a); CHECK(u.settings && u.settings_focus);
    tap(b); CHECK(!u.settings && u.settings_focus && loads==initial && !starts);
    u.error=0;
    libraries=2;
    tap(XINPUT_GAMEPAD_Y); CHECK(!u.settings_focus && loads==initial+1);
}
static void position(enum video_state state,int seconds)
{
    decoded=(struct video_status){.state=state,.position_seconds=seconds,.has_position=1,.duration_seconds=120};
    tick(0);
}
static void saved(const char *id,int seconds)
{
    const struct pv_resume_entry *entry=pv_resume_find(&store,cfg.base,id);
    CHECK(seconds ? entry && entry->seconds==seconds : !entry);
}

int main(void)
{
    setup();
    CHECK(paths() && !strcmp(root,fixture));
    music_focus=music;
    const WORD a=XINPUT_GAMEPAD_A,b=XINPUT_GAMEPAD_B,x=XINPUT_GAMEPAD_X,y=XINPUT_GAMEPAD_Y;
    const WORD up=XINPUT_GAMEPAD_DPAD_UP,down=XINPUT_GAMEPAD_DPAD_DOWN;
    const WORD left=XINPUT_GAMEPAD_DPAD_LEFT,right=XINPUT_GAMEPAD_DPAD_RIGHT;
    tick(a); tick(a); tick(0); /* Phone launch button has to be released first. */
    CHECK(!u.depth && u.volume==50 && u.high==1 && !starts);
    check_styles();
    check_settings();
    tap(a); tap(a);
    CHECK(location(&u)->kind==WATCH && !u.page.count && !u.player);
    tap(b); tap(down); tap(a);
    CHECK(location(&u)->kind==MOVIES && !location(&u)->row);
    tap(right); CHECK(location(&u)->offset==4 && !location(&u)->row);
    tap(up); CHECK(!location(&u)->offset && location(&u)->row==3);
    tap(down); tap(left); CHECK(!location(&u)->offset && !location(&u)->row);
    tap(right); tap(down);
    int loaded=loads;
    tap(XINPUT_GAMEPAD_RIGHT_THUMB); CHECK(u.settings && u.setting==SET_ICON);
    tap(b); CHECK(!u.settings && !u.settings_focus && !starts);
    tap(XINPUT_GAMEPAD_RIGHT_SHOULDER);
    CHECK(u.style==IPHONE && loads==loaded && u.depth==1 && location(&u)->offset==4 && location(&u)->row==1);
    tick(a); tick(a); tick(0);
    CHECK(u.player && !strcmp(u.selected.id,"105") && starts==1 && focus_state);
    CHECK(volume==50 && quality==PV_QUALITY_HIGH && !direct);
    position(VIDEO_PLAYING,24);
    tap(XINPUT_GAMEPAD_RIGHT_THUMB); keyboard('I');
    CHECK(!u.settings && !u.icon_choice && u.pad && !frame);
    keyboard('Q'); CHECK(u.style==IPHONE && u.pad && !frame);
    tap(XINPUT_GAMEPAD_RIGHT_SHOULDER);
    CHECK(u.style==IPHONE && starts==1 && !paused && u.seek==-1 && volume==50 && !reports);
    tap(a); CHECK(paused && reported_state==PV_TIMELINE_PAUSED && reported_seconds==24);
    tap(up); CHECK(volume==55 && u.volume==55);
    tap(right); tap(right); CHECK(u.seek==44 && starts==1);
    clock_ms+=300; tick(0);
    CHECK(starts==2 && paused && decoded.position_seconds==44 && !decoded.has_position);
    tap(b);
    CHECK(!u.player && !focus_state && location(&u)->offset==4 && location(&u)->row==1);
    saved("105",24);
    tick(b); tick(b); tick(0);
    CHECK(u.depth==0 && location(&u)->row==1);
    tap(up); tap(x); CHECK(u.high==2);
    CHECK(!plexvideo_update(0,NULL));
    u.high=u.volume=0;
    u.style=VICE_PINK;
    tick(0); CHECK(u.high==2 && u.volume==55 && u.style==IPHONE);
    tap(a); tap(a);
    CHECK(u.player && location(&u)->kind==WATCH && decoded.position_seconds==24 && direct);
    int before=reports;
    decoded.state=VIDEO_FAILED; tick(0);
    CHECK(stopped && !focus_state && reports==before);
    saved("105",24);
    tap(a); CHECK(focus_state && decoded.position_seconds==24);
    tap(x); CHECK(!decoded.position_seconds && !paused);
    decoded.state=VIDEO_EOF; tick(0);
    CHECK(stopped && !focus_state && reports==before);
    saved("105",24);
    tap(b); tap(a); CHECK(decoded.position_seconds==24);
    position(VIDEO_EOF,32);
    CHECK(stopped && !focus_state && reported_state==PV_TIMELINE_STOPPED && reported_seconds==32);
    saved("105",32);
    tap(a); CHECK(decoded.position_seconds==32);
    position(VIDEO_EOF,119);
    CHECK(stopped && reported_seconds==120 && reported_ms==120000);
    saved("105",0);
    tap(b); CHECK(!u.page.count && location(&u)->kind==WATCH);
    tap(b); tap(x); CHECK(!u.high);
    tap(down); tap(down); tap(a); CHECK(location(&u)->kind==SHOWS);
    tap(down); tap(a); CHECK(location(&u)->kind==SEASONS);
    tap(right); tap(a); CHECK(location(&u)->kind==EPISODES);
    tap(right); tap(down);
    loaded=loads;
    keyboard('I'); CHECK(u.settings && u.depth==3 && u.setting==SET_ICON);
    keyboard(VK_BACK); CHECK(!u.settings && loads==loaded && u.depth==3);
    tap(a);
    CHECK(u.depth==3 && u.player && !strcmp(u.current.show_id,"201"));
    CHECK(!strcmp(u.current.season.id,"304") && u.current.season_index==4 && u.current.episode_index==5);
    CHECK(!direct && quality==PV_QUALITY_STANDARD);
    position(VIDEO_PLAYING,41); next_ready();
    tap(y); CHECK(!strcmp(u.selected.id,"406") && u.current.episode_index==6 && !decoded.position_seconds);
    saved("405",41);
    CHECK(!plexvideo_update(0,NULL) && !visible && !focus_state && !u.player && decoded.state==VIDEO_IDLE);
    tick(0); tap(b); tap(b); tap(b); tap(up); tap(up); tap(a); tap(a);
    CHECK(u.player && !strcmp(u.selected.id,"405") && decoded.position_seconds==41);
    CHECK(u.current.season_index==4 && u.current.episode_index==5);
    /* A local resume can have no metadata duration. A truncated transcode
     * without a decoder duration must not remove it or autoplay episode 6. */
    u.selected.duration_ms=0;
    next_ready();
    decoded=(struct video_status){.state=VIDEO_EOF,.position_seconds=50,.has_position=1};
    tick(0);
    CHECK(stopped && !focus_state && !strcmp(u.selected.id,"405"));
    CHECK(reported_state==PV_TIMELINE_STOPPED && reported_seconds==50 && !reported_ms);
    saved("405",50);
    tap(b); tap(a); CHECK(decoded.position_seconds==50);
    position(VIDEO_EOF,61);
    CHECK(stopped && !focus_state && !strcmp(u.selected.id,"405"));
    saved("405",61);
    tap(a); CHECK(decoded.position_seconds==61);
    position(VIDEO_EOF,120); CHECK(focus_state && stopped);
    next_ready(); tick(0);
    CHECK(focus_state && !stopped && !strcmp(u.selected.id,"406") && u.current.episode_index==6);
    saved("405",0);
    tap(b); tap(b);
    buttons=b;
    CHECK(plexvideo_update(1,&frame)==-1 && !visible && !focus_state);
    plexvideo_shutdown();
    puts("Passed phone navigation, paging, legacy preferences, Settings, theme controls, playback, resume, premature EOF and next episode");
    return 0;
}
