#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/m3u8.h"

#define ASSERT(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d): %s\n", msg, __LINE__, #cond); \
        failures++; \
    } \
} while(0)

static int test_basic_playlist(void)
{
    int failures = 0;

    const char *m3u8 =
        "#EXTM3U\n"
        "#EXT-X-TARGETDURATION:10\n"
        "#EXT-X-MEDIA-SEQUENCE:0\n"
        "#EXTINF:9.009,\n"
        "segment0.ts\n"
        "#EXTINF:9.009,\n"
        "segment1.ts\n"
        "#EXT-X-KEY:METHOD=AES-128,URI=\"https://example.com/key.bin\",IV=0x00000000000000000000000000000002\n"
        "#EXTINF:3.003,\n"
        "segment2.ts\n"
        "#EXT-X-ENDLIST\n";

    M3U8Playlist pl;
    int ret = m3u8_parse(m3u8, strlen(m3u8), "https://example.com/live/playlist.m3u8", &pl);

    ASSERT(ret == 0, "parse should succeed");
    ASSERT(pl.count == 3, "should have 3 segments");
    ASSERT(pl.is_vod == 1, "should be VOD");

    /* Segment 0: unencrypted */
    ASSERT(strcmp(pl.segments[0].url, "https://example.com/live/segment0.ts") == 0,
           "segment 0 URL");
    ASSERT(fabsf(pl.segments[0].duration - 9.009f) < 0.01f, "segment 0 duration");
    ASSERT(pl.segments[0].key_url[0] == '\0', "segment 0 not encrypted");

    /* Segment 1: unencrypted */
    ASSERT(strcmp(pl.segments[1].url, "https://example.com/live/segment1.ts") == 0,
           "segment 1 URL");
    ASSERT(pl.segments[1].key_url[0] == '\0', "segment 1 not encrypted");

    /* Segment 2: encrypted */
    ASSERT(strcmp(pl.segments[2].url, "https://example.com/live/segment2.ts") == 0,
           "segment 2 URL");
    ASSERT(fabsf(pl.segments[2].duration - 3.003f) < 0.01f, "segment 2 duration");
    ASSERT(strcmp(pl.segments[2].key_url, "https://example.com/key.bin") == 0,
           "segment 2 key URL");
    ASSERT(pl.segments[2].has_iv == 1, "segment 2 has explicit IV");
    ASSERT(pl.segments[2].iv[15] == 0x02, "segment 2 IV last byte");
    ASSERT(pl.segments[2].iv[0] == 0x00, "segment 2 IV first byte");

    m3u8_free(&pl);

    return failures;
}

static int test_master_playlist(void)
{
    int failures = 0;

    const char *m3u8 =
        "#EXTM3U\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=800000\n"
        "low/playlist.m3u8\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=2000000\n"
        "high/playlist.m3u8\n";

    M3U8Playlist pl;
    int ret = m3u8_parse(m3u8, strlen(m3u8), "https://cdn.example.com/live/master.m3u8", &pl);

    ASSERT(ret == 0, "parse should succeed");
    ASSERT(pl.count == -1, "should be detected as master playlist");
    ASSERT(strcmp(pl.segments[0].url, "https://cdn.example.com/live/high/playlist.m3u8") == 0,
           "should select highest bandwidth variant");

    m3u8_free(&pl);
    return failures;
}

static int test_sequence_iv(void)
{
    int failures = 0;

    const char *m3u8 =
        "#EXTM3U\n"
        "#EXT-X-MEDIA-SEQUENCE:5\n"
        "#EXT-X-KEY:METHOD=AES-128,URI=\"https://example.com/k\"\n"
        "#EXTINF:10.0,\n"
        "s5.ts\n"
        "#EXTINF:10.0,\n"
        "s6.ts\n"
        "#EXT-X-ENDLIST\n";

    M3U8Playlist pl;
    int ret = m3u8_parse(m3u8, strlen(m3u8), "https://example.com/pl.m3u8", &pl);

    ASSERT(ret == 0, "parse should succeed");
    ASSERT(pl.count == 2, "should have 2 segments");

    /* Segment at sequence 5 — IV should be 0x00...05 */
    ASSERT(pl.segments[0].has_iv == 0, "segment 0 should use sequence IV");
    ASSERT(pl.segments[0].iv[15] == 5, "segment 0 IV = sequence 5");
    ASSERT(pl.segments[0].iv[14] == 0, "segment 0 IV high bytes zero");

    /* Segment at sequence 6 */
    ASSERT(pl.segments[1].iv[15] == 6, "segment 1 IV = sequence 6");

    m3u8_free(&pl);
    return failures;
}

int main(void)
{
    int failures = 0;

    printf("Running M3U8 parser tests...\n");

    failures += test_basic_playlist();
    failures += test_master_playlist();
    failures += test_sequence_iv();

    if (failures == 0) {
        printf("All M3U8 tests passed!\n");
    } else {
        printf("%d M3U8 test(s) FAILED.\n", failures);
    }

    return failures ? 1 : 0;
}
