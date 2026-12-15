/* Windows transport and Plex API checks against tests/net_test.py only.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "net.h"
#include "plex_video.h"
#include "plex_timeline.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "net_test.c:%d: %s (%s)\n", \
    __LINE__, #c, net_why); exit(1); } } while (0)

static struct pv_config config = { .headers = "X-Plex-Token: synthetic-only\r\n" };
static const char *endpoint(const char *path)
{
    static char url[512];
    int n = snprintf(url, sizeof url, "%s%s", config.base, path);
    CHECK(n > 0 && (size_t)n < sizeof url);
    return url;
}

int main(int argc, char **argv)
{
    CHECK(argc == 2 && strlen(argv[1]) < sizeof config.base);
    strcpy(config.base, argv[1]);
    const char *headers = config.headers;
    uint8_t *body;
    size_t size;
    uint32_t progress;
    net_stream *s = NULL;
    CHECK(net_open("ftp://127.0.0.1/", headers, &s) == NET_ESETUP && !s);
    CHECK(net_open("http://guest@127.0.0.1/", headers, &s) == NET_ESETUP && !s);
    CHECK(net_get(endpoint("/empty"), NULL, &body, &size, 0, &progress) == 0);
    CHECK(!progress && !size && body && !body[0]);
    free(body);
    CHECK(net_open(endpoint("/redirect"), headers, &s) == 302 && !s);
    CHECK(net_get(endpoint("/denied"), headers, &body, &size, 128, NULL) == 401);
    CHECK(!body && !size && !strstr(net_why, "synthetic-only") && !strstr(net_why, config.base));
    CHECK(net_get(endpoint("/short"), headers, &body, &size, 64, NULL) == NET_ECONNECT);
    CHECK(!body && !size);
    CHECK(net_get(endpoint("/bytes"), headers, &body, &size, 10, NULL) == NET_ETOOBIG);
    CHECK(net_get(endpoint("/chunked"), headers, &body, &size, 5, &progress) == NET_ETOOBIG);
    CHECK(!body && !size);
    CHECK(!net_get(endpoint("/chunked"), headers, &body, &size, 6, &progress));
    CHECK(progress == 6 && size == 6 && !memcmp(body, "a\0bcde\0", 7));
    free(body);
    static uint8_t bytes[140000];
    CHECK(!net_open(endpoint("/bytes"), headers, &s));
    CHECK(net_length(s) == 131072 && net_read(s, NULL, 0) == 0);
    size_t used = 0;
    for (;;) {
        long got = net_read(s, bytes + used, sizeof bytes - used);
        CHECK(got >= 0 && got <= 65536);
        if (!got) break;
        used += got;
    }
    CHECK(used == 131072 && net_length(s) == 131072);
    for (size_t i = 0; i < used; i++) CHECK(bytes[i] == (uint8_t)i);
    net_close(s);
    CHECK(!net_get(endpoint("/bytes"), headers, &body, &size, used, &progress));
    CHECK(progress == used && size == used && !body[size] && !memcmp(body, bytes, used));
    free(body);

    const uint64_t start = 1ull << 33;
    CHECK(!net_open_range(endpoint("/range"), headers, start, start+4, &s));
    CHECK(net_length(s) == 4);
    for (int i = 0; i < 4; ++i) CHECK(net_read(s, bytes+i, 1) == 1);
    CHECK(!memcmp(bytes, "tail", 4) && !net_read(s, bytes, 1));
    net_close(s);
    CHECK(net_open_range(endpoint("/range"), headers, start, start, &s) == NET_ESETUP && !s);
    CHECK(net_open_range(endpoint("/range"), headers, 0, UINT64_MAX, &s) == NET_ESETUP && !s);
    CHECK(net_open_range(endpoint("/bytes"), headers, 12, 131072, &s) == 200 && !s);
    CHECK(net_open_range(endpoint("/bad-start"), headers, start, start+4, &s) != 0 && !s);
    CHECK(net_open_range(endpoint("/bad-total"), headers, start, start+4, &s) != 0 && !s);
    CHECK(net_open_range(endpoint("/bad-length"), headers, start, start+4, &s) != 0 && !s);

    struct pv_page page;
    CHECK(!pv_video_libraries(&config, 0, &page));
    CHECK(page.count == 2 && page.items[0].kind == PV_MOVIE && page.items[1].kind == PV_SHOW);
    struct pv_video_request req;
    for (int quality = PV_QUALITY_STANDARD; quality <= PV_QUALITY_HIGH; ++quality) {
        CHECK(!pv_video_prepare_quality(&config, "123", 31, (enum pv_quality)quality, &req));
        CHECK(!net_open(req.url, req.headers, &s) && net_length(s) == -1);
        size_t received = 0;
        while (received < 4) {
            long got = net_read(s, bytes + received, sizeof bytes - received);
            CHECK(got > 0 && got <= (long)(4 - received));
            received += got;
        }
        CHECK(!memcmp(bytes, "data", 4) && !net_read(s, bytes, sizeof bytes));
        net_close(s);
        pv_video_stop_session(&req);
    }
    CHECK(!pv_plex_timeline(&config, "123", PV_TIMELINE_PLAYING, 31000, 60000));
    CHECK(!pv_plex_timeline(&config, "123", PV_TIMELINE_STOPPED, 63000, 60000));
    puts("Plex Video WinHTTP transport, library, streaming setup and timeline passed.");
    return 0;
}
