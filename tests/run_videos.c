#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "hls2mp4.h"

static void on_progress(int done, int total, void *ud)
{
    const char *name = (const char *)ud;
    printf("  [%s] %d/%d segments\r", name, done, total);
    fflush(stdout);
}

static void on_log(const char *msg, void *ud)
{
    const char *name = (const char *)ud;
    printf("  [%s] %s\n", name, msg);
}

typedef struct {
    const char *url;
    const char *label;
} VideoEntry;

int main(void)
{
    VideoEntry videos[] = {
        // { "https://d27w4lh5yxylh4.cloudfront.net/c17b25bf-c85b-4679-987c-eec6ee712ffc/hls/1718726961938-780392657028.m3u8", "video1_cloudfront" },
        { "https://vod-v3-prod.prod.aws.the8app.com/c82225eb-8f30-4d6a-9fe6-a18c4823148f/hls/1749885188315-1240449479495.m3u8", "video2_640x1138" },
        // { "https://vod-v3-prod.prod.aws.the8app.com/099a48e1-a6d1-42ee-96eb-4fd049b9fe56/hls/1749721570416-video.m3u8", "video3_1916x1078" },
        // { "https://vod-prod.prod.aws.the8app.com/a6669e81-838c-4e69-a63d-17e1e107a22d/hls/1739724774388-1000001435_1739724772783.m3u8", "video4_576x1024" },
        // { "https://vod-prod.prod.aws.the8app.com/c1876ba1-3808-45b5-8c7c-fd16daf61e98/hls/1723379057795-1329134299537.m3u8", "video5_1080x1920" },
        // { "https://vod-prod.prod.aws.the8app.com/4146ea75-41e9-4303-9ddb-2960c3da8d73/hls/1740207690455-1000001553_1740207688495.m3u8", "video7_576x1028" },
        // { "https://vod-v3-prod.prod.aws.the8app.com/f1108853-8da6-46a2-9223-b8a5d26ad82f/hls/1749481243649-509490515582.m3u8", "video8_960x720" },
        // { "https://vod-v3-prod.prod.aws.the8app.com/ef340278-60ba-4510-8d3a-05b72652783c/hls/1749151593282-video.m3u8", "video9_480x848" },
    };

    int count = sizeof(videos) / sizeof(videos[0]);
    int passed = 0;
    int failed = 0;

    /* Create output directory */
    mkdir("output_mp4", 0755);

    printf("=== hls2mp4 Integration Test: %d videos ===\n\n", count);

    for (int i = 0; i < count; i++) {
        char output_path[512];
        snprintf(output_path, sizeof(output_path), "output_mp4/%s.mp4", videos[i].label);

        printf("[%d/%d] %s\n", i + 1, count, videos[i].label);
        printf("  URL: %s\n", videos[i].url);

        hls2mp4_options opts;
        memset(&opts, 0, sizeof(opts));
        opts.input_url = videos[i].url;
        opts.output_path = output_path;
        opts.on_progress = on_progress;
        opts.on_log = on_log;
        opts.userdata = (void *)videos[i].label;
        opts.timeout_ms = 30000;
        opts.max_retries = 3;

        int ret = hls2mp4_convert(&opts);

        if (ret == HLS2MP4_OK) {
            /* Validate the output file */
            struct stat st;
            if (stat(output_path, &st) == 0 && st.st_size > 0) {
                /* Check MP4 header (ftyp box) */
                FILE *fp = fopen(output_path, "rb");
                int valid_mp4 = 0;
                if (fp) {
                    uint8_t header[8];
                    if (fread(header, 1, 8, fp) == 8) {
                        /* MP4 files start with a box: [size][type]
                           type should be 'ftyp' at offset 4 */
                        if (header[4] == 'f' && header[5] == 't' &&
                            header[6] == 'y' && header[7] == 'p') {
                            valid_mp4 = 1;
                        }
                    }
                    fclose(fp);
                }

                if (valid_mp4) {
                    printf("  PASS: %s (%.1f KB, valid MP4)\n\n",
                           output_path, (double)st.st_size / 1024.0);
                    passed++;
                } else {
                    printf("  FAIL: %s (%.1f KB, NOT a valid MP4 — missing ftyp box)\n\n",
                           output_path, (double)st.st_size / 1024.0);
                    failed++;
                }
            } else {
                printf("  FAIL: Output file missing or empty\n\n");
                failed++;
            }
        } else {
            printf("  FAIL: %s (error: %s)\n\n", videos[i].label, hls2mp4_error_string(ret));
            failed++;
        }
    }

    printf("=== Results: %d passed, %d failed out of %d ===\n", passed, failed, count);
    return (failed > 0) ? 1 : 0;
}
