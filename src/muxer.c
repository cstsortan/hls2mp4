#include "muxer.h"
#include "hls2mp4.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MINIMP4_IMPLEMENTATION
#include "minimp4.h"

struct Muxer {
    FILE         *fp;
    MP4E_mux_t   *mux;
    mp4_h26x_writer_t h264_writer;
    int           video_track;
    int           audio_track;
    int           video_initialized;
    int           audio_initialized;
    int           width;
    int           height;
    int           sample_rate;
    int           channels;
};

static int mp4_write_callback(int64_t offset, const void *buffer, size_t size, void *token)
{
    FILE *fp = (FILE *)token;
    if (fseek(fp, (long)offset, SEEK_SET) != 0)
        return 1;
    if (fwrite(buffer, 1, size, fp) != size)
        return 1;
    return 0;
}

Muxer *muxer_open(const char *path)
{
    if (!path) return NULL;

    Muxer *m = (Muxer *)calloc(1, sizeof(Muxer));
    if (!m) return NULL;

    m->fp = fopen(path, "wb");
    if (!m->fp) {
        free(m);
        return NULL;
    }

    m->mux = MP4E_open(0 /*sequential_mode*/, 0 /*fragmentation_mode*/,
                         m->fp, mp4_write_callback);
    if (!m->mux) {
        fclose(m->fp);
        free(m);
        return NULL;
    }

    m->video_track = -1;
    m->audio_track = -1;
    return m;
}

int muxer_set_video_params(Muxer *m, const uint8_t *sps, size_t sps_size,
                                     const uint8_t *pps, size_t pps_size,
                                     int width, int height)
{
    if (!m || !sps || !pps || sps_size == 0 || pps_size == 0)
        return HLS2MP4_ERR_MUXER;

    if (m->video_initialized)
        return HLS2MP4_OK;

    m->width = width;
    m->height = height;

    if (MP4E_set_text_comment(m->mux, "hls2mp4") != MP4E_STATUS_OK)
        return HLS2MP4_ERR_MUXER;

    if (mp4_h26x_write_init(&m->h264_writer, m->mux, width, height, 0 /*h264*/) != MP4E_STATUS_OK)
        return HLS2MP4_ERR_MUXER;

    m->video_initialized = 1;
    return HLS2MP4_OK;
}

int muxer_set_audio_params(Muxer *m, int sample_rate,
                           int channels, int aac_profile)
{
    if (!m)
        return HLS2MP4_ERR_MUXER;

    if (m->audio_initialized)
        return HLS2MP4_OK;

    m->sample_rate = sample_rate;
    m->channels = channels;

    /* Create AAC audio track */
    MP4E_track_t tr;
    memset(&tr, 0, sizeof(tr));
    tr.track_media_kind = e_audio;
    tr.language[0] = 'u';
    tr.language[1] = 'n';
    tr.language[2] = 'd';
    tr.language[3] = '\0';
    tr.object_type_indication = MP4_OBJECT_TYPE_AUDIO_ISO_IEC_14496_3; /* AAC */
    tr.time_scale = sample_rate;
    tr.default_duration = 1024; /* AAC frame size in samples */
    tr.u.a.channelcount = channels;

    /* Build DSI (AudioSpecificConfig) for AAC-LC:
       5 bits: object type (2 = AAC-LC)
       4 bits: frequency index
       4 bits: channel configuration
       Remaining bits: 0 */
    int freq_index;
    switch (sample_rate) {
        case 96000: freq_index = 0; break;
        case 88200: freq_index = 1; break;
        case 64000: freq_index = 2; break;
        case 48000: freq_index = 3; break;
        case 44100: freq_index = 4; break;
        case 32000: freq_index = 5; break;
        case 24000: freq_index = 6; break;
        case 22050: freq_index = 7; break;
        case 16000: freq_index = 8; break;
        case 12000: freq_index = 9; break;
        case 11025: freq_index = 10; break;
        case 8000:  freq_index = 11; break;
        case 7350:  freq_index = 12; break;
        default:    freq_index = 4;  break; /* default 44100 */
    }

    int obj_type = (aac_profile > 0) ? aac_profile : 2; /* default AAC-LC */
    uint8_t dsi[2];
    dsi[0] = (uint8_t)((obj_type << 3) | (freq_index >> 1));
    dsi[1] = (uint8_t)(((freq_index & 1) << 7) | (channels << 3));

    m->audio_track = MP4E_add_track(m->mux, &tr);
    if (m->audio_track < 0)
        return HLS2MP4_ERR_MUXER;

    if (MP4E_set_dsi(m->mux, m->audio_track, dsi, sizeof(dsi)) != MP4E_STATUS_OK)
        return HLS2MP4_ERR_MUXER;

    m->audio_initialized = 1;
    return HLS2MP4_OK;
}

/* Find next Annex B start code (00 00 01 or 00 00 00 01) in buffer.
   Returns pointer to first byte of start code, or NULL if not found.
   Sets *sc_len to 3 or 4. */
static const uint8_t *find_start_code_muxer(const uint8_t *p, const uint8_t *end, int *sc_len)
{
    while (p + 3 <= end) {
        if (p[0] == 0 && p[1] == 0) {
            if (p[2] == 1) {
                *sc_len = 3;
                return p;
            }
            if (p[2] == 0 && p + 4 <= end && p[3] == 1) {
                *sc_len = 4;
                return p;
            }
        }
        p++;
    }
    return NULL;
}

int muxer_write_video(Muxer *m, const uint8_t *data,
                      size_t size, int64_t pts_ms, int is_keyframe)
{
    if (!m || !data || size == 0)
        return HLS2MP4_ERR_MUXER;
    if (!m->video_initialized)
        return HLS2MP4_ERR_MUXER;

    (void)is_keyframe;
    (void)pts_ms;

    /* Build a filtered Annex B buffer containing only SPS(7), PPS(8),
       IDR(5), and non-IDR(1) slice NALs. Strip AUD(9), SEI(6), and
       other NAL types that confuse minimp4's sample boundary detection.
       minimp4 treats every non-SPS/PPS/AUD NAL as a slice and reads
       first_mb_in_slice from it — SEI bytes get misinterpreted. */
    uint8_t *filtered = (uint8_t *)malloc(size);
    if (!filtered)
        return HLS2MP4_ERR_IO;
    size_t filt_size = 0;

    const uint8_t *p = data;
    const uint8_t *end = data + size;

    while (p < end) {
        int sc_len = 0;
        const uint8_t *sc = find_start_code_muxer(p, end, &sc_len);
        if (!sc) break;

        const uint8_t *nal_body = sc + sc_len;
        if (nal_body >= end) break;

        uint8_t nal_type = nal_body[0] & 0x1F;

        /* Find the end of this NAL (next start code or end of buffer) */
        int next_sc_len = 0;
        const uint8_t *next_sc = find_start_code_muxer(nal_body, end, &next_sc_len);
        const uint8_t *nal_end = next_sc ? next_sc : end;

        /* Only keep SPS, PPS, IDR slice, and non-IDR slice NALs */
        if (nal_type == 7 || nal_type == 8 || nal_type == 5 || nal_type == 1) {
            size_t chunk = (size_t)(nal_end - sc);
            memcpy(filtered + filt_size, sc, chunk);
            filt_size += chunk;
        }

        p = nal_end;
    }

    if (filt_size > 0) {
        int ret = mp4_h26x_write_nal(&m->h264_writer, filtered, (int)filt_size,
                                      90000 / 30 /* duration at 30fps */);
        free(filtered);
        if (ret != MP4E_STATUS_OK)
            return HLS2MP4_ERR_MUXER;
    } else {
        free(filtered);
    }

    return HLS2MP4_OK;
}

int muxer_write_audio(Muxer *m, const uint8_t *data,
                      size_t size, int64_t pts_ms)
{
    if (!m || !data || size == 0)
        return HLS2MP4_ERR_MUXER;
    if (!m->audio_initialized)
        return HLS2MP4_ERR_MUXER;

    const uint8_t *p = data;
    const uint8_t *end = data + size;

    /* Process potentially multiple ADTS frames in the buffer */
    while (p + 7 <= end) {
        /* Check for ADTS sync word */
        if (p[0] == 0xFF && (p[1] & 0xF0) == 0xF0) {
            int no_crc = p[1] & 0x01;
            int header_size = no_crc ? 7 : 9;
            int frame_length = ((p[3] & 0x03) << 11) | (p[4] << 3) | ((p[5] >> 5) & 0x07);

            if (frame_length < header_size || p + frame_length > end)
                break;

            /* Strip ADTS header, write raw AAC frame */
            const uint8_t *aac_data = p + header_size;
            int aac_size = frame_length - header_size;

            if (aac_size > 0) {
                int duration = 1024; /* AAC frame = 1024 samples */
                MP4E_put_sample(m->mux, m->audio_track,
                                 aac_data, aac_size, duration, MP4E_SAMPLE_DEFAULT);
            }

            p += frame_length;
        } else {
            /* Not ADTS — write raw (already stripped) */
            int duration = 1024;
            MP4E_put_sample(m->mux, m->audio_track,
                             p, (int)(end - p), duration, MP4E_SAMPLE_DEFAULT);
            break;
        }
    }

    return HLS2MP4_OK;
}

int muxer_close(Muxer *m)
{
    if (!m) return HLS2MP4_ERR_MUXER;

    if (m->video_initialized)
        mp4_h26x_write_close(&m->h264_writer);

    if (m->mux) {
        MP4E_close(m->mux);
        m->mux = NULL;
    }

    if (m->fp) {
        fclose(m->fp);
        m->fp = NULL;
    }

    return HLS2MP4_OK;
}

void muxer_free(Muxer *m)
{
    if (!m) return;
    if (m->mux) {
        MP4E_close(m->mux);
    }
    if (m->fp) {
        fclose(m->fp);
    }
    free(m);
}
