#include "http.h"
#include "hls2mp4.h"

#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>

/* ---------- Android CA certificate path ---------- */

#ifdef __ANDROID__
#define ANDROID_CA_BUNDLE "/system/etc/security/cacerts"
static void curl_set_android_ca(CURL *curl)
{
    curl_easy_setopt(curl, CURLOPT_CAPATH, ANDROID_CA_BUNDLE);
}
#else
static void curl_set_android_ca(CURL *curl) { (void)curl; }
#endif

/* ---------- Shared write callback ---------- */

typedef struct {
    uint8_t *data;
    size_t   size;
    size_t   capacity;
} MemBuffer;

static void membuf_init(MemBuffer *buf)
{
    buf->data = NULL;
    buf->size = 0;
    buf->capacity = 0;
}

static size_t mem_write_cb(void *contents, size_t sz, size_t nmemb, void *userp)
{
    size_t total = sz * nmemb;
    MemBuffer *buf = (MemBuffer *)userp;

    if (buf->size + total > buf->capacity) {
        size_t new_cap = (buf->capacity == 0) ? 4096 : buf->capacity;
        while (new_cap < buf->size + total)
            new_cap *= 2;
        uint8_t *tmp = (uint8_t *)realloc(buf->data, new_cap);
        if (!tmp)
            return 0;
        buf->data = tmp;
        buf->capacity = new_cap;
    }
    memcpy(buf->data + buf->size, contents, total);
    buf->size += total;
    return total;
}

/* ---------- Single-request API ---------- */

int http_get_memory(const char *url, uint8_t **out_data, size_t *out_size, int timeout_ms)
{
    if (!url || !out_data || !out_size)
        return HLS2MP4_ERR_NETWORK;

    *out_data = NULL;
    *out_size = 0;

    CURL *curl = curl_easy_init();
    if (!curl)
        return HLS2MP4_ERR_NETWORK;

    curl_set_android_ca(curl);

    MemBuffer buf;
    membuf_init(&buf);

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, mem_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &buf);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, (long)(timeout_ms > 0 ? timeout_ms : 10000));
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    CURLcode res = curl_easy_perform(curl);
    if (res != CURLE_OK) {
        free(buf.data);
        curl_easy_cleanup(curl);
        return HLS2MP4_ERR_NETWORK;
    }

    long http_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    curl_easy_cleanup(curl);

    if (http_code < 200 || http_code >= 300) {
        free(buf.data);
        return HLS2MP4_ERR_NETWORK;
    }

    *out_data = buf.data;
    *out_size = buf.size;
    return HLS2MP4_OK;
}

int http_get_file(const char *url, const char *path, int timeout_ms)
{
    if (!url || !path)
        return HLS2MP4_ERR_NETWORK;

    FILE *fp = fopen(path, "wb");
    if (!fp)
        return HLS2MP4_ERR_IO;

    CURL *curl = curl_easy_init();
    if (!curl) {
        fclose(fp);
        return HLS2MP4_ERR_NETWORK;
    }

    curl_set_android_ca(curl);

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, fp);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, (long)(timeout_ms > 0 ? timeout_ms : 10000));
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    CURLcode res = curl_easy_perform(curl);
    long http_code = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_code);
    curl_easy_cleanup(curl);
    fclose(fp);

    if (res != CURLE_OK || http_code < 200 || http_code >= 300)
        return HLS2MP4_ERR_NETWORK;

    return HLS2MP4_OK;
}

/* ---------- Session API (CURL handle reuse) ---------- */

struct HttpSession {
    CURL *curl;
    int   timeout_ms;
};

HttpSession *http_session_new(int timeout_ms)
{
    HttpSession *s = (HttpSession *)calloc(1, sizeof(HttpSession));
    if (!s) return NULL;

    s->curl = curl_easy_init();
    if (!s->curl) {
        free(s);
        return NULL;
    }
    s->timeout_ms = timeout_ms > 0 ? timeout_ms : 10000;

    curl_set_android_ca(s->curl);

    /* Configure once — these persist across requests */
    curl_easy_setopt(s->curl, CURLOPT_WRITEFUNCTION, mem_write_cb);
    curl_easy_setopt(s->curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(s->curl, CURLOPT_TIMEOUT_MS, (long)s->timeout_ms);
    curl_easy_setopt(s->curl, CURLOPT_NOSIGNAL, 1L);
    /* Enable TCP keep-alive for connection reuse */
    curl_easy_setopt(s->curl, CURLOPT_TCP_KEEPALIVE, 1L);

    return s;
}

void http_session_free(HttpSession *s)
{
    if (!s) return;
    if (s->curl) curl_easy_cleanup(s->curl);
    free(s);
}

int http_session_get(HttpSession *s, const char *url,
                     uint8_t **out_data, size_t *out_size)
{
    if (!s || !url || !out_data || !out_size)
        return HLS2MP4_ERR_NETWORK;

    *out_data = NULL;
    *out_size = 0;

    MemBuffer buf;
    membuf_init(&buf);

    curl_easy_setopt(s->curl, CURLOPT_URL, url);
    curl_easy_setopt(s->curl, CURLOPT_WRITEDATA, &buf);

    CURLcode res = curl_easy_perform(s->curl);
    if (res != CURLE_OK) {
        free(buf.data);
        return HLS2MP4_ERR_NETWORK;
    }

    long http_code = 0;
    curl_easy_getinfo(s->curl, CURLINFO_RESPONSE_CODE, &http_code);

    if (http_code < 200 || http_code >= 300) {
        free(buf.data);
        return HLS2MP4_ERR_NETWORK;
    }

    *out_data = buf.data;
    *out_size = buf.size;
    return HLS2MP4_OK;
}

/* ---------- Prefetch pipeline (curl_multi) ---------- */

#define PREFETCH_MAX_SLOTS 8

typedef struct {
    int       index;
    CURL     *easy;
    MemBuffer buf;
    int       done;       /* 1 when transfer completed */
    int       result;     /* HLS2MP4_OK or error code */
} PrefetchSlot;

struct HttpPrefetch {
    CURLM        *multi;
    PrefetchSlot  slots[PREFETCH_MAX_SLOTS];
    int           slot_count;
    int           max_concurrent;
    int           timeout_ms;
};

HttpPrefetch *http_prefetch_new(int max_concurrent, int timeout_ms)
{
    HttpPrefetch *pf = (HttpPrefetch *)calloc(1, sizeof(HttpPrefetch));
    if (!pf) return NULL;

    pf->multi = curl_multi_init();
    if (!pf->multi) {
        free(pf);
        return NULL;
    }

    /* Enable HTTP/2 multiplexing if available */
    curl_multi_setopt(pf->multi, CURLMOPT_PIPELINING, CURLPIPE_MULTIPLEX);

    if (max_concurrent < 1) max_concurrent = 4;
    if (max_concurrent > PREFETCH_MAX_SLOTS) max_concurrent = PREFETCH_MAX_SLOTS;
    pf->max_concurrent = max_concurrent;
    pf->timeout_ms = timeout_ms > 0 ? timeout_ms : 10000;
    pf->slot_count = 0;

    return pf;
}

void http_prefetch_free(HttpPrefetch *pf)
{
    if (!pf) return;
    for (int i = 0; i < pf->slot_count; i++) {
        if (pf->slots[i].easy) {
            curl_multi_remove_handle(pf->multi, pf->slots[i].easy);
            curl_easy_cleanup(pf->slots[i].easy);
        }
        free(pf->slots[i].buf.data);
    }
    if (pf->multi) curl_multi_cleanup(pf->multi);
    free(pf);
}

/* Drive the multi handle until at least one transfer completes */
static void prefetch_pump(HttpPrefetch *pf)
{
    int still_running = 0;
    curl_multi_perform(pf->multi, &still_running);

    /* Check for completed transfers */
    int msgs_left;
    CURLMsg *msg;
    while ((msg = curl_multi_info_read(pf->multi, &msgs_left)) != NULL) {
        if (msg->msg == CURLMSG_DONE) {
            CURL *easy = msg->easy_handle;
            /* Find the slot */
            for (int i = 0; i < pf->slot_count; i++) {
                if (pf->slots[i].easy == easy) {
                    pf->slots[i].done = 1;
                    if (msg->data.result != CURLE_OK) {
                        pf->slots[i].result = HLS2MP4_ERR_NETWORK;
                    } else {
                        long http_code = 0;
                        curl_easy_getinfo(easy, CURLINFO_RESPONSE_CODE, &http_code);
                        if (http_code < 200 || http_code >= 300)
                            pf->slots[i].result = HLS2MP4_ERR_NETWORK;
                        else
                            pf->slots[i].result = HLS2MP4_OK;
                    }
                    break;
                }
            }
        }
    }
}

void http_prefetch_enqueue(HttpPrefetch *pf, const char *url, int index)
{
    if (!pf || !url) return;
    if (pf->slot_count >= PREFETCH_MAX_SLOTS) return;

    PrefetchSlot *slot = &pf->slots[pf->slot_count];
    slot->index = index;
    slot->done = 0;
    slot->result = HLS2MP4_ERR_NETWORK;
    membuf_init(&slot->buf);

    slot->easy = curl_easy_init();
    if (!slot->easy) return;

    curl_set_android_ca(slot->easy);

    curl_easy_setopt(slot->easy, CURLOPT_URL, url);
    curl_easy_setopt(slot->easy, CURLOPT_WRITEFUNCTION, mem_write_cb);
    curl_easy_setopt(slot->easy, CURLOPT_WRITEDATA, &slot->buf);
    curl_easy_setopt(slot->easy, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(slot->easy, CURLOPT_TIMEOUT_MS, (long)pf->timeout_ms);
    curl_easy_setopt(slot->easy, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(slot->easy, CURLOPT_TCP_KEEPALIVE, 1L);
    /* Request HTTP/2 */
    curl_easy_setopt(slot->easy, CURLOPT_HTTP_VERSION, CURL_HTTP_VERSION_2_0);

    curl_multi_add_handle(pf->multi, slot->easy);
    pf->slot_count++;

    /* Kick off the transfer immediately */
    int still_running;
    curl_multi_perform(pf->multi, &still_running);
}

int http_prefetch_get(HttpPrefetch *pf, int index,
                      uint8_t **out_data, size_t *out_size)
{
    if (!pf || !out_data || !out_size)
        return HLS2MP4_ERR_NETWORK;

    *out_data = NULL;
    *out_size = 0;

    /* Find the slot */
    PrefetchSlot *slot = NULL;
    for (int i = 0; i < pf->slot_count; i++) {
        if (pf->slots[i].index == index) {
            slot = &pf->slots[i];
            break;
        }
    }
    if (!slot) return HLS2MP4_ERR_NETWORK;

    /* Pump until this slot is done */
    while (!slot->done) {
        int still_running = 0;
        curl_multi_perform(pf->multi, &still_running);
        if (!slot->done && still_running > 0) {
            /* Wait up to 100ms for activity */
            curl_multi_wait(pf->multi, NULL, 0, 100, NULL);
        }
        prefetch_pump(pf);
    }

    if (slot->result != HLS2MP4_OK)
        return slot->result;

    /* Transfer ownership of buffer to caller */
    *out_data = slot->buf.data;
    *out_size = slot->buf.size;
    slot->buf.data = NULL;
    slot->buf.size = 0;
    slot->buf.capacity = 0;

    return HLS2MP4_OK;
}
