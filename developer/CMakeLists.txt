# SPDX-License-Identifier: GPL-3.0-or-later
# Root CMake project inside the developer ZIP. No JUCE, network or plug-in host.
cmake_minimum_required(VERSION 3.22)
project(LiveTrackV1 VERSION 1.0.0 LANGUAGES C)

set(archive "${CMAKE_CURRENT_SOURCE_DIR}/vendor/rnnoise-0.2.tar.gz")
set(weights "${CMAKE_CURRENT_SOURCE_DIR}/models/livetrack_rnnoise_model.bin")
file(SHA256 "${archive}" archive_hash)
file(SHA256 "${weights}" model_hash)
if(NOT archive_hash STREQUAL "90fce4b00b9ff24c08dbfe31b82ffd43bae383d85c5535676d28b0a2b11c0d37")
    message(FATAL_ERROR "RNNoise v0.2 archive checksum mismatch")
endif()
if(NOT model_hash STREQUAL "9d47341704189318a191c23890e5dbc9dc955cc45c09894ebcc08203f2e9b51a")
    message(FATAL_ERROR "LiveTrack V1 weights checksum mismatch")
endif()

set(upstream "${CMAKE_CURRENT_BINARY_DIR}/vendor/rnnoise-0.2")
file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/vendor")
execute_process(COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${upstream}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/RnnoiseGainFloorPatch.cmake"
    COMMAND_ERROR_IS_FATAL ANY)

set(src "${upstream}/src")
add_library(livetrack_v1 STATIC
    "${src}/denoise.c" "${src}/nnet.c" "${src}/celt_lpc.c"
    "${src}/kiss_fft.c" "${src}/nnet_default.c" "${src}/parse_lpcnet_weights.c"
    "${src}/pitch.c" "${src}/rnn.c" "${src}/rnnoise_data.c" "${src}/rnnoise_tables.c")
add_library(LiveTrack::V1 ALIAS livetrack_v1)
set_target_properties(livetrack_v1 PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)
target_include_directories(livetrack_v1 PUBLIC "${upstream}/include"
    PRIVATE "${src}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/rnnoise-shim")
if(MSVC)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(AMD64|amd64|x86_64)$" AND NOT CMAKE_GENERATOR_PLATFORM MATCHES "[Aa][Rr][Mm]")
        target_compile_definitions(livetrack_v1 PRIVATE __SSE2__=1)
    endif()
else()
    target_link_libraries(livetrack_v1 PUBLIC m)
endif()

if(PROJECT_IS_TOP_LEVEL)
    enable_language(CXX)
    add_executable(v1_smoke examples/v1_smoke.cpp)
    target_compile_features(v1_smoke PRIVATE cxx_std_17)
    target_link_libraries(v1_smoke PRIVATE LiveTrack::V1)
    enable_testing()
    add_test(NAME load_and_process COMMAND v1_smoke "${weights}")
endif()
