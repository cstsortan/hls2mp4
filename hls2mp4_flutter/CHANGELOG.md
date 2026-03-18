## 0.0.2

* Updated README with full API documentation and platform notes
* Added MIT LICENSE file
* Use CommonCrypto on Apple platforms instead of mbedTLS dependency
* Stripped Android prebuilt libraries (56MB -> 17MB)

## 0.0.1

* Initial release
* HLS to MP4 conversion via dart:ffi
* iOS, Android, and macOS support
* Progress callbacks via isolate-based API
* AES-128-CBC encrypted segment support
* Multi-variant playlist support (auto-selects highest bandwidth)
