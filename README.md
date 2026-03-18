# hls2mp4

A C library that converts HLS streams (.m3u8) to MP4 files without FFmpeg or any GPL/LGPL code.

## Dependencies

All dependencies are permissively licensed:

| Library | License | Purpose |
|---------|---------|---------|
| [libcurl](https://curl.se/libcurl/) | MIT | HTTP fetching |
| [mbedTLS](https://github.com/Mbed-TLS/mbedtls) | Apache 2.0 | AES-128-CBC decryption |
| [minimp4](https://github.com/lieff/minimp4) | Public Domain | MP4 muxing (vendored) |

## Installing Dependencies

### Ubuntu / Debian

```bash
sudo apt update
sudo apt install libcurl4-openssl-dev libmbedtls-dev cmake build-essential
```

### macOS (Homebrew)

```bash
brew install curl mbedtls@3 cmake
```

> **Note:** mbedTLS 4.x removed the legacy AES API. Use `mbedtls@3` (3.6.x) which provides `mbedtls/aes.h`. Pass `-DCMAKE_PREFIX_PATH="/opt/homebrew/opt/curl;/opt/homebrew/opt/mbedtls@3"` to CMake if the keg-only packages aren't found automatically.

### Android NDK

Cross-compile libcurl and mbedTLS for your target ABI, then pass the toolchain file and prefixes to CMake:

```bash
cmake -B build \
  -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a \
  -DCMAKE_FIND_ROOT_PATH=/path/to/sysroot \
  ..
```

## Building

```bash
mkdir build && cd build
cmake ..
cmake --build .
```

To run tests:

```bash
cd build
ctest --output-on-failure
```

To disable tests:

```bash
cmake -DBUILD_TESTS=OFF ..
```

## Usage

```c
#include <hls2mp4.h>
#include <stdio.h>

static void on_progress(int done, int total, void *ud) {
    (void)ud;
    printf("\r[%d/%d] segments", done, total);
    fflush(stdout);
}

static void on_log(const char *msg, void *ud) {
    (void)ud;
    printf("%s\n", msg);
}

int main(void) {
    hls2mp4_options opts = {
        .input_url   = "https://example.com/stream/playlist.m3u8",
        .output_path = "output.mp4",
        .on_progress = on_progress,
        .on_log      = on_log,
        .userdata    = NULL,
        .timeout_ms  = 15000,
        .max_retries = 3,
    };

    int ret = hls2mp4_convert(&opts);
    if (ret != HLS2MP4_OK) {
        fprintf(stderr, "Error: %s\n", hls2mp4_error_string(ret));
        return 1;
    }

    printf("\nDone!\n");
    return 0;
}
```

### Linking

With CMake (after installing or using `add_subdirectory`):

```cmake
find_package(hls2mp4 REQUIRED)
target_link_libraries(myapp PRIVATE hls2mp4::hls2mp4)
```

Or link directly:

```bash
gcc -o myapp myapp.c -lhls2mp4 -lcurl -lmbedtls -lmbedcrypto
```

## Features

- Parses both master and media M3U8 playlists
- Automatically selects highest-bandwidth variant from master playlists
- Supports AES-128-CBC encrypted segments (with key caching)
- Demuxes MPEG-TS to extract H.264 video and AAC audio
- Muxes into a standard MP4 container
- Progress and logging callbacks
- Per-segment retry with configurable timeout
- No global state; fully reentrant
- C99, no compiler extensions

## License

MIT
