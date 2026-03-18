#!/usr/bin/env bash
set -euo pipefail

# === hls2mp4 fix loop ===
# Runs compare_ffmpeg.sh, and if there are mismatches, invokes Claude Code
# to analyze and fix the issues. Repeats until all videos match or max
# iterations reached.

MAX_ITERATIONS=${1:-10}
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
REPORT_FILE="$PROJECT_DIR/comparison_report.txt"

cd "$PROJECT_DIR"

for i in $(seq 1 "$MAX_ITERATIONS"); do
    echo ""
    echo "╔══════════════════════════════════════════════════════════════╗"
    echo "  Iteration $i / $MAX_ITERATIONS"
    echo "╚══════════════════════════════════════════════════════════════╝"
    echo ""

    # Step 1: Build the library
    echo "--- Building hls2mp4 ---"
    ./build.sh build

    # Step 2: Run hls2mp4 benchmark to produce output_mp4/
    echo ""
    echo "--- Running hls2mp4 benchmark ---"
    ./build.sh run || true

    # Step 3: Run comparison
    echo ""
    echo "--- Running comparison ---"
    if bash tests/compare_ffmpeg.sh; then
        echo ""
        echo "========================================"
        echo "  ALL VIDEOS MATCH! Done in $i iteration(s)."
        echo "========================================"
        exit 0
    fi

    echo ""
    echo "--- Mismatches found, invoking Claude Code to fix ---"

    # Feed the comparison report to Claude Code
    claude --dangerously-skip-permissions -p "$(cat <<EOF
You are working on the hls2mp4 C library in $PROJECT_DIR.

The comparison script just ran and found mismatches between our hls2mp4 output
and ffmpeg's reference output. Here is the full comparison report:

$(cat "$REPORT_FILE")

Your job:
1. Analyze each MISMATCH and decode error carefully
2. Identify the root cause in our C code (src/muxer.c, src/hls2mp4.c, src/ts_demux.c, src/m3u8.c, etc.)
3. Fix the code so that our output matches ffmpeg's output
4. Only fix issues shown in the report — do not refactor or add features
5. After making fixes, rebuild with: ./build.sh build

Focus on the most impactful issues first. Common causes:
- Duration mismatches: incorrect sample duration calculation or missing samples
- Frame count mismatches: dropped frames during TS demux or muxing
- Decode errors: malformed NAL units, incorrect MP4 box structures
- Profile/level mismatches: incorrect SPS parsing or MP4 codec config

Make the minimal changes needed to fix the reported issues.
EOF
)" --allowedTools "Read,Edit,Write,Bash,Grep,Glob"

    # Clean old outputs so next iteration re-generates
    rm -rf build/output_mp4

    echo ""
    echo "--- Claude Code finished fixes for iteration $i ---"
done

echo ""
echo "========================================"
echo "  Max iterations ($MAX_ITERATIONS) reached."
echo "  Check comparison_report.txt for remaining issues."
echo "========================================"
exit 1
