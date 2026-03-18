#include "http.h"
#include "hls2mp4.h"

#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t *data;
    size_t   size;
    size_t   capacity;
} MemBuffer;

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

int http_get_memory(const char *url, uint8_t **out_data, size_t *out_size, int timeout_ms)
{
    if (!url || !out_data || !out_size)
        return HLS2MP4_ERR_NETWORK;

    *out_data = NULL;
    *out_size = 0;

    CURL *curl = curl_easy_init();
    if (!curl)
        return HLS2MP4_ERR_NETWORK;

    MemBuffer buf;
    memset(&buf, 0, sizeof(buf));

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
