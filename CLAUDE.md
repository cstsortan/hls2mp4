# CLAUDE.md

## Project Overview

hls2mp4 is a C99 library that converts HLS streams (.m3u8 playlists) to MP4 files without FFmpeg or GPL/LGPL dependencies. It includes a Flutter FFI plugin for mobile and desktop platforms.

**Key constraints:** MPEG-TS segments only (no fMP4), VOD only (no live), H.264 + AAC only.

## Build & Test

### Prerequisites

```bash
# Ubuntu/Debian
sudo apt update && sudo apt install libcurl4-openssl-dev libmbedtls-dev cmake build-essential

# macOS
brew install curl mbedtls@3 cmake
```

### Quick Commands

```bash
./build.sh build       # Build all targets (auto-configures if needed)
./build.sh test        # Build and run unit tests (test_m3u8, test_ts_demux, test_aes)
./build.sh run         # Build and run benchmark (run_videos - converts 11 public HLS streams)
./build.sh clean       # Remove build directory
./build.sh all         # Configure + build + test
```

### Manual CMake

```bash
mkdir build && cd build
cmake .. -DCMAKE_PREFIX_PATH="/opt/homebrew/opt/curl;/opt/homebrew/opt/mbedtls@3"
cmake --build .
ctest --output-on-failure
```

### Running Individual Tests

```bash
./build/test_m3u8        # M3U8 parser tests
./build/test_ts_demux    # TS demuxer tests
./build/test_aes         # AES decryption tests
./build/run_videos       # Integration benchmark (requires network)
```

### Flutter Plugin

```bash
cd hls2mp4_flutter
dart run ffigen --config ffigen.yaml   # Regenerate FFI bindings after API changes
cd example && flutter run -d macos     # Run example app
```

## Architecture

### Module Layout

```
include/hls2mp4.h    — Public API (hls2mp4_convert, hls2mp4_error_string)
src/hls2mp4.c        — Orchestration: segment prefetching, key caching, callbacks
src/http.c           — HTTP client (libcurl): single-request, session-pooled, prefetch pipeline
src/m3u8.c           — M3U8 parser: master/media playlists, URL resolution, encryption metadata
src/ts_demux.c       — MPEG-TS demuxer: PAT/PMT parsing, PES reassembly, PTS/DTS extraction
src/aes.c            — AES-128-CBC decryption (thin mbedTLS wrapper, PKCS#7 padding)
src/muxer.c          — MP4 muxer (minimp4 wrapper): frame writing, composition offsets, timestamps
third_party/minimp4.h — Vendored MP4 muxing library (public domain)
```

### Data Flow

1. Parse M3U8 playlist → extract segment URLs + encryption keys
2. Download segments via HTTP (with retries and concurrent prefetch)
3. Decrypt if AES-128-CBC encrypted
4. Demux MPEG-TS → extract H.264 NALUs and AAC frames
5. Mux into MP4 container
6. Report progress via callbacks

### Dependencies

| Dependency | License | Purpose |
|-----------|---------|---------|
| libcurl | MIT | HTTP fetching |
| mbedTLS 3.x | Apache 2.0 | AES-128-CBC decryption |
| minimp4 | Public Domain | MP4 muxing (vendored) |

## Code Conventions

### Naming

- Functions: `snake_case` — prefixed by module (e.g., `m3u8_parse`, `http_get_memory`, `muxer_open`)
- Types/Structs: `CamelCase` (e.g., `M3U8Playlist`, `DemuxState`, `Muxer`)
- Constants/Macros: `UPPER_SNAKE_CASE` (e.g., `HLS2MP4_OK`, `TS_PACKET_SIZE`)
- Public API: `hls2mp4_` prefix

### Error Handling

Error codes are defined in `include/hls2mp4.h`:
- `HLS2MP4_OK` (0) — success
- `HLS2MP4_ERR_NETWORK` (-1), `_PARSE` (-2), `_DEMUX` (-3), `_DECRYPT` (-4), `_MUXER` (-5), `_IO` (-6)
- Use `hls2mp4_error_string(code)` for human-readable messages

### Memory

- Manual malloc/free with clear ownership (each module has its own `_free()` function)
- No global state — fully reentrant
- Fixed-size URL buffers (2048 bytes), AES keys (16 bytes)

### Callbacks

```c
typedef void (*hls2mp4_progress_cb)(int segments_done, int segments_total, void *userdata);
typedef void (*hls2mp4_log_cb)(const char *message, void *userdata);
```

### C Standard

- C99 strict (`CMAKE_C_EXTENSIONS OFF`)
- No compiler-specific extensions

## Testing

- **Unit tests** (`tests/test_m3u8.c`, `test_ts_demux.c`, `test_aes.c`): Self-contained, no network required, use synthetic data
- **Integration benchmark** (`tests/run_videos.c`): Converts 11 public HLS streams, requires network
- **FFmpeg comparison** (`tests/compare_ffmpeg.sh`): Validates output against ffmpeg reference
- **Debug utilities** (`tests/debug_pat_pmt.c`, `tests/debug_segment.c`): For inspecting TS segments

Always run `./build.sh test` before committing to verify unit tests pass.

## File Organization

```
├── include/           Public API headers
├── src/               C library implementation
├── tests/             Unit tests, benchmarks, debug tools
├── third_party/       Vendored dependencies (minimp4.h)
├── hls2mp4_flutter/   Flutter FFI plugin
│   ├── lib/           Dart API wrapper + generated bindings
│   ├── android/       Android build config + prebuilt libs
│   ├── ios/           iOS build config (CocoaPods)
│   ├── macos/         macOS build config (CocoaPods)
│   └── example/       Flutter example app
├── CMakeLists.txt     Build configuration
├── build.sh           Build convenience script
└── README.md          Project documentation
```

## Common Tasks

- **Add a new source module**: Add `.c` file to `src/`, update `HLS2MP4_SOURCES` in `CMakeLists.txt`
- **Change public API**: Edit `include/hls2mp4.h`, then regenerate Flutter bindings with `dart run ffigen`
- **Add a test**: Create `tests/test_*.c`, add `add_executable` + `add_test` in `CMakeLists.txt`
- **Validate output quality**: Run `tests/compare_ffmpeg.sh` to compare against ffmpeg reference