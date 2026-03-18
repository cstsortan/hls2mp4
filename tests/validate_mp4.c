/* Validates MP4 files by parsing their box structure */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static uint32_t read_u32(FILE *fp)
{
    uint8_t buf[4];
    if (fread(buf, 1, 4, fp) != 4) return 0;
    return ((uint32_t)buf[0] << 24) | ((uint32_t)buf[1] << 16) |
           ((uint32_t)buf[2] << 8) | buf[3];
}

static int validate_mp4(const char *path)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        printf("  ERROR: cannot open %s\n", path);
        return 0;
    }

    fseek(fp, 0, SEEK_END);
    long file_size = ftell(fp);
    fseek(fp, 0, SEEK_SET);

    int has_ftyp = 0, has_moov = 0, has_mdat = 0;
    int box_count = 0;
    int has_video = 0, has_audio = 0;

    long offset = 0;
    while (offset < file_size) {
        fseek(fp, offset, SEEK_SET);

        uint32_t size = read_u32(fp);
        char type[5] = {0};
        if (fread(type, 1, 4, fp) != 4) break;

        if (size == 0) break; /* box extends to EOF */
        if (size == 1) {
            /* 64-bit extended size — skip for now */
            break;
        }
        if (size < 8) break;

        box_count++;

        if (strcmp(type, "ftyp") == 0) has_ftyp = 1;
        if (strcmp(type, "moov") == 0) has_moov = 1;
        if (strcmp(type, "mdat") == 0) has_mdat = 1;

        /* Peek inside moov for track info */
        if (strcmp(type, "moov") == 0) {
            /* Search for 'trak' boxes inside moov */
            long moov_end = offset + size;
            long inner = offset + 8;
            while (inner < moov_end) {
                fseek(fp, inner, SEEK_SET);
                uint32_t inner_size = read_u32(fp);
                char inner_type[5] = {0};
                if (fread(inner_type, 1, 4, fp) != 4) break;
                if (inner_size < 8) break;

                if (strcmp(inner_type, "trak") == 0) {
                    /* Look for hdlr inside trak to determine if video or audio */
                    long trak_end = inner + inner_size;
                    long scan = inner + 8;
                    while (scan + 8 < trak_end) {
                        fseek(fp, scan, SEEK_SET);
                        uint32_t s2 = read_u32(fp);
                        char t2[5] = {0};
                        fread(t2, 1, 4, fp);
                        if (s2 < 8) break;

                        if (strcmp(t2, "mdia") == 0) {
                            long mdia_end = scan + s2;
                            long ms = scan + 8;
                            while (ms + 8 < mdia_end) {
                                fseek(fp, ms, SEEK_SET);
                                uint32_t s3 = read_u32(fp);
                                char t3[5] = {0};
                                fread(t3, 1, 4, fp);
                                if (s3 < 8) break;

                                if (strcmp(t3, "hdlr") == 0) {
                                    /* hdlr: skip version(4), pre_defined(4), handler_type(4) */
                                    uint8_t hdlr_data[12];
                                    fread(hdlr_data, 1, 12, fp);
                                    char handler[5] = {0};
                                    memcpy(handler, hdlr_data + 8, 4);
                                    if (strcmp(handler, "vide") == 0) has_video = 1;
                                    if (strcmp(handler, "soun") == 0) has_audio = 1;
                                }
                                ms += s3;
                            }
                        }
                        scan += s2;
                    }
                }
                inner += inner_size;
            }
        }

        offset += size;
    }

    fclose(fp);

    printf("  File: %s\n", path);
    printf("    Size: %.1f KB\n", file_size / 1024.0);
    printf("    Boxes: %d (ftyp=%s, moov=%s, mdat=%s)\n",
           box_count,
           has_ftyp ? "yes" : "NO",
           has_moov ? "yes" : "NO",
           has_mdat ? "yes" : "NO");
    printf("    Tracks: video=%s, audio=%s\n",
           has_video ? "yes" : "no",
           has_audio ? "yes" : "no");

    int valid = has_ftyp && has_moov && has_mdat && has_video;
    printf("    Status: %s\n\n", valid ? "VALID" : "INVALID");
    return valid;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <file.mp4> [file2.mp4 ...]\n", argv[0]);
        return 1;
    }

    int total = 0, valid = 0;
    printf("=== MP4 Validation ===\n\n");

    for (int i = 1; i < argc; i++) {
        total++;
        if (validate_mp4(argv[i])) valid++;
    }

    printf("=== %d/%d files valid ===\n", valid, total);
    return (valid == total) ? 0 : 1;
}
