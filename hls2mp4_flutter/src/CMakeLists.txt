cmake_minimum_required(VERSION 3.10)

project(hls2mp4_flutter_library VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# --- Sources ---
set(HLS2MP4_SOURCES
    src/hls2mp4.c
    src/http.c
    src/m3u8.c
    src/ts_demux.c
    src/aes.c
    src/muxer.c
)

add_library(hls2mp4_flutter SHARED ${HLS2MP4_SOURCES})

target_include_directories(hls2mp4_flutter PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)

set_target_properties(hls2mp4_flutter PROPERTIES
    PUBLIC_HEADER include/hls2mp4.h
    OUTPUT_NAME "hls2mp4_flutter"
)

target_compile_definitions(hls2mp4_flutter PUBLIC DART_SHARED_LIB)

if(ANDROID)
    # Support Android 15 16k page size
    target_link_options(hls2mp4_flutter PRIVATE "-Wl,-z,max-page-size=16384")

    # Android: use prebuilt curl and mbedtls from android/prebuilt/<ABI>/
    set(PREBUILT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../android/prebuilt/${ANDROID_ABI}")

    target_include_directories(hls2mp4_flutter PRIVATE
        "${PREBUILT_DIR}/include"
    )
    target_link_libraries(hls2mp4_flutter PRIVATE
        "${PREBUILT_DIR}/lib/libcurl.a"
        "${PREBUILT_DIR}/lib/libmbedtls.a"
        "${PREBUILT_DIR}/lib/libmbedx509.a"
        "${PREBUILT_DIR}/lib/libmbedcrypto.a"
    )
else()
    # macOS / desktop: find system packages
    find_package(CURL REQUIRED)
    target_link_libraries(hls2mp4_flutter PRIVATE CURL::libcurl)

    find_package(MbedTLS QUIET)
    if(MbedTLS_FOUND)
        if(TARGET MbedTLS::tfpsacrypto)
            target_link_libraries(hls2mp4_flutter PRIVATE MbedTLS::mbedtls MbedTLS::tfpsacrypto)
        elseif(TARGET MbedTLS::mbedcrypto)
            target_link_libraries(hls2mp4_flutter PRIVATE MbedTLS::mbedtls MbedTLS::mbedcrypto)
        else()
            target_link_libraries(hls2mp4_flutter PRIVATE MbedTLS::mbedtls)
        endif()
        get_target_property(MBEDTLS_INC MbedTLS::mbedtls INTERFACE_INCLUDE_DIRECTORIES)
        if(MBEDTLS_INC)
            target_include_directories(hls2mp4_flutter PRIVATE ${MBEDTLS_INC})
        endif()
    else()
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(MBEDTLS IMPORTED_TARGET mbedtls mbedcrypto)
        endif()
        if(MBEDTLS_FOUND)
            target_link_libraries(hls2mp4_flutter PRIVATE PkgConfig::MBEDTLS)
        else()
            find_library(MBEDTLS_LIB mbedtls)
            find_library(MBEDCRYPTO_LIB NAMES mbedcrypto tfpsacrypto)
            find_path(MBEDTLS_INC_DIR mbedtls/aes.h)
            if(MBEDTLS_LIB AND MBEDCRYPTO_LIB AND MBEDTLS_INC_DIR)
                target_link_libraries(hls2mp4_flutter PRIVATE ${MBEDTLS_LIB} ${MBEDCRYPTO_LIB})
                target_include_directories(hls2mp4_flutter PRIVATE ${MBEDTLS_INC_DIR})
            else()
                message(FATAL_ERROR "mbedTLS not found")
            endif()
        endif()
    endif()
endif()
