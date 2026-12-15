/* Plex Video PC. WinHTTP transport adapted from Plexify PC.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include "net.h"
#include <windows.h>
#include <winhttp.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

_Thread_local char net_why[96];

struct net_stream {
    HINTERNET session, connection, request;
    long long length, remaining;
};

static int problem(int result, const char *message)
{
    /* Only static messages and HTTP status codes may reach the UI. */
    if (result > 0) snprintf(net_why, sizeof net_why, "Plex HTTP %d", result);
    else snprintf(net_why, sizeof net_why, "%s", message);
    return result;
}

void net_close(net_stream *s)
{
    if (!s) return;
    if (s->request) WinHttpCloseHandle(s->request);
    if (s->connection) WinHttpCloseHandle(s->connection);
    if (s->session) WinHttpCloseHandle(s->session);
    free(s);
}

/* A status-only request needs no stream. Such requests are short-lived so a
 * slow timeline update cannot hold up the next report for an entire scene. */
static int request(const wchar_t *method, const char *url, const char *headers,
                   uint64_t offset, uint64_t total, net_stream **out)
{
    wchar_t full[4096], host[512], wide_headers[4096];
    URL_COMPONENTS parts = {
        .dwStructSize = sizeof parts, .lpszHostName = host, .dwHostNameLength = ARRAYSIZE(host),
        .dwUserNameLength = 1, .dwPasswordLength = 1, .dwUrlPathLength = 1
    };
    net_why[0] = 0;
    if (out) *out = NULL;
    if (!url || strpbrk(url, "\r\n\t #\\") ||
        !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, url, -1, full, ARRAYSIZE(full)) ||
        !WinHttpCrackUrl(full, 0, 0, &parts) || !parts.dwHostNameLength ||
        parts.dwUserNameLength || parts.dwPasswordLength ||
        (parts.nScheme != INTERNET_SCHEME_HTTP && parts.nScheme != INTERNET_SCHEME_HTTPS))
        return problem(NET_ESETUP, "Invalid Plex URL");
    int nch = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, headers ? headers : "",
                                  -1, wide_headers, ARRAYSIZE(wide_headers));
    if (!nch) return problem(NET_ESETUP, "Invalid Plex headers");

    net_stream *s = calloc(1, sizeof *s);
    if (!s) return problem(NET_ESETUP, "Cannot allocate HTTP request");
    int result = NET_ESETUP;
    int timeout = out ? 4000 : 2000;
    s->session = WinHttpOpen(L"PlexVideo/PC", WINHTTP_ACCESS_TYPE_NO_PROXY, NULL, NULL, 0);
    if (!s->session || !WinHttpSetTimeouts(s->session, timeout, timeout, timeout, out ? 7000 : 2500))
        goto done;
    s->connection = WinHttpConnect(s->session, host, parts.nPort, 0);
    if (!s->connection) goto done;

    /* The Plex client already encoded the path and query. No redirects,
     * automatic credentials or cookies. Keep system TLS verification on. */
    DWORD flags = WINHTTP_FLAG_ESCAPE_DISABLE | WINHTTP_FLAG_ESCAPE_DISABLE_QUERY;
    if (parts.nScheme == INTERNET_SCHEME_HTTPS) flags |= WINHTTP_FLAG_SECURE;
    const wchar_t *target = parts.dwUrlPathLength ? parts.lpszUrlPath : L"/";
    s->request = WinHttpOpenRequest(s->connection, method, target, NULL, NULL, NULL, flags);
    DWORD disable = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!s->request || !WinHttpSetOption(s->request, WINHTTP_OPTION_DISABLE_FEATURE,
                                         &disable, sizeof disable)) goto done;
    if (total) {
        wchar_t range[48];
        int n = swprintf(range, ARRAYSIZE(range), L"Range: bytes=%llu-\r\n", offset);
        if (n < 0 || (size_t)n >= ARRAYSIZE(range) ||
            !WinHttpAddRequestHeaders(s->request, range, (DWORD)n, WINHTTP_ADDREQ_FLAG_ADD)) goto done;
    }
    result = NET_ECONNECT;
    if (!WinHttpSendRequest(s->request, nch > 1 ? wide_headers : NULL, (DWORD)(nch-1),
                            NULL, 0, 0, 0) || !WinHttpReceiveResponse(s->request, NULL)) goto done;
    DWORD status, size = sizeof status;
    if (!WinHttpQueryHeaders(s->request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             NULL, &status, &size, NULL) || !status) goto done;
    if (!out || status != (total ? 206u : 200u)) {
        result = (int)status;
        goto done;
    }
    ULONGLONG length;
    size = sizeof length;
    if (WinHttpQueryHeaders(s->request, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER64,
                            NULL, &length, &size, NULL)) {
        if (length > LLONG_MAX) { result = NET_ETOOBIG; goto done; }
        s->length = (long long)length;
    } else s->length = -1;
    if (total) {
        /* Never feed an ignored seek or a mismatched byte range to the decoder. */
        wchar_t actual[96], expected[96];
        size = sizeof actual;
        int n = swprintf(expected, ARRAYSIZE(expected), L"bytes %llu-%llu/%llu",
                         offset, total - 1, total);
        if (n < 0 || (size_t)n >= ARRAYSIZE(expected) ||
            !WinHttpQueryHeaders(s->request, WINHTTP_QUERY_CONTENT_RANGE, NULL, actual, &size, NULL) ||
            _wcsicmp(actual, expected) || (s->length >= 0 && (uint64_t)s->length != total - offset))
            goto done;
        s->length = (long long)(total - offset);
    }
    s->remaining = s->length;
    *out = s;
    return 0;

done:
    net_close(s);
    if (!out && result >= 200 && result < 300) return result;
    return problem(result, result == NET_ECONNECT ? "Cannot reach Plex" :
                           result == NET_ETOOBIG ? "Plex response too large" : "HTTP setup failed");
}

int net_post_status(const char *url, const char *headers)
{
    return request(L"POST", url, headers, 0, 0, NULL);
}

int net_get_status(const char *url, const char *headers)
{
    return request(L"GET", url, headers, 0, 0, NULL);
}

int net_open(const char *url, const char *headers, net_stream **s)
{
    if (!s) return problem(NET_ESETUP, "Missing HTTP stream");
    return request(L"GET", url, headers, 0, 0, s);
}

int net_open_range(const char *url, const char *headers, uint64_t offset, uint64_t expected_length,
                   net_stream **s)
{
    if (s) *s = NULL;
    if (!s || offset >= expected_length || expected_length > LLONG_MAX)
        return problem(NET_ESETUP, "Invalid Plex byte range");
    return request(L"GET", url, headers, offset, expected_length, s);
}

long long net_length(net_stream *s)
{
    return s ? s->length : -1;
}

long net_read(net_stream *s, void *buf, size_t n)
{
    if (!s || (n && !buf)) return problem(NET_ESETUP, "Invalid stream buffer");
    if (!n || !s->remaining) return 0;
    if (n > 65536) n = 65536;
    if (s->remaining > 0 && (size_t)s->remaining < n) n = (size_t)s->remaining;
    DWORD got;
    if (!WinHttpReadData(s->request, buf, (DWORD)n, &got) || (!got && s->remaining > 0))
        return problem(NET_ECONNECT, "Plex stream interrupted");
    if (s->remaining > 0) s->remaining -= got;
    return (long)got;
}

int net_get(const char *url, const char *headers, uint8_t **out, size_t *n,
            size_t max, volatile uint32_t *got)
{
    if (got) *got = 0;
    if (out) *out = NULL;
    if (n) *n = 0;
    if (!out || !n || max == SIZE_MAX) return problem(NET_ESETUP, "Invalid HTTP buffer limit");
    net_stream *s = NULL;
    int status = net_open(url, headers, &s);
    if (status) return status;
    uint8_t *data = NULL;
    size_t used = 0, capacity = 0;
    if (s->length >= 0 && (uint64_t)s->length > max) goto oversize;
    /* Reserve one extra byte for the NUL or to detect overflow on an
     * unknown-length body. A short WinHTTP read is not an EOF. */
    for (;;) {
        if (used == capacity) {
            size_t next = capacity ? capacity * 2 : 16384;
            if (next < capacity || next > max + 1) next = max + 1;
            uint8_t *new_data = realloc(data, next);
            if (!new_data) {
                status = problem(NET_ESETUP, "Cannot allocate Plex response");
                goto done;
            }
            data = new_data;
            capacity = next;
        }
        long count = net_read(s, data + used, capacity - used);
        if (count < 0) { status = (int)count; goto done; }
        if (!count) break;
        used += (size_t)count;
        if (used > max) goto oversize;
        if (got) *got = used > UINT32_MAX ? UINT32_MAX : (uint32_t)used;
    }
    net_close(s);
    data[used] = 0;
    *out = data;
    *n = used;
    return 0;

oversize:
    status = problem(NET_ETOOBIG, "Plex response too large");
done:
    net_close(s);
    free(data);
    return status;
}
