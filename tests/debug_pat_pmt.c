/* Debug: dump PAT and PMT contents from the TS stream */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../src/http.h"

#define TS_PKT 188

static void dump_pat(const uint8_t *payload, size_t len)
{
    printf("  PAT: table_id=%d\n", payload[0]);
    uint16_t section_length = ((payload[1] & 0x0F) << 8) | payload[2];
    printf("  section_length=%d\n", section_length);
    printf("  transport_stream_id=%d\n", (payload[3] << 8) | payload[4]);

    size_t offset = 8;
    while (offset + 4 <= len && offset + 4 <= 8u + section_length - 4) {
        uint16_t prog = (uint16_t)((payload[offset] << 8) | payload[offset + 1]);
        uint16_t pid = (uint16_t)(((payload[offset + 2] & 0x1F) << 8) | payload[offset + 3]);
        printf("  program %d -> PID 0x%04X\n", prog, pid);
        offset += 4;
    }
}

static void dump_pmt(const uint8_t *payload, size_t len)
{
    printf("  PMT: table_id=%d\n", payload[0]);
    uint16_t section_length = ((payload[1] & 0x0F) << 8) | payload[2];
    printf("  section_length=%d\n", section_length);
    printf("  program_number=%d\n", (payload[3] << 8) | payload[4]);

    uint16_t pcr_pid = ((payload[8] & 0x1F) << 8) | payload[9];
    printf("  PCR_PID=0x%04X\n", pcr_pid);
    uint16_t prog_info_len = ((payload[10] & 0x0F) << 8) | payload[11];
    printf("  program_info_length=%d\n", prog_info_len);

    size_t offset = 12 + prog_info_len;
    while (offset + 5 <= len) {
        uint8_t stream_type = payload[offset];
        uint16_t es_pid = ((payload[offset + 1] & 0x1F) << 8) | payload[offset + 2];
        uint16_t es_info_len = ((payload[offset + 3] & 0x0F) << 8) | payload[offset + 4];

        const char *type_name = "unknown";
        switch (stream_type) {
            case 0x1B: type_name = "H.264"; break;
            case 0x24: type_name = "H.265"; break;
            case 0x0F: type_name = "AAC-ADTS"; break;
            case 0x11: type_name = "AAC-LATM"; break;
            case 0x03: type_name = "MP3"; break;
            case 0x04: type_name = "MP3"; break;
            case 0x06: type_name = "private/AC3"; break;
            case 0x81: type_name = "AC3"; break;
            case 0x87: type_name = "EAC3"; break;
        }
        printf("  stream_type=0x%02X (%s) PID=0x%04X es_info_len=%d\n",
               stream_type, type_name, es_pid, es_info_len);
        offset += 5 + es_info_len;
    }
}

int main(void)
{
    const char *seg_url = "https://vod-v3-prod.prod.aws.the8app.com/c82225eb-8f30-4d6a-9fe6-a18c4823148f/hls/1749885188315-1240449479495_Ott_Hls_Ts_Avc_Aac_16x9_1080x1920p_8.5Mbps_qvbr_00001.ts";

    uint8_t *ts_data = NULL;
    size_t ts_size = 0;
    int ret = http_get_memory(seg_url, &ts_data, &ts_size, 30000);
    if (ret != 0) { printf("fetch failed\n"); return 1; }

    uint16_t pmt_pid = 0;

    /* Scan all unique PIDs */
    printf("=== Unique PIDs ===\n");
    uint16_t seen_pids[8192] = {0};
    for (size_t off = 0; off + TS_PKT <= ts_size; off += TS_PKT) {
        if (ts_data[off] != 0x47) continue;
        uint16_t pid = (uint16_t)(((ts_data[off+1] & 0x1F) << 8) | ts_data[off+2]);
        seen_pids[pid]++;
    }
    for (int i = 0; i < 8192; i++) {
        if (seen_pids[i] > 0)
            printf("  PID 0x%04X: %d packets\n", i, seen_pids[i]);
    }

    /* Parse PAT */
    printf("\n=== PAT ===\n");
    for (size_t off = 0; off + TS_PKT <= ts_size; off += TS_PKT) {
        if (ts_data[off] != 0x47) continue;
        uint16_t pid = (uint16_t)(((ts_data[off+1] & 0x1F) << 8) | ts_data[off+2]);
        int pusi = (ts_data[off+1] >> 6) & 1;
        int has_payload = (ts_data[off+3] >> 4) & 1;
        int has_adapt = (ts_data[off+3] >> 5) & 1;

        if (pid == 0x0000 && pusi && has_payload) {
            size_t hdr = 4;
            if (has_adapt) hdr += 1 + ts_data[off+4];
            uint8_t pointer = ts_data[off + hdr];
            const uint8_t *payload = ts_data + off + hdr + 1 + pointer;
            size_t payload_len = TS_PKT - (hdr + 1 + pointer);
            dump_pat(payload, payload_len);

            /* Extract PMT PID */
            size_t poff = 8;
            while (poff + 4 <= payload_len) {
                uint16_t prog = (payload[poff] << 8) | payload[poff + 1];
                uint16_t ppid = ((payload[poff + 2] & 0x1F) << 8) | payload[poff + 3];
                if (prog != 0) { pmt_pid = ppid; break; }
                poff += 4;
            }
            break;
        }
    }

    /* Parse PMT */
    if (pmt_pid) {
        printf("\n=== PMT (PID 0x%04X) ===\n", pmt_pid);
        for (size_t off = 0; off + TS_PKT <= ts_size; off += TS_PKT) {
            if (ts_data[off] != 0x47) continue;
            uint16_t pid = (uint16_t)(((ts_data[off+1] & 0x1F) << 8) | ts_data[off+2]);
            int pusi = (ts_data[off+1] >> 6) & 1;
            int has_payload = (ts_data[off+3] >> 4) & 1;
            int has_adapt = (ts_data[off+3] >> 5) & 1;

            if (pid == pmt_pid && pusi && has_payload) {
                size_t hdr = 4;
                if (has_adapt) hdr += 1 + ts_data[off+4];
                uint8_t pointer = ts_data[off + hdr];
                const uint8_t *payload = ts_data + off + hdr + 1 + pointer;
                size_t payload_len = TS_PKT - (hdr + 1 + pointer);
                dump_pmt(payload, payload_len);
                break;
            }
        }
    }

    free(ts_data);
    return 0;
}
