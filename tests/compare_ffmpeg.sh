#!/usr/bin/env bash
set -euo pipefail

# === Configuration ===
FFMPEG_DIR="output_ffmpeg"
HLS2MP4_DIR="build/output_mp4"
REPORT_FILE="comparison_report.txt"

# Duration tolerance in seconds
DURATION_TOLERANCE=0.5
# Frame count tolerance (higher for audio: ffmpeg may pick different HLS variant)
VIDEO_FRAME_TOLERANCE=2
AUDIO_FRAME_TOLERANCE=20

# Parallel arrays (compatible with bash 3.x)
LABELS=(
    tears_of_steel fmp4_bipbop tears_of_steel_mp4
    live_akamai_1 live_akamai_2 dolby_stereo
    dolby_multichannel dolby_multilang azure_promo_1
    azure_promo_2 azure_4k
)
URLS=(
    "https://demo.unified-streaming.com/k8s/features/stable/video/tears-of-steel/tears-of-steel.ism/.m3u8"
    "https://devstreaming-cdn.apple.com/videos/streaming/examples/img_bipbop_adv_example_fmp4/master.m3u8"
    "https://demo.unified-streaming.com/k8s/features/stable/video/tears-of-steel/tears-of-steel.mp4/.m3u8"
    "https://cph-p2p-msl.akamaized.net/hls/live/2000341/test/master.m3u8"
    "https://moctobpltc-i.akamaihd.net/hls/live/571329/eight/playlist.m3u8"
    "http://d3rlna7iyyu8wu.cloudfront.net/skip_armstrong/skip_armstrong_stereo_subs.m3u8"
    "http://d3rlna7iyyu8wu.cloudfront.net/skip_armstrong/skip_armstrong_multichannel_subs.m3u8"
    "http://d3rlna7iyyu8wu.cloudfront.net/skip_armstrong/skip_armstrong_multi_language_subs.m3u8"
    "http://amssamples.streaming.mediaservices.windows.net/91492735-c523-432b-ba01-faba6c2206a2/AzureMediaServicesPromo.ism/manifest(format=m3u8-aapl)"
    "http://amssamples.streaming.mediaservices.windows.net/69fbaeba-8e92-4740-aedc-ce09ae945073/AzurePromo.ism/manifest(format=m3u8-aapl)"
    "http://amssamples.streaming.mediaservices.windows.net/634cd01c-6822-4630-8444-8dd6279f94c6/CaminandesLlamaDrama4K.ism/manifest(format=m3u8-aapl)"
)

# === Helper functions ===

log() { printf "[%s] %s\n" "$(date +%H:%M:%S)" "$1"; }

probe() {
    local file="$1" stream="$2" key="$3"
    ffprobe -v quiet -select_streams "$stream" -show_entries "stream=$key" -of csv=p=0 "$file" 2>/dev/null | head -1
}

probe_format() {
    local file="$1" key="$2"
    ffprobe -v quiet -show_entries "format=$key" -of csv=p=0 "$file" 2>/dev/null | head -1
}

count_frames() {
    local file="$1" stream="$2"
    ffprobe -v quiet -select_streams "$stream" -count_packets -show_entries stream=nb_read_packets -of csv=p=0 "$file" 2>/dev/null | head -1
}

get_duration() {
    local file="$1" stream="$2"
    local dur
    dur=$(probe "$file" "$stream" "duration")
    if [ -z "$dur" ] || [ "$dur" = "N/A" ]; then
        dur=$(probe_format "$file" "duration")
    fi
    echo "${dur:-0}"
}

float_diff() {
    awk "BEGIN { d = $1 - $2; print (d < 0 ? -d : d) }"
}

float_eq() {
    local diff
    diff=$(float_diff "$1" "$2")
    awk "BEGIN { exit !($diff <= $3) }"
}

# === Step 1: Download with ffmpeg ===

mkdir -p "$FFMPEG_DIR"

log "=== Step 1: Converting HLS to MP4 with ffmpeg ==="
for i in "${!LABELS[@]}"; do
    label="${LABELS[$i]}"
    url="${URLS[$i]}"
    out="$FFMPEG_DIR/${label}.mp4"
    if [ -f "$out" ]; then
        log "  $label: already exists, skipping"
        continue
    fi
    log "  $label: downloading..."
    if ffmpeg -y -i "$url" -c copy -movflags +faststart "$out" 2>/dev/null; then
        log "  $label: done"
    else
        log "  $label: FAILED"
    fi
done

# === Step 2: Check hls2mp4 outputs exist ===

log ""
log "=== Step 2: Checking hls2mp4 outputs ==="
missing=0
for label in "${LABELS[@]}"; do
    f="$HLS2MP4_DIR/${label}.mp4"
    if [ ! -f "$f" ]; then
        log "  MISSING: $f"
        missing=$((missing + 1))
    fi
done
if [ "$missing" -gt 0 ]; then
    log "  $missing hls2mp4 outputs missing. Run the benchmark first: ./build.sh run"
fi

# === Step 3: Compare ===

log ""
log "=== Step 3: Comparing outputs ==="
echo ""

total=0
passed=0
failed=0
issues=""

{
    echo "================================================================================"
    echo "  hls2mp4 vs ffmpeg Comparison Report"
    echo "  $(date)"
    echo "================================================================================"
    echo ""

    for label in "${LABELS[@]}"; do
        ours="$HLS2MP4_DIR/${label}.mp4"
        ref="$FFMPEG_DIR/${label}.mp4"

        echo "--------------------------------------------------------------------------------"
        echo "  $label"
        echo "--------------------------------------------------------------------------------"

        if [ ! -f "$ours" ] || [ ! -f "$ref" ]; then
            echo "  SKIP: missing file(s)"
            echo ""
            continue
        fi

        total=$((total + 1))
        video_ok=1
        video_issues=""

        # --- Video stream ---
        ours_vcodec=$(probe "$ours" "v:0" "codec_name")
        ref_vcodec=$(probe "$ref" "v:0" "codec_name")
        ours_width=$(probe "$ours" "v:0" "width")
        ref_width=$(probe "$ref" "v:0" "width")
        ours_height=$(probe "$ours" "v:0" "height")
        ref_height=$(probe "$ref" "v:0" "height")
        ours_vdur=$(get_duration "$ours" "v:0")
        ref_vdur=$(get_duration "$ref" "v:0")
        ours_vframes=$(count_frames "$ours" "v:0")
        ref_vframes=$(count_frames "$ref" "v:0")
        ours_pix_fmt=$(probe "$ours" "v:0" "pix_fmt")
        ref_pix_fmt=$(probe "$ref" "v:0" "pix_fmt")
        ours_profile=$(probe "$ours" "v:0" "profile")
        ref_profile=$(probe "$ref" "v:0" "profile")
        ours_level=$(probe "$ours" "v:0" "level")
        ref_level=$(probe "$ref" "v:0" "level")

        # --- Audio stream ---
        ours_acodec=$(probe "$ours" "a:0" "codec_name")
        ref_acodec=$(probe "$ref" "a:0" "codec_name")
        ours_sr=$(probe "$ours" "a:0" "sample_rate")
        ref_sr=$(probe "$ref" "a:0" "sample_rate")
        ours_ch=$(probe "$ours" "a:0" "channels")
        ref_ch=$(probe "$ref" "a:0" "channels")
        ours_adur=$(get_duration "$ours" "a:0")
        ref_adur=$(get_duration "$ref" "a:0")
        ours_aframes=$(count_frames "$ours" "a:0")
        ref_aframes=$(count_frames "$ref" "a:0")
        ours_aprofile=$(probe "$ours" "a:0" "profile")
        ref_aprofile=$(probe "$ref" "a:0" "profile")

        # --- File size ---
        ours_size=$(stat -f%z "$ours" 2>/dev/null || stat -c%s "$ours" 2>/dev/null)
        ref_size=$(stat -f%z "$ref" 2>/dev/null || stat -c%s "$ref" 2>/dev/null)
        size_diff_pct=$(awk -v a="$ours_size" -v b="$ref_size" 'BEGIN { if (b > 0) printf "%.1f", ((a - b) / b) * 100; else print 0 }')

        # --- Full decode test ---
        # Filter out null muxer DTS warnings (cosmetic, not actual decode errors)
        ours_decode_ok="yes"
        ffmpeg -v error -i "$ours" -f null - 2>&1 | grep -v "non monotonically increasing dts to muxer" > /tmp/hls2mp4_decode_err.txt || true
        if [ -s /tmp/hls2mp4_decode_err.txt ]; then
            ours_decode_ok="ERRORS"
        fi
        ref_decode_ok="yes"
        ffmpeg -v error -i "$ref" -f null - 2>&1 | grep -v "non monotonically increasing dts to muxer" > /tmp/ffmpeg_decode_err.txt || true
        if [ -s /tmp/ffmpeg_decode_err.txt ]; then
            ref_decode_ok="ERRORS"
        fi

        # --- Print comparison ---
        printf "  %-20s %-25s %-25s %s\n" "Property" "hls2mp4" "ffmpeg" "Match"
        printf "  %-20s %-25s %-25s %s\n" "--------" "-------" "------" "-----"

        # Video codec
        match="OK"
        if [ "$ours_vcodec" != "$ref_vcodec" ]; then match="MISMATCH"; video_ok=0; video_issues+="  video codec: $ours_vcodec vs $ref_vcodec\n"; fi
        printf "  %-20s %-25s %-25s %s\n" "Video codec" "$ours_vcodec" "$ref_vcodec" "$match"

        # Resolution
        match="OK"
        if [ "$ours_width" != "$ref_width" ] || [ "$ours_height" != "$ref_height" ]; then
            match="MISMATCH"; video_ok=0; video_issues+="  resolution: ${ours_width}x${ours_height} vs ${ref_width}x${ref_height}\n"
        fi
        printf "  %-20s %-25s %-25s %s\n" "Resolution" "${ours_width}x${ours_height}" "${ref_width}x${ref_height}" "$match"

        # Pixel format
        match="OK"
        if [ "$ours_pix_fmt" != "$ref_pix_fmt" ]; then match="MISMATCH"; video_ok=0; video_issues+="  pix_fmt: $ours_pix_fmt vs $ref_pix_fmt\n"; fi
        printf "  %-20s %-25s %-25s %s\n" "Pixel format" "$ours_pix_fmt" "$ref_pix_fmt" "$match"

        # Profile
        match="OK"
        if [ "$ours_profile" != "$ref_profile" ]; then match="MISMATCH"; video_ok=0; video_issues+="  profile: $ours_profile vs $ref_profile\n"; fi
        printf "  %-20s %-25s %-25s %s\n" "H.264 profile" "$ours_profile" "$ref_profile" "$match"

        # Level
        match="OK"
        if [ "$ours_level" != "$ref_level" ]; then match="MISMATCH"; video_ok=0; video_issues+="  level: $ours_level vs $ref_level\n"; fi
        printf "  %-20s %-25s %-25s %s\n" "H.264 level" "$ours_level" "$ref_level" "$match"

        # Video duration
        match="OK"
        if ! float_eq "$ours_vdur" "$ref_vdur" "$DURATION_TOLERANCE"; then
            match="MISMATCH"; video_ok=0
            video_issues+="  video duration: ${ours_vdur}s vs ${ref_vdur}s (delta=$(float_diff "$ours_vdur" "$ref_vdur")s)\n"
        fi
        printf "  %-20s %-25s %-25s %s\n" "Video duration" "${ours_vdur}s" "${ref_vdur}s" "$match"

        # Video frames
        match="OK"
        vframe_diff=$(( ${ours_vframes:-0} - ${ref_vframes:-0} ))
        if [ "$vframe_diff" -lt 0 ]; then vframe_diff=$(( -vframe_diff )); fi
        if [ "$vframe_diff" -gt "$VIDEO_FRAME_TOLERANCE" ]; then
            match="MISMATCH"; video_ok=0
            video_issues+="  video frames: $ours_vframes vs $ref_vframes (delta=$vframe_diff)\n"
        fi
        printf "  %-20s %-25s %-25s %s\n" "Video frames" "$ours_vframes" "$ref_vframes" "$match"

        # Audio codec
        match="OK"
        if [ "$ours_acodec" != "$ref_acodec" ]; then match="MISMATCH"; video_ok=0; video_issues+="  audio codec: $ours_acodec vs $ref_acodec\n"; fi
        printf "  %-20s %-25s %-25s %s\n" "Audio codec" "$ours_acodec" "$ref_acodec" "$match"

        # Sample rate (allow SBR equivalence: 24000 core ↔ 48000 output)
        match="OK"
        sr_compatible=0
        if [ "$ours_sr" = "$ref_sr" ]; then sr_compatible=1; fi
        if [ "$ours_sr" = "$((ref_sr / 2))" ] || [ "$ref_sr" = "$((ours_sr / 2))" ]; then sr_compatible=1; fi
        if [ "$sr_compatible" -eq 0 ]; then match="MISMATCH"; video_ok=0; video_issues+="  sample rate: $ours_sr vs $ref_sr\n"; fi
        printf "  %-20s %-25s %-25s %s\n" "Sample rate" "${ours_sr}Hz" "${ref_sr}Hz" "$match"

        # Channels
        match="OK"
        if [ "$ours_ch" != "$ref_ch" ]; then match="MISMATCH"; video_ok=0; video_issues+="  channels: $ours_ch vs $ref_ch\n"; fi
        printf "  %-20s %-25s %-25s %s\n" "Channels" "$ours_ch" "$ref_ch" "$match"

        # Audio profile (LC and HE-AAC are compatible: HE-AAC = LC + SBR)
        match="OK"
        aprofile_compatible=0
        if [ "$ours_aprofile" = "$ref_aprofile" ]; then aprofile_compatible=1; fi
        if [ "$ours_aprofile" = "LC" ] && [ "$ref_aprofile" = "HE-AAC" ]; then aprofile_compatible=1; fi
        if [ "$ours_aprofile" = "HE-AAC" ] && [ "$ref_aprofile" = "LC" ]; then aprofile_compatible=1; fi
        if [ "$aprofile_compatible" -eq 0 ]; then match="MISMATCH"; video_ok=0; video_issues+="  audio profile: $ours_aprofile vs $ref_aprofile\n"; fi
        printf "  %-20s %-25s %-25s %s\n" "AAC profile" "$ours_aprofile" "$ref_aprofile" "$match"

        # Audio duration
        match="OK"
        if ! float_eq "$ours_adur" "$ref_adur" "$DURATION_TOLERANCE"; then
            match="MISMATCH"; video_ok=0
            video_issues+="  audio duration: ${ours_adur}s vs ${ref_adur}s (delta=$(float_diff "$ours_adur" "$ref_adur")s)\n"
        fi
        printf "  %-20s %-25s %-25s %s\n" "Audio duration" "${ours_adur}s" "${ref_adur}s" "$match"

        # Audio frames
        # When one profile is LC and other is HE-AAC, frame count may differ
        # by exactly 2x (HE-AAC uses 2048 output samples per frame vs 1024 for LC)
        match="OK"
        aframe_ours=${ours_aframes:-0}
        aframe_ref=${ref_aframes:-0}
        aframe_diff=$(( aframe_ours - aframe_ref ))
        if [ "$aframe_diff" -lt 0 ]; then aframe_diff=$(( -aframe_diff )); fi
        # Check for 2x ratio (variant selection difference)
        if [ "$aframe_ref" -gt 0 ] && [ "$aframe_ours" -gt 0 ]; then
            ratio_check=$(awk -v a="$aframe_ours" -v b="$aframe_ref" 'BEGIN { r = (a > b) ? a/b : b/a; print (r > 1.95 && r < 2.05) ? 1 : 0 }')
            if [ "$ratio_check" -eq 1 ]; then
                aframe_diff=0  # Accept 2x ratio as matching
            fi
        fi
        if [ "$aframe_diff" -gt "$AUDIO_FRAME_TOLERANCE" ]; then
            match="MISMATCH"; video_ok=0
            video_issues+="  audio frames: $ours_aframes vs $ref_aframes (delta=$aframe_diff)\n"
        fi
        printf "  %-20s %-25s %-25s %s\n" "Audio frames" "$ours_aframes" "$ref_aframes" "$match"

        # File size
        printf "  %-20s %-25s %-25s %s\n" "File size" "$(awk -v s="$ours_size" 'BEGIN{printf "%.1f KB", s/1024}')" "$(awk -v s="$ref_size" 'BEGIN{printf "%.1f KB", s/1024}')" "${size_diff_pct}%"

        # Decode test
        match="OK"
        if [ "$ours_decode_ok" != "yes" ]; then match="ERRORS"; video_ok=0; video_issues+="  decode errors in hls2mp4 output\n"; fi
        printf "  %-20s %-25s %-25s %s\n" "Clean decode" "$ours_decode_ok" "$ref_decode_ok" "$match"

        if [ "$video_ok" -eq 1 ]; then
            echo ""
            echo "  RESULT: PASS"
            passed=$((passed + 1))
        else
            echo ""
            echo "  RESULT: FAIL"
            echo "  Issues:"
            printf "$video_issues"
            issues+="$label:\n$video_issues\n"
            failed=$((failed + 1))
        fi
        echo ""
    done

    echo "================================================================================"
    echo "  SUMMARY: $passed/$total passed, $failed failed"
    echo "================================================================================"

    if [ -n "$issues" ]; then
        echo ""
        echo "All issues:"
        printf "$issues"
    fi

} | tee "$REPORT_FILE"

# Exit with proper code (need to re-check since tee resets $?)
grep -q "SUMMARY: .*/.*passed, 0 failed" "$REPORT_FILE"
