cmake_minimum_required(VERSION 3.15)
project(hls2mp4 VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(BUILD_TESTS "Build test executables" ON)

# --- Dependencies ---
find_package(CURL REQUIRED)
find_package(MbedTLS QUIET)

if(MbedTLS_FOUND)
    # mbedTLS 4.x uses tfpsacrypto; 3.x uses mbedcrypto
    if(TARGET MbedTLS::tfpsacrypto)
        set(MBEDTLS_LIBRARIES MbedTLS::mbedtls MbedTLS::tfpsacrypto)
    elseif(TARGET MbedTLS::mbedcrypto)
        set(MBEDTLS_LIBRARIES MbedTLS::mbedtls MbedTLS::mbedcrypto)
    else()
        set(MBEDTLS_LIBRARIES MbedTLS::mbedtls)
    endif()
    get_target_property(MBEDTLS_INCLUDE_DIRS MbedTLS::mbedtls INTERFACE_INCLUDE_DIRECTORIES)
else()
    # Try pkg-config as fallback
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(MBEDTLS IMPORTED_TARGET mbedtls mbedcrypto)
    endif()

    if(MBEDTLS_FOUND)
        set(MBEDTLS_LIBRARIES PkgConfig::MBEDTLS)
    else()
        # Manual fallback — try to find the libraries directly
        find_library(MBEDTLS_LIB mbedtls)
        find_library(MBEDCRYPTO_LIB NAMES mbedcrypto tfpsacrypto)
        find_library(MBEDX509_LIB mbedx509)
        find_path(MBEDTLS_INCLUDE_DIR mbedtls/aes.h)

        if(MBEDTLS_LIB AND MBEDCRYPTO_LIB AND MBEDTLS_INCLUDE_DIR)
            set(MBEDTLS_LIBRARIES ${MBEDTLS_LIB} ${MBEDX509_LIB} ${MBEDCRYPTO_LIB})
            set(MBEDTLS_INCLUDE_DIRS ${MBEDTLS_INCLUDE_DIR})
        else()
            message(FATAL_ERROR "mbedTLS not found. Install with: brew install mbedtls (macOS) or apt install libmbedtls-dev (Ubuntu)")
        endif()
    endif()
endif()

# --- Library sources ---
set(HLS2MP4_SOURCES
    src/hls2mp4.c
    src/http.c
    src/m3u8.c
    src/ts_demux.c
    src/aes.c
    src/muxer.c
)

# --- Static library ---
add_library(hls2mp4_static STATIC ${HLS2MP4_SOURCES})
target_include_directories(hls2mp4_static
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party
        ${MBEDTLS_INCLUDE_DIRS}
)
target_link_libraries(hls2mp4_static
    PUBLIC CURL::libcurl
    PRIVATE ${MBEDTLS_LIBRARIES}
)
set_target_properties(hls2mp4_static PROPERTIES OUTPUT_NAME hls2mp4)

# --- Shared library ---
add_library(hls2mp4_shared SHARED ${HLS2MP4_SOURCES})
target_include_directories(hls2mp4_shared
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party
        ${MBEDTLS_INCLUDE_DIRS}
)
target_link_libraries(hls2mp4_shared
    PUBLIC CURL::libcurl
    PRIVATE ${MBEDTLS_LIBRARIES}
)
set_target_properties(hls2mp4_shared PROPERTIES
    OUTPUT_NAME hls2mp4
    VERSION ${PROJECT_VERSION}
    SOVERSION 1
)

# --- CMake export alias ---
add_library(hls2mp4::hls2mp4 ALIAS hls2mp4_static)

# --- Tests ---
if(BUILD_TESTS)
    enable_testing()

    add_executable(test_m3u8 tests/test_m3u8.c src/m3u8.c)
    target_include_directories(test_m3u8 PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    target_link_libraries(test_m3u8 PRIVATE m)
    add_test(NAME test_m3u8 COMMAND test_m3u8)

    add_executable(test_ts_demux tests/test_ts_demux.c src/ts_demux.c)
    target_include_directories(test_ts_demux PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src
    )
    add_test(NAME test_ts_demux COMMAND test_ts_demux)

    add_executable(test_aes tests/test_aes.c src/aes.c)
    target_include_directories(test_aes PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${MBEDTLS_INCLUDE_DIRS}
    )
    target_link_libraries(test_aes PRIVATE ${MBEDTLS_LIBRARIES})
    add_test(NAME test_aes COMMAND test_aes)

    add_executable(run_videos tests/run_videos.c)
    target_link_libraries(run_videos PRIVATE hls2mp4_static ${MBEDTLS_LIBRARIES})
    target_include_directories(run_videos PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${MBEDTLS_INCLUDE_DIRS}
    )
endif()

# --- Install ---
install(TARGETS hls2mp4_static hls2mp4_shared
    EXPORT hls2mp4Targets
    ARCHIVE DESTINATION lib
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
)
install(FILES include/hls2mp4.h DESTINATION include)
install(EXPORT hls2mp4Targets
    FILE hls2mp4Targets.cmake
    NAMESPACE hls2mp4::
    DESTINATION lib/cmake/hls2mp4
)
