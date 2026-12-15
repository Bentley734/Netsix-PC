/* Opt-in test. No titles, audio, images, URLs, tokens or timeline calls. */
#include <windows.h>
#include "plex_video.h"
#include "net.h"
#include "ui.h"
#include <stdio.h>

static int pick(const struct pv_config *config,struct pv_item *video) {
    struct pv_page libs;
    int r=pv_video_libraries(config,0,&libs);
    if (r!=PV_OK) return r;
    puts("Connected to Plex.");
    for(int i=0;i<libs.count;++i) {
        struct pv_item item=libs.items[i];
        struct pv_page page;
        r=pv_library_items(config,item.id,item.kind,0,&page);
        if (r || !page.count) continue;
        item=page.items[0];
        if (item.kind==PV_SHOW) {
            if (pv_children(config,item.id,PV_SEASON,0,&page)||!page.count) continue;
            item=page.items[0];
            if (pv_children(config,item.id,PV_EPISODE,0,&page)||!page.count) continue;
            item=page.items[0];
        }
        *video=item;
        return PV_OK;
    }
    return PV_RESPONSE;
}

int main(int argc,char **argv) {
    if (argc!=2) return 1;
    struct pv_config cfg;
    struct pv_item video={0};
    int r=pv_config_read(argv[1],&cfg);
    if (!r) r=pick(&cfg,&video);
    if (r) {printf("Library unavailable (%d, %.48s).\n",r,net_why);return 2;}
    static uint8_t cover[COVER_BYTES];
    printf("Playable item found. Poster decoded: %d.\n",video.thumb[0] && !load_cover(&cfg,video.thumb,cover));
#ifdef METADATA_ONLY
    struct pv_video_request req;
    r=pv_video_prepare_quality(&cfg,video.id,0,PV_QUALITY_HIGH,&req);
    printf("720p negotiation %d.\n",r);
    if (!r) pv_video_stop_session(&req);
    return r!=0;
#else
    video_set_volume(0);
    video_set_quality(PV_QUALITY_HIGH);
    if (video_start_at(&cfg,video.id,0)) return 3;
    static uint8_t frame[VIDEO_RGBA_BYTES];
    unsigned generation=0,w=0,h=0,frames=0;
    struct video_status status={0};
    ULONGLONG end=GetTickCount64()+27000;
    int maxsec=0, audio=0;
    while (GetTickCount64()<end) {
        video_status(&status);
        if (status.state==VIDEO_FAILED || status.state==VIDEO_EOF) break;
        if(video_frame(&generation,frame,&w,&h)) ++frames;
        if(status.has_position && status.position_seconds>maxsec) maxsec=status.position_seconds;
        if(status.audio_available) audio=1;
        if(maxsec>=5 && frames>=30) break;
        Sleep(8);
    }
    video_stop();
    video_shutdown();
    printf("Decoded %u frames, %ux%u, position %d s, audio track %d, state %d.\n",frames,w,h,maxsec,audio,status.state);
    return frames>=30 && maxsec>=3 && audio ? 0:4;
#endif
}
