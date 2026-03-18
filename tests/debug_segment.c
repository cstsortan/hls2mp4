/* Debug tool: fetch one TS segment and dump what the demuxer finds */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../src/http.h"
#include "../src/ts_demux.h"

static int frame_count = 0;
static int video_count = 0;
static int audio_count = 0;

static void debug_frame_cb(const TsFrame *frame, void *userdata)
{
    (void)userdata;
    frame_count++;

    if (frame->type == STREAM_VIDEO) {
        video_count++;
        printf("  VIDEO frame #%d: size=%zu pts=%lld dts=%lld",
               video_count, frame->size, (long long)frame->pts, (long long)frame->dts);

        /* Check for start codes and NAL types */
        const uint8_t *p = frame->data;
        const uint8_t *end = frame->data + frame->size;
        int nal_count = 0;
        while (p + 4 <= end) {
            if (p[0] == 0 && p[1] == 0 && p[2] == 0 && p[3] == 1) {
                uint8_t nal_type = p[4] & 0x1F;
                const char *name = "?";
                switch (nal_type) {
                    case 1: name = "non-IDR"; break;
                    case 5: name = "IDR"; break;
                    case 6: name = "SEI"; break;
                    case 7: name = "SPS"; break;
                    case 8: name = "PPS"; break;
                    case 9: name = "AUD"; break;
                    default: break;
                }
                if (nal_count < 8)
                    printf(" [NAL %d: type=%d %s]", nal_count, nal_type, name);
                nal_count++;
                p += 4;
            } else if (p[0] == 0 && p[1] == 0 && p[2] == 1) {
                uint8_t nal_type = p[3] & 0x1F;
                const char *name = "?";
                switch (nal_type) {
                    case 1: name = "non-IDR"; break;
                    case 5: name = "IDR"; break;
                    case 6: name = "SEI"; break;
                    case 7: name = "SPS"; break;
                    case 8: name = "PPS"; break;
                    case 9: name = "AUD"; break;
                    default: break;
                }
                if (nal_count < 8)
                    printf(" [NAL %d: type=%d %s]", nal_count, nal_type, name);
                nal_count++;
                p += 3;
            } else {
                p++;
            }
        }
        printf(" (%d NALs)\n", nal_count);
    } else {
        audio_count++;
        if (audio_count <= 3) {
            printf("  AUDIO frame #%d: size=%zu pts=%lld",
                   audio_count, frame->size, (long long)frame->pts);

            /* Check ADTS header */
            if (frame->size >= 7 && frame->data[0] == 0xFF && (frame->data[1] & 0xF0) == 0xF0) {
                int sr_index = (frame->data[2] >> 2) & 0x0F;
                int channels = ((frame->data[2] & 0x01) << 2) | ((frame->data[3] >> 6) & 0x03);
                static const int sr_table[] = {
                    96000, 88200, 64000, 48000, 44100, 32000,
                    24000, 22050, 16000, 12000, 11025, 8000, 7350
                };
                int sr = sr_index < 13 ? sr_table[sr_index] : 0;
                printf(" [ADTS: sr=%d ch=%d]", sr, channels);
            }
            printf("\n");
        }
    }
}

int main(void)
{
    const char *seg_url = "https://vod-v3-prod.prod.aws.the8app.com/c82225eb-8f30-4d6a-9fe6-a18c4823148f/hls/1749885188315-1240449479495_Ott_Hls_Ts_Avc_Aac_16x9_1080x1920p_8.5Mbps_qvbr_00001.ts";

    printf("Fetching first segment...\n");
    uint8_t *ts_data = NULL;
    size_t ts_size = 0;
    int ret = http_get_memory(seg_url, &ts_data, &ts_size, 30000);
    if (ret != 0) {
        printf("Failed to fetch segment: %d\n", ret);
        return 1;
    }
    printf("Segment size: %zu bytes\n\n", ts_size);

    /* Quick scan of raw TS for PIDs */
    printf("=== TS Packet scan (first 50 packets) ===\n");
    int pkt_count = 0;
    for (size_t off = 0; off + 188 <= ts_size && pkt_count < 50; off += 188) {
        if (ts_data[off] != 0x47) continue;
        uint16_t pid = (uint16_t)(((ts_data[off+1] & 0x1F) << 8) | ts_data[off+2]);
        int pusi = (ts_data[off+1] >> 6) & 1;
        printf("  pkt %3d: PID=0x%04X pusi=%d\n", pkt_count, pid, pusi);
        pkt_count++;
    }

    printf("\n=== Demuxing ===\n");
    ret = ts_demux(ts_data, ts_size, debug_frame_cb, NULL);
    printf("\nDemux result: %d\n", ret);
    printf("Total frames: %d (video=%d, audio=%d)\n", frame_count, video_count, audio_count);

    free(ts_data);
    return 0;
}
