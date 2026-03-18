#!/usr/bin/env bash
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="$PROJECT_DIR/build"
CMAKE_PREFIX="/opt/homebrew/opt/curl;/opt/homebrew/opt/mbedtls@3"

usage() {
    echo "Usage: $0 [command]"
    echo ""
    echo "Commands:"
    echo "  configure   Run CMake configure step"
    echo "  build       Build all targets (default)"
    echo "  test        Build and run unit tests"
    echo "  run         Build and run the video converter (run_videos)"
    echo "  clean       Remove the build directory"
    echo "  all         Configure, build, and test"
}

do_configure() {
    mkdir -p "$BUILD_DIR"
    cmake -S "$PROJECT_DIR" -B "$BUILD_DIR" \
        -DCMAKE_PREFIX_PATH="$CMAKE_PREFIX"
}

do_build() {
    [ -f "$BUILD_DIR/CMakeCache.txt" ] || do_configure
    cmake --build "$BUILD_DIR"
}

do_test() {
    do_build
    ctest --test-dir "$BUILD_DIR" --output-on-failure
}

do_run() {
    [ -f "$BUILD_DIR/CMakeCache.txt" ] || do_configure
    cmake --build "$BUILD_DIR" --target run_videos
    cd "$BUILD_DIR" && ./run_videos
}

do_clean() {
    rm -rf "$BUILD_DIR"
    echo "Cleaned build directory."
}

cmd="${1:-build}"
case "$cmd" in
    configure) do_configure ;;
    build)     do_build ;;
    test)      do_test ;;
    run)       do_run ;;
    clean)     do_clean ;;
    all)       do_configure && do_build && do_test ;;
    -h|--help) usage ;;
    *)         echo "Unknown command: $cmd"; usage; exit 1 ;;
esac
