// Relative imports to reuse the C sources from ../src/.
// The podspec compiles this file, which pulls in all the library source.
#include "../../src/src/hls2mp4.c"
#include "../../src/src/http.c"
#include "../../src/src/m3u8.c"
#include "../../src/src/ts_demux.c"
#include "../../src/src/muxer.c"

// Use CommonCrypto on Apple platforms instead of mbedTLS
#include "../../src/src/aes_apple.c"
