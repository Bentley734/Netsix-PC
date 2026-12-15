// Exercise authenticated Plex timeline requests using a mock transport.
// GPL-3.0-or-later.
#include "net.h"
#include "plex_timeline.h"
#include "plex_video.h"

#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct pv_config config = {
    .base = "https://plex.test:32400",
    .headers = "X-Plex-Token: TEST_FIXTURE_ONLY\r\nX-Plex-Client-Identifier: plexvideo-fixture\r\n"
};

static struct {
    const char *query;
    int status[2], method[2], count, sent, closed;
    int quick, have_token, have_client;
    uint32_t connect_timeout, send_timeout, recv_timeout;
} mock;

static int send_request(const char *url, const char *headers, int method) {
    assert(mock.sent < mock.count && method==mock.method[mock.sent]);
    assert(!strncmp(url,config.base,strlen(config.base)));
    assert(!strcmp(url+strlen(config.base),mock.query));
    assert(!strstr(url, "TEST_FIXTURE_ONLY") && !strcmp(headers,config.headers));
    ++mock.closed;
    return mock.status[mock.sent++];
}
int net_post_status(const char *url,const char *h) {return send_request(url,h,1);}
int net_get_status(const char *url,const char *h) {return send_request(url,h,0);}

int net_get(const char *url,const char *headers,uint8_t **out,size_t *n,size_t limit,volatile uint32_t *got) {
    (void)url; (void)headers; (void)out; (void)n; (void)limit; (void)got;
    abort();
}
int net_open(const char *url,const char *headers,net_stream **stream) {
    (void)url; (void)headers; (void)stream;
    abort();
}
void net_close(net_stream *stream) { (void)stream; abort(); }

static void expect(const char *query, int first_status, int fallback_status) {
    memset(&mock, 0, sizeof mock);
    mock.query = query;
    mock.quick = 1;
    mock.method[0] = 1;
    mock.method[1] = 0;
    mock.status[0] = first_status;
    mock.status[1] = fallback_status;
    mock.count = first_status == 405 ? 2 : 1;
}

static void check_requests(void) {
    assert(mock.sent == mock.count && mock.closed == mock.count);
}

int main(void) {
    const char *playing = "/:/timeline?ratingKey=139&key=%2Flibrary%2Fmetadata%2F139"
                          "&identifier=com.plexapp.plugins.library&state=playing&time=256432&duration=2759101";
    const char *paused = "/:/timeline?ratingKey=139&key=%2Flibrary%2Fmetadata%2F139"
                         "&identifier=com.plexapp.plugins.library&state=paused&time=256432&duration=2759101";
    const char *stopped = "/:/timeline?ratingKey=139&key=%2Flibrary%2Fmetadata%2F139"
                          "&identifier=com.plexapp.plugins.library&state=stopped&time=2759101&duration=2759101";

    expect(playing, 200, 0);
    assert(pv_plex_timeline(&config, "139", PV_TIMELINE_PLAYING, 256432, 2759101) == PV_OK);
    check_requests();

    expect(paused, 405, 204);
    assert(pv_plex_timeline(&config, "139", PV_TIMELINE_PAUSED, 256432, 2759101) == PV_OK);
    check_requests();

    expect(stopped, 204, 0);
    assert(pv_plex_timeline(&config, "139", PV_TIMELINE_STOPPED, 2759501, 2759101) == PV_OK);
    check_requests();

    expect("/:/timeline?ratingKey=139&key=%2Flibrary%2Fmetadata%2F139"
           "&identifier=com.plexapp.plugins.library&state=playing&time=0", 200, 0);
    assert(pv_plex_timeline(&config, "139", PV_TIMELINE_PLAYING, 0, 0) == PV_OK);
    check_requests();

    expect(playing, 401, 0);
    assert(pv_plex_timeline(&config, "139", PV_TIMELINE_PLAYING, 256432, 2759101) == PV_AUTH);
    check_requests();

    expect(playing, 405, 403);
    assert(pv_plex_timeline(&config, "139", PV_TIMELINE_PLAYING, 256432, 2759101) == PV_AUTH);
    check_requests();

    expect(playing, 500, 0);
    assert(pv_plex_timeline(&config, "139", PV_TIMELINE_PLAYING, 256432, 2759101) == PV_OFFLINE);
    check_requests();

    expect(playing, -1, 0);
    assert(pv_plex_timeline(&config, "139", PV_TIMELINE_PLAYING, 256432, 2759101) == PV_OFFLINE);
    check_requests();

    expect(playing, 404, 0);
    assert(pv_plex_timeline(&config, "139", PV_TIMELINE_PLAYING, 256432, 2759101) == PV_RESPONSE);
    check_requests();

    memset(&mock, 0, sizeof mock);
    const struct pv_config bad_config = {.base = "https://plex.test?else=1", .headers = "mock"};
    assert(pv_plex_timeline(&bad_config, "139", PV_TIMELINE_PLAYING, 1, 1000) == PV_CONFIG);
    assert(pv_plex_timeline(&config, "1&state=stopped", PV_TIMELINE_PLAYING, 1, 1000) == PV_RESPONSE);
    assert(pv_plex_timeline(&config, "", PV_TIMELINE_PLAYING, 1, 1000) == PV_RESPONSE);
    assert(pv_plex_timeline(&config, "139", (enum pv_timeline_state)99, 1, 1000) == PV_RESPONSE);
    assert(pv_plex_timeline(&config, "139", PV_TIMELINE_PLAYING, -1, 1000) == PV_RESPONSE);
    assert(pv_plex_timeline(&config, "139", PV_TIMELINE_PLAYING, 1, -1) == PV_RESPONSE);
    check_requests();

    puts("Plex timeline and legacy GET fallback passed.");
    return 0;
}
