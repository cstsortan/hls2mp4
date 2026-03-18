# hls2mp4_flutter

A Flutter plugin for converting HLS streams (.m3u8) to MP4 files. Uses a pure C implementation via dart:ffi with no FFmpeg dependency.

## Features

- Convert any HLS stream URL to a local MP4 file
- Multi-variant playlist support (auto-selects highest bandwidth)
- AES-128-CBC encrypted segment support
- Real-time progress callbacks
- Runs on a background isolate (non-blocking)
- No FFmpeg, no GPL/LGPL code

## Limitations

- **MPEG-TS segments only** — fMP4 (`.m4s`) segments are not supported. Playlists with `#EXT-X-MAP` will fail.
- **VOD only** — Live streams without `#EXT-X-ENDLIST` are not supported.
- **H.264 + AAC only** — Other codecs (HEVC, AC-3) are not supported.

## Platforms

| Platform | Status |
|----------|--------|
| Android  | Supported |
| iOS      | Supported |
| macOS    | Supported |

## Usage

```dart
import 'package:hls2mp4_flutter/hls2mp4_flutter.dart';

final result = await Hls2Mp4Converter.convert(
  inputUrl: 'https://example.com/stream/playlist.m3u8',
  outputPath: '/path/to/output.mp4',
  timeoutMs: 30000,
  maxRetries: 3,
  onProgress: (progress) {
    print('${(progress.fraction * 100).toStringAsFixed(0)}%');
  },
);

if (result.success) {
  print('Done!');
} else {
  print('Error: ${result.errorMessage}');
}
```

## API

### `Hls2Mp4Converter.convert()`

| Parameter | Type | Description |
|-----------|------|-------------|
| `inputUrl` | `String` | URL to the .m3u8 playlist (required) |
| `outputPath` | `String` | Local file path for the output .mp4 (required) |
| `onProgress` | `void Function(ConvertProgress)?` | Progress callback |
| `timeoutMs` | `int` | HTTP timeout in ms (0 = default 10s) |
| `maxRetries` | `int` | Per-segment retry count (0 = default 3) |

Returns a `Future<ConvertResult>` with:
- `success` — whether the conversion completed
- `errorMessage` — human-readable error (on failure)
- `errorCode` — numeric error code (on failure)

### `ConvertProgress`

| Property | Type | Description |
|----------|------|-------------|
| `segmentsDone` | `int` | Segments downloaded so far |
| `segmentsTotal` | `int` | Total segments in the playlist |
| `fraction` | `double` | Progress from 0.0 to 1.0 |

## Error Codes

| Code | Meaning |
|------|---------|
| 0 | Success |
| -1 | Network error |
| -2 | Playlist parse error |
| -3 | TS demux error |
| -4 | AES decryption error |
| -5 | MP4 muxer error |
| -6 | File I/O error |

## Platform Notes

### Android
- Internet permission is required in your `AndroidManifest.xml`
- For HTTP (non-HTTPS) streams, add `android:usesCleartextTraffic="true"`

### iOS
- For HTTP streams, add `NSAllowsArbitraryLoads` to your `Info.plist`

### macOS
- Add `com.apple.security.network.client` entitlement for network access

## License

MIT
