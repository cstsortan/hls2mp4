#!/usr/bin/env bash
set -euo pipefail

# Cross-compile curl and mbedtls for Android NDK
# Usage: ./build_android_deps.sh [NDK_PATH]
#
# Builds static libraries for arm64-v8a, armeabi-v7a, and x86_64.
# Output: android/prebuilt/<ABI>/{lib,include}/

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
OUTPUT_DIR="$SCRIPT_DIR/prebuilt"

# Find NDK
if [ -n "${1:-}" ]; then
    NDK="$1"
elif [ -n "${ANDROID_NDK_HOME:-}" ]; then
    NDK="$ANDROID_NDK_HOME"
elif [ -n "${ANDROID_HOME:-}" ]; then
    NDK=$(ls -d "$ANDROID_HOME/ndk/"* 2>/dev/null | sort -V | tail -1)
else
    NDK=$(ls -d "$HOME/Library/Android/sdk/ndk/"* 2>/dev/null | sort -V | tail -1)
fi

if [ ! -d "$NDK" ]; then
    echo "Error: Android NDK not found. Pass NDK path as argument or set ANDROID_NDK_HOME."
    exit 1
fi
echo "Using NDK: $NDK"

TOOLCHAIN="$NDK/build/cmake/android.toolchain.cmake"
ABIS="arm64-v8a armeabi-v7a x86_64"
API_LEVEL=24

MBEDTLS_VERSION="3.6.3"
CURL_VERSION="8.12.1"

WORK_DIR="$SCRIPT_DIR/.deps_build"
mkdir -p "$WORK_DIR"

# --- Download sources ---
download_if_needed() {
    local url="$1" dest="$2"
    if [ ! -f "$dest" ]; then
        echo "Downloading $(basename "$dest")..."
        curl -L -o "$dest" "$url"
    fi
}

MBEDTLS_TAR="$WORK_DIR/mbedtls-$MBEDTLS_VERSION.tar.bz2"
CURL_TAR="$WORK_DIR/curl-$CURL_VERSION.tar.gz"

download_if_needed \
    "https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-$MBEDTLS_VERSION/mbedtls-$MBEDTLS_VERSION.tar.bz2" \
    "$MBEDTLS_TAR"

download_if_needed \
    "https://curl.se/download/curl-$CURL_VERSION.tar.gz" \
    "$CURL_TAR"

# --- Build for each ABI ---
for ABI in $ABIS; do
    echo ""
    echo "========================================"
    echo "  Building for $ABI"
    echo "========================================"

    PREFIX="$OUTPUT_DIR/$ABI"
    mkdir -p "$PREFIX"

    BUILD_MBEDTLS="$WORK_DIR/mbedtls-build-$ABI"
    BUILD_CURL="$WORK_DIR/curl-build-$ABI"
    SRC_MBEDTLS="$WORK_DIR/mbedtls-$MBEDTLS_VERSION"
    SRC_CURL="$WORK_DIR/curl-$CURL_VERSION"

    # Extract sources (shared across ABIs)
    if [ ! -d "$SRC_MBEDTLS" ]; then
        tar xf "$MBEDTLS_TAR" -C "$WORK_DIR"
    fi
    if [ ! -d "$SRC_CURL" ]; then
        tar xf "$CURL_TAR" -C "$WORK_DIR"
    fi

    # --- Build mbedTLS ---
    if [ ! -f "$PREFIX/lib/libmbedcrypto.a" ]; then
        echo "--- Building mbedTLS for $ABI ---"
        rm -rf "$BUILD_MBEDTLS"
        cmake -S "$SRC_MBEDTLS" -B "$BUILD_MBEDTLS" \
            -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
            -DANDROID_ABI="$ABI" \
            -DANDROID_NATIVE_API_LEVEL="$API_LEVEL" \
            -DCMAKE_INSTALL_PREFIX="$PREFIX" \
            -DCMAKE_BUILD_TYPE=Release \
            -DENABLE_TESTING=OFF \
            -DENABLE_PROGRAMS=OFF \
            -DMBEDTLS_FATAL_WARNINGS=OFF \
            -DGEN_FILES=OFF \
            > /dev/null 2>&1
        cmake --build "$BUILD_MBEDTLS" -j$(sysctl -n hw.ncpu) > /dev/null 2>&1
        cmake --install "$BUILD_MBEDTLS" > /dev/null 2>&1
        echo "  mbedTLS installed to $PREFIX"
    else
        echo "  mbedTLS already built for $ABI"
    fi

    # --- Build curl ---
    if [ ! -f "$PREFIX/lib/libcurl.a" ]; then
        echo "--- Building curl for $ABI ---"
        rm -rf "$BUILD_CURL"
        cmake -S "$SRC_CURL" -B "$BUILD_CURL" \
            -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
            -DANDROID_ABI="$ABI" \
            -DANDROID_NATIVE_API_LEVEL="$API_LEVEL" \
            -DCMAKE_INSTALL_PREFIX="$PREFIX" \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_FIND_ROOT_PATH="$PREFIX" \
            -DBUILD_SHARED_LIBS=OFF \
            -DBUILD_CURL_EXE=OFF \
            -DBUILD_TESTING=OFF \
            -DCURL_USE_MBEDTLS=ON \
            -DCURL_USE_OPENSSL=OFF \
            -DCURL_DISABLE_LDAP=ON \
            -DCURL_DISABLE_LDAPS=ON \
            -DHTTP_ONLY=ON \
            -DUSE_LIBIDN2=OFF \
            -DCURL_USE_LIBPSL=OFF \
            -DCURL_USE_LIBSSH2=OFF \
            -DCURL_ZLIB=OFF \
            > /dev/null 2>&1
        cmake --build "$BUILD_CURL" -j$(sysctl -n hw.ncpu) > /dev/null 2>&1
        cmake --install "$BUILD_CURL" > /dev/null 2>&1
        echo "  curl installed to $PREFIX"
    else
        echo "  curl already built for $ABI"
    fi
done

echo ""
echo "========================================"
echo "  All done! Prebuilts in: $OUTPUT_DIR"
echo "========================================"
ls -d "$OUTPUT_DIR"/*/
