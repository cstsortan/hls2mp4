#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include "hls2mp4.h"

static void on_progress(int done, int total, void *ud)
{
    const char *name = (const char *)ud;
    printf("  [%s] %d/%d segments\r", name, done, total);
    fflush(stdout);
}

static void on_log(const char *msg, void *ud)
{
    (void)msg;
    (void)ud;
}

static double now_sec(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (double)tv.tv_sec + (double)tv.tv_usec / 1e6;
}

typedef struct {
    const char *url;
    const char *label;
} VideoEntry;

typedef struct {
    const char *label;
    double      elapsed;
    double      size_kb;
    double      duration_sec;
    int         ok;
} BenchResult;

/* Read MP4 duration from mvhd box */
static double mp4_get_duration(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;

    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    /* Scan top-level boxes for moov */
    long off = 0;
    while (off + 8 <= file_size) {
        fseek(fp, off, SEEK_SET);
        uint8_t hdr[8];
        if (fread(hdr, 1, 8, fp) != 8) break;
        uint32_t box_size = ((uint32_t)hdr[0] << 24) | ((uint32_t)hdr[1] << 16) |
                            ((uint32_t)hdr[2] << 8) | hdr[3];
        if (box_size < 8) break;

        if (hdr[4] == 'm' && hdr[5] == 'o' && hdr[6] == 'o' && hdr[7] == 'v') {
            /* Scan inside moov for mvhd */
            long moov_end = off + (long)box_size;
            long inner = off + 8;
            while (inner + 8 <= moov_end) {
                fseek(fp, inner, SEEK_SET);
                uint8_t ihdr[8];
                if (fread(ihdr, 1, 8, fp) != 8) break;
                uint32_t isize = ((uint32_t)ihdr[0] << 24) | ((uint32_t)ihdr[1] << 16) |
                                 ((uint32_t)ihdr[2] << 8) | ihdr[3];
                if (isize < 8) break;

                if (ihdr[4] == 'm' && ihdr[5] == 'v' && ihdr[6] == 'h' && ihdr[7] == 'd') {
                    /* mvhd: version(1) + flags(3) then:
                       v0: creation(4) modification(4) timescale(4) duration(4)
                       v1: creation(8) modification(8) timescale(4) duration(8) */
                    uint8_t vf[4];
                    if (fread(vf, 1, 4, fp) != 4) break;
                    uint8_t version = vf[0];

                    if (version == 0) {
                        uint8_t d[12]; /* skip create(4)+modify(4), read timescale(4) */
                        if (fread(d, 1, 12, fp) != 12) break;
                        uint32_t timescale = ((uint32_t)d[8] << 24) | ((uint32_t)d[9] << 16) |
                                             ((uint32_t)d[10] << 8) | d[11];
                        uint8_t dur[4];
                        if (fread(dur, 1, 4, fp) != 4) break;
                        uint32_t duration = ((uint32_t)dur[0] << 24) | ((uint32_t)dur[1] << 16) |
                                            ((uint32_t)dur[2] << 8) | dur[3];
                        fclose(fp);
                        return timescale ? (double)duration / (double)timescale : 0;
                    } else {
                        uint8_t d[20]; /* skip create(8)+modify(8), read timescale(4) */
                        if (fread(d, 1, 20, fp) != 20) break;
                        uint32_t timescale = ((uint32_t)d[16] << 24) | ((uint32_t)d[17] << 16) |
                                             ((uint32_t)d[18] << 8) | d[19];
                        uint8_t dur[8];
                        if (fread(dur, 1, 8, fp) != 8) break;
                        uint64_t duration = ((uint64_t)dur[0] << 56) | ((uint64_t)dur[1] << 48) |
                                            ((uint64_t)dur[2] << 40) | ((uint64_t)dur[3] << 32) |
                                            ((uint64_t)dur[4] << 24) | ((uint64_t)dur[5] << 16) |
                                            ((uint64_t)dur[6] << 8) | dur[7];
                        fclose(fp);
                        return timescale ? (double)duration / (double)timescale : 0;
                    }
                }
                inner += (long)isize;
            }
            break;
        }
        off += (long)box_size;
    }
    fclose(fp);
    return 0;
}

int main(void)
{
    VideoEntry videos[] = {
        { "https://d27w4lh5yxylh4.cloudfront.net/c17b25bf-c85b-4679-987c-eec6ee712ffc/hls/1718726961938-780392657028.m3u8", "video1_cloudfront" },
        { "https://vod-v3-prod.prod.aws.the8app.com/c82225eb-8f30-4d6a-9fe6-a18c4823148f/hls/1749885188315-1240449479495.m3u8", "video2_640x1138" },
        { "https://vod-v3-prod.prod.aws.the8app.com/099a48e1-a6d1-42ee-96eb-4fd049b9fe56/hls/1749721570416-video.m3u8", "video3_1916x1078" },
        { "https://vod-prod.prod.aws.the8app.com/a6669e81-838c-4e69-a63d-17e1e107a22d/hls/1739724774388-1000001435_1739724772783.m3u8", "video4_576x1024" },
        { "https://vod-prod.prod.aws.the8app.com/c1876ba1-3808-45b5-8c7c-fd16daf61e98/hls/1723379057795-1329134299537.m3u8", "video5_1080x1920" },
        { "https://vod-v3-prod.prod.aws.the8app.com/8e6d6514-d388-421e-aa86-a938ed2cd9e5/hls/1749647505769-video.m3u8", "video6_636x358" },
        { "https://vod-prod.prod.aws.the8app.com/4146ea75-41e9-4303-9ddb-2960c3da8d73/hls/1740207690455-1000001553_1740207688495.m3u8", "video7_576x1028" },
        { "https://vod-v3-prod.prod.aws.the8app.com/f1108853-8da6-46a2-9223-b8a5d26ad82f/hls/1749481243649-509490515582.m3u8", "video8_960x720" },
        { "https://vod-v3-prod.prod.aws.the8app.com/ef340278-60ba-4510-8d3a-05b72652783c/hls/1749151593282-video.m3u8", "video9_480x848" },
    };

    int count = sizeof(videos) / sizeof(videos[0]);
    int passed = 0;
    int failed = 0;

    BenchResult results[9];
    memset(results, 0, sizeof(results));

    mkdir("output_mp4", 0755);

    double total_start = now_sec();
    printf("=== hls2mp4 Benchmark: %d videos ===\n\n", count);

    for (int i = 0; i < count; i++) {
        char output_path[512];
        snprintf(output_path, sizeof(output_path), "output_mp4/%s.mp4", videos[i].label);

        printf("[%d/%d] %s\n", i + 1, count, videos[i].label);

        results[i].label = videos[i].label;

        hls2mp4_options opts;
        memset(&opts, 0, sizeof(opts));
        opts.input_url = videos[i].url;
        opts.output_path = output_path;
        opts.on_progress = on_progress;
        opts.on_log = on_log;
        opts.userdata = (void *)videos[i].label;
        opts.timeout_ms = 30000;
        opts.max_retries = 3;

        double t0 = now_sec();
        int ret = hls2mp4_convert(&opts);
        double t1 = now_sec();
        results[i].elapsed = t1 - t0;

        if (ret == HLS2MP4_OK) {
            struct stat st;
            if (stat(output_path, &st) == 0 && st.st_size > 0) {
                FILE *fp = fopen(output_path, "rb");
                int valid_mp4 = 0;
                if (fp) {
                    uint8_t header[8];
                    if (fread(header, 1, 8, fp) == 8) {
                        if (header[4] == 'f' && header[5] == 't' &&
                            header[6] == 'y' && header[7] == 'p') {
                            valid_mp4 = 1;
                        }
                    }
                    fclose(fp);
                }

                results[i].size_kb = (double)st.st_size / 1024.0;
                results[i].duration_sec = mp4_get_duration(output_path);

                if (valid_mp4) {
                    printf("  PASS  %.1fs  %.1f MB  %.1fs video\n\n",
                           results[i].elapsed, results[i].size_kb / 1024.0,
                           results[i].duration_sec);
                    results[i].ok = 1;
                    passed++;
                } else {
                    printf("  FAIL  (invalid MP4)\n\n");
                    failed++;
                }
            } else {
                printf("  FAIL  (empty output)\n\n");
                failed++;
            }
        } else {
            printf("  FAIL  %.1fs  %s\n\n", results[i].elapsed, hls2mp4_error_string(ret));
            failed++;
        }
    }

    double total_elapsed = now_sec() - total_start;

    /* Summary table */
    printf("=== Benchmark Results ===\n\n");
    printf("  %-22s %8s %10s %10s %10s %10s\n",
           "Video", "Time", "Size", "Duration", "Speed", "Realtime");
    printf("  %-22s %8s %10s %10s %10s %10s\n",
           "-----", "----", "----", "--------", "-----", "--------");

    double total_size = 0;
    double total_duration = 0;
    for (int i = 0; i < count; i++) {
        if (results[i].ok) {
            double mb = results[i].size_kb / 1024.0;
            double speed = mb / results[i].elapsed;
            double realtime = results[i].duration_sec / results[i].elapsed;
            total_size += mb;
            total_duration += results[i].duration_sec;
            printf("  %-22s %7.1fs %8.1f MB %8.1fs %7.1f MB/s %7.1fx\n",
                   results[i].label, results[i].elapsed, mb,
                   results[i].duration_sec, speed, realtime);
        } else {
            printf("  %-22s %7.1fs %10s %10s %10s %10s\n",
                   results[i].label, results[i].elapsed, "FAIL", "-", "-", "-");
        }
    }

    printf("  %-22s %8s %10s %10s %10s %10s\n",
           "-----", "----", "----", "--------", "-----", "--------");
    printf("  %-22s %7.1fs %8.1f MB %8.1fs %7.1f MB/s %7.1fx\n",
           "TOTAL", total_elapsed, total_size, total_duration,
           total_size / total_elapsed, total_duration / total_elapsed);
    printf("\n  %d passed, %d failed\n", passed, failed);

    return (failed > 0) ? 1 : 0;
}
