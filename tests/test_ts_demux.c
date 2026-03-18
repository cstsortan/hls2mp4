#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/ts_demux.h"

#define ASSERT(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d): %s\n", msg, __LINE__, #cond); \
        failures++; \
    } \
} while(0)

/*
 * Build a minimal synthetic MPEG-TS stream:
 *   - PAT (PID 0) -> PMT PID 0x100
 *   - PMT (PID 0x100) -> Video PID 0x101 (H.264)
 *   - One video PES packet (PID 0x101) with a known PTS
 */

#define TS_PKT 188
#define SYNC   0x47

/* Helpers to build TS packets */
static void init_packet(uint8_t *pkt, uint16_t pid, int payload_start, int cc)
{
    memset(pkt, 0xFF, TS_PKT);
    pkt[0] = SYNC;
    pkt[1] = (uint8_t)((payload_start ? 0x40 : 0x00) | ((pid >> 8) & 0x1F));
    pkt[2] = (uint8_t)(pid & 0xFF);
    pkt[3] = (uint8_t)(0x10 | (cc & 0x0F)); /* no adaptation, has payload */
}

static void build_pat(uint8_t *pkt, uint16_t pmt_pid)
{
    init_packet(pkt, 0x0000, 1, 0);
    int off = 4;
    pkt[off++] = 0x00; /* pointer field */

    /* PAT table */
    pkt[off++] = 0x00; /* table_id */
    pkt[off++] = 0xB0; /* section_syntax_indicator=1, length MSB */
    pkt[off++] = 0x0D; /* section length = 13 */
    pkt[off++] = 0x00; /* transport_stream_id */
    pkt[off++] = 0x01;
    pkt[off++] = 0xC1; /* version=0, current_next=1 */
    pkt[off++] = 0x00; /* section_number */
    pkt[off++] = 0x00; /* last_section_number */
    /* Program 1 -> PMT PID */
    pkt[off++] = 0x00;
    pkt[off++] = 0x01; /* program_number = 1 */
    pkt[off++] = (uint8_t)(0xE0 | ((pmt_pid >> 8) & 0x1F));
    pkt[off++] = (uint8_t)(pmt_pid & 0xFF);
    /* CRC32 (simplified — real CRC not needed for our parser) */
    pkt[off++] = 0x00;
    pkt[off++] = 0x00;
    pkt[off++] = 0x00;
    pkt[off++] = 0x00;
}

static void build_pmt(uint8_t *pkt, uint16_t pmt_pid, uint16_t video_pid)
{
    init_packet(pkt, pmt_pid, 1, 0);
    int off = 4;
    pkt[off++] = 0x00; /* pointer field */

    /* PMT table */
    pkt[off++] = 0x02; /* table_id */
    pkt[off++] = 0xB0; /* section_syntax_indicator=1, length MSB */
    pkt[off++] = 0x12; /* section length = 18 */
    pkt[off++] = 0x00; /* program_number */
    pkt[off++] = 0x01;
    pkt[off++] = 0xC1; /* version=0, current_next=1 */
    pkt[off++] = 0x00; /* section_number */
    pkt[off++] = 0x00; /* last_section_number */
    pkt[off++] = (uint8_t)(0xE0 | ((video_pid >> 8) & 0x1F)); /* PCR_PID */
    pkt[off++] = (uint8_t)(video_pid & 0xFF);
    pkt[off++] = 0xF0; /* program_info_length = 0 */
    pkt[off++] = 0x00;

    /* Elementary stream: H.264 video */
    pkt[off++] = 0x1B; /* stream_type = H.264 */
    pkt[off++] = (uint8_t)(0xE0 | ((video_pid >> 8) & 0x1F));
    pkt[off++] = (uint8_t)(video_pid & 0xFF);
    pkt[off++] = 0xF0; /* ES_info_length = 0 */
    pkt[off++] = 0x00;

    /* CRC32 placeholder */
    pkt[off++] = 0x00;
    pkt[off++] = 0x00;
    pkt[off++] = 0x00;
    pkt[off++] = 0x00;
}

static void build_video_pes_packet(uint8_t *pkt, uint16_t video_pid, int64_t pts)
{
    init_packet(pkt, video_pid, 1, 0);
    int off = 4;

    /* PES header */
    pkt[off++] = 0x00; /* packet_start_code_prefix */
    pkt[off++] = 0x00;
    pkt[off++] = 0x01;
    pkt[off++] = 0xE0; /* stream_id: video */
    pkt[off++] = 0x00; /* PES_packet_length (0 = unbounded) */
    pkt[off++] = 0x00;
    pkt[off++] = 0x80; /* marker bits */
    pkt[off++] = 0x80; /* PTS_DTS_flags=10 (PTS only) */
    pkt[off++] = 0x05; /* PES_header_data_length */

    /* PTS encoding (5 bytes) */
    /* PTS = pts (in 90kHz) */
    pkt[off++] = (uint8_t)(0x21 | ((pts >> 29) & 0x0E));
    pkt[off++] = (uint8_t)((pts >> 22) & 0xFF);
    pkt[off++] = (uint8_t)(0x01 | ((pts >> 14) & 0xFE));
    pkt[off++] = (uint8_t)((pts >> 7) & 0xFF);
    pkt[off++] = (uint8_t)(0x01 | ((pts << 1) & 0xFE));

    /* Some fake H.264 NAL data (start code + IDR slice) */
    pkt[off++] = 0x00;
    pkt[off++] = 0x00;
    pkt[off++] = 0x00;
    pkt[off++] = 0x01;
    pkt[off++] = 0x65; /* NAL type 5 = IDR */
    pkt[off++] = 0xAA;
    pkt[off++] = 0xBB;
}

typedef struct {
    int        frame_count;
    StreamType last_type;
    int64_t    last_pts;
} TestCallbackData;

static void test_frame_cb(const TsFrame *frame, void *userdata)
{
    TestCallbackData *d = (TestCallbackData *)userdata;
    d->frame_count++;
    d->last_type = frame->type;
    d->last_pts = frame->pts;
}

static int test_demux_basic(void)
{
    int failures = 0;

    /* Build a TS stream: PAT + PMT + 1 video PES */
    uint16_t pmt_pid = 0x100;
    uint16_t video_pid = 0x101;
    int64_t test_pts = 90000; /* 1 second at 90kHz */

    size_t ts_size = 3 * TS_PKT;
    uint8_t *ts_data = (uint8_t *)malloc(ts_size);
    ASSERT(ts_data != NULL, "malloc");

    build_pat(ts_data, pmt_pid);
    build_pmt(ts_data + TS_PKT, pmt_pid, video_pid);
    build_video_pes_packet(ts_data + 2 * TS_PKT, video_pid, test_pts);

    TestCallbackData cbd;
    memset(&cbd, 0, sizeof(cbd));
    cbd.last_pts = -1;

    int ret = ts_demux(ts_data, ts_size, test_frame_cb, &cbd);

    ASSERT(ret == 0, "demux should succeed");
    ASSERT(cbd.frame_count == 1, "should produce exactly 1 frame");
    ASSERT(cbd.last_type == STREAM_VIDEO, "frame should be video");
    ASSERT(cbd.last_pts == test_pts, "PTS should match");

    free(ts_data);
    return failures;
}

static int test_demux_null_input(void)
{
    int failures = 0;

    int ret = ts_demux(NULL, 0, test_frame_cb, NULL);
    ASSERT(ret != 0, "should fail on NULL input");

    uint8_t dummy[188];
    ret = ts_demux(dummy, sizeof(dummy), NULL, NULL);
    ASSERT(ret != 0, "should fail on NULL callback");

    return failures;
}

int main(void)
{
    int failures = 0;

    printf("Running TS demux tests...\n");

    failures += test_demux_basic();
    failures += test_demux_null_input();

    if (failures == 0) {
        printf("All TS demux tests passed!\n");
    } else {
        printf("%d TS demux test(s) FAILED.\n", failures);
    }

    return failures ? 1 : 0;
}
