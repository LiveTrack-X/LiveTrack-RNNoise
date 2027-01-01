cmake_minimum_required(VERSION 3.22)

project(LiveTrackRNNoise VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)

# ---------------------------------------------------------------------------
# Options
# ---------------------------------------------------------------------------
option(LIVETRACK_RNNOISE_BUILD_STANDALONE "Build the standalone app" ON)

# VST2: Steinberg discontinued VST2 SDK licensing in 2018 and the SDK cannot
# be redistributed. Like DirectPipe, the VST2 format is built by default;
# instead of the Steinberg SDK it uses the vendored FST headers
# (thirdparty/FST, GPL-3.0, reverse-engineered VST2 interface headers, the
# same approach as werman/noise-suppression-for-voice). If you hold a real
# VST2 SDK, point VST2_SDK_PATH at it (the directory containing
# pluginterfaces/vst2.x) to use that instead. JUCE is pinned to 7.0.12
# because JUCE 8 removed VST2 support entirely.
option(LIVETRACK_RNNOISE_BUILD_VST2 "Build the VST2 plug-in" ON)
set(VST2_SDK_PATH "" CACHE PATH "Path to the VST2 SDK (contains pluginterfaces/vst2.x); empty = vendored FST headers")

# ---------------------------------------------------------------------------
# Dependencies (fetched at configure time)
# ---------------------------------------------------------------------------
include(FetchContent)

FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 7.0.12
    GIT_SHALLOW TRUE
    # Lets the VST2 client compile against the vendored FST headers
    # instead of the Steinberg SDK; see cmake/JuceFstPatch.cmake.
    PATCH_COMMAND ${CMAKE_COMMAND}
        -DSOURCE_DIR=<SOURCE_DIR>
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/JuceFstPatch.cmake")

# The release tarball (unlike the git tree) contains the generated default
# model weights, src/rnnoise_data.c.
FetchContent_Declare(rnnoise
    URL https://github.com/xiph/rnnoise/releases/download/v0.2/rnnoise-0.2.tar.gz
    URL_HASH SHA256=90fce4b00b9ff24c08dbfe31b82ffd43bae383d85c5535676d28b0a2b11c0d37
    # Adds rnnoise_set_gain_floor() for the Attenuation Limit parameter
    # and retrained-model support (1536-wide dense/vad; the stock arrays
    # keep a separate 384-wide init). BSD-3-Clause permits these
    # modifications; see THIRD_PARTY_NOTICES.md.
    PATCH_COMMAND ${CMAKE_COMMAND}
        -DSOURCE_DIR=<SOURCE_DIR>
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/RnnoiseGainFloorPatch.cmake")

FetchContent_MakeAvailable(JUCE rnnoise)

# ---------------------------------------------------------------------------
# RNNoise (BSD-3-Clause, see THIRD_PARTY_NOTICES.md)
# ---------------------------------------------------------------------------
option(LIVETRACK_RNNOISE_AVX "Use AVX for float linear layers on supported x64 processors" ON)
set(_lt_pitch "${rnnoise_SOURCE_DIR}/src/pitch.c")
set(_lt_avx OFF)
set(_lt_native_x64 OFF)
set(_lt_inference ${rnnoise_SOURCE_DIR}/src/nnet.c)
if(CMAKE_SIZEOF_VOID_P EQUAL 8
        AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$"
        AND NOT CMAKE_GENERATOR_PLATFORM MATCHES "[Aa][Rr][Mm]"
        AND NOT APPLE AND NOT CMAKE_CROSSCOMPILING
        AND CMAKE_C_COMPILER_ID MATCHES "^(MSVC|Clang|GNU)$")
    set(_lt_native_x64 ON)
endif()
if(LIVETRACK_RNNOISE_AVX AND _lt_native_x64)
    # Only the two linear kernels receive the AVX compiler option.
    # Keep separate multiply and add, as in the SSE2 reference path.
    set(_lt_avx ON)

    # The pinned pitch search has no dispatch hook. Change only its coarse
    # correlation call in a build-local copy, keeping the original for tails.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_lt_pitch}")
    file(READ "${_lt_pitch}" _pitch_source)
    set(_coarse_args "x_lp4, y_lp4, xcorr, len>>2, max_pitch>>2")
    string(REPLACE "rnn_pitch_xcorr(${_coarse_args})" "livetrack_pitch_xcorr(${_coarse_args})"
        _pitch_body "${_pitch_source}")
    if(_pitch_body STREQUAL _pitch_source)
        message(FATAL_ERROR "Review the RNNoise coarse pitch search before building the x64 path")
    endif()
    set(_lt_pitch "${CMAKE_CURRENT_BINARY_DIR}/generated/pitch_x64.c")
    file(CONFIGURE OUTPUT "${_lt_pitch}"
        CONTENT "#include \"pitch_rows.h\"\n${_pitch_body}" @ONLY)
    list(APPEND _lt_pitch cmake/rnnoise-shim/pitch_rows.c)
    unset(_pitch_source)
    unset(_pitch_body)

    set(_lt_kernel cmake/rnnoise-shim/float_rows_avx.c
                   cmake/rnnoise-shim/paired_rows_avx.c)
    # The 960-point transform uses the x64 SSE2 baseline.
    set(_lt_inference cmake/rnnoise-shim/nnet_dispatch.c
                      cmake/rnnoise-shim/fft960.c
                      cmake/rnnoise-shim/packed.cpp ${_lt_kernel})
    if(MSVC)
        set_source_files_properties(${_lt_kernel} PROPERTIES COMPILE_OPTIONS "/arch:AVX;/fp:precise")
    else()
        set_source_files_properties(${_lt_kernel} PROPERTIES COMPILE_OPTIONS "-mavx;-mno-avx2;-mno-fma;-ffp-contract=off")
    endif()
endif()

add_library(rnnoise STATIC
    cmake/rnnoise-shim/stereo_dispatch.c
    ${_lt_inference}
    ${rnnoise_SOURCE_DIR}/src/celt_lpc.c
    ${rnnoise_SOURCE_DIR}/src/kiss_fft.c
    ${rnnoise_SOURCE_DIR}/src/nnet_default.c
    ${rnnoise_SOURCE_DIR}/src/parse_lpcnet_weights.c
    ${_lt_pitch}
    ${rnnoise_SOURCE_DIR}/src/rnn.c
    ${rnnoise_SOURCE_DIR}/src/rnnoise_data.c
    ${rnnoise_SOURCE_DIR}/src/rnnoise_tables.c)

if(_lt_avx)
    target_compile_definitions(rnnoise PRIVATE LIVETRACK_AVX_DISPATCH=1)
endif()

target_include_directories(rnnoise
    PUBLIC ${rnnoise_SOURCE_DIR}/include
    # cmake/rnnoise-shim provides os_support.h, missing from the
    # RNNoise 0.2 tarball but included by its scalar/NEON vec paths.
    PRIVATE ${rnnoise_SOURCE_DIR}/src
            ${CMAKE_CURRENT_SOURCE_DIR}/Source
            ${CMAKE_CURRENT_SOURCE_DIR}/cmake/rnnoise-shim)

set_target_properties(rnnoise PROPERTIES POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    target_compile_options(rnnoise PRIVATE /W0)
    # MSVC does not define __SSE2__ even though x64 targets it by default,
    # so vec.h falls through to a missing os_support.h. Define it so the
    # SSE2 path in vec_avx.h is used, matching GCC/Clang on x86_64.
    target_compile_definitions(rnnoise PRIVATE __SSE2__=1)
else()
    target_compile_options(rnnoise PRIVATE -w)
    if(_lt_native_x64)
        # A compiler that defaults to x86-64-v3 would select RNNoise's
        # FMA intrinsics even in compute_linear_c. Keep the baseline safe
        # before the CPU probe and use the same rounding with AVX on/off.
        # The per-source option above enables AVX only for the two linear kernels.
        target_compile_options(rnnoise PRIVATE -march=x86-64 -mno-avx -mno-fma -ffp-contract=off)
    endif()
    target_link_libraries(rnnoise PUBLIC m)
endif()

# ---------------------------------------------------------------------------
# Retrained LiveTrack RNNoise model blob (optional; see models/README.md)
# ---------------------------------------------------------------------------
set(LIVETRACK_RNNOISE_MODEL_BLOB "${CMAKE_CURRENT_SOURCE_DIR}/models/livetrack_rnnoise_model.bin")
set(LIVETRACK_RNNOISE_MODEL_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated/LiveTrackRNNoiseModelData.h")

# Track addition/removal too. Removing the blob changes the input list
# and must invalidate an already generated header even with Makefiles.
file(GLOB _model_input LIST_DIRECTORIES false CONFIGURE_DEPENDS "${LIVETRACK_RNNOISE_MODEL_BLOB}")
set(_model_stamp "${CMAKE_CURRENT_BINARY_DIR}/generated/model-input.txt")
file(GENERATE OUTPUT "${_model_stamp}" CONTENT "${_model_input}\n")

add_custom_command(
    OUTPUT "${LIVETRACK_RNNOISE_MODEL_HEADER}"
    COMMAND ${CMAKE_COMMAND}
        -DINPUT=${_model_input}
        -DOUTPUT=${LIVETRACK_RNNOISE_MODEL_HEADER}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedModel.cmake"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/EmbedModel.cmake" "${_model_stamp}" ${_model_input}
    COMMENT "Embedding LiveTrack RNNoise model blob"
    VERBATIM)

# Give the custom command exactly one owner. Otherwise parallel Makefiles
# can start a second writer while the other target already reads the header.
add_custom_target(livetrack_model_header DEPENDS "${LIVETRACK_RNNOISE_MODEL_HEADER}")

# ---------------------------------------------------------------------------
# Plug-in
# ---------------------------------------------------------------------------
set(LIVETRACK_RNNOISE_FORMATS VST3)
if(APPLE)
    list(APPEND LIVETRACK_RNNOISE_FORMATS AU)
endif()
if(LIVETRACK_RNNOISE_BUILD_STANDALONE)
    list(APPEND LIVETRACK_RNNOISE_FORMATS Standalone)
endif()
if(LIVETRACK_RNNOISE_BUILD_VST2)
    if(VST2_SDK_PATH)
        juce_set_vst2_sdk_path("${VST2_SDK_PATH}")
    else()
        # JUCE expects <sdk>/pluginterfaces/vst2.x/aeffect.h; stage the
        # vendored FST headers into that layout in the build tree.
        set(_fst_sdk "${CMAKE_CURRENT_BINARY_DIR}/fst-vst2-sdk")
        file(MAKE_DIRECTORY "${_fst_sdk}/pluginterfaces/vst2.x")
        foreach(_hdr aeffect.h aeffectx.h fst.h)
            configure_file(
                "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/FST/fst/${_hdr}"
                "${_fst_sdk}/pluginterfaces/vst2.x/${_hdr}"
                COPYONLY)
        endforeach()
        juce_set_vst2_sdk_path("${_fst_sdk}")
    endif()
    list(APPEND LIVETRACK_RNNOISE_FORMATS VST)
endif()

juce_add_plugin(LiveTrackRNNoise
    COMPANY_NAME "LiveTrack"
    BUNDLE_ID "net.flathome.livetrackrnnoise"
    PLUGIN_MANUFACTURER_CODE LvTr
    PLUGIN_CODE LtRn
    FORMATS ${LIVETRACK_RNNOISE_FORMATS}
    PRODUCT_NAME "LiveTrack RNNoise"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Restoration
    AU_MAIN_TYPE kAudioUnitType_Effect)

juce_generate_juce_header(LiveTrackRNNoise)

target_sources(LiveTrackRNNoise PRIVATE
    Source/DenoiseEngine.cpp
    Source/DenoiseEngine.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h)
add_dependencies(LiveTrackRNNoise livetrack_model_header)

# Auto L/R must round the two weighted samples the same way after a
# channel swap. Fusing either product into the sum can make opposite
# orientations differ by one rounding step on FMA-capable targets.
# Keep the processor and its direct routing test on the same rules.
if(CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$"
        AND NOT CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    set_property(SOURCE Source/PluginProcessor.cpp tests/editor_test.cpp
        APPEND PROPERTY COMPILE_OPTIONS "-ffp-contract=off")
endif()

target_include_directories(LiveTrackRNNoise PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}/generated")

target_compile_definitions(LiveTrackRNNoise PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0)

# The editor's update check needs HTTPS. Windows/macOS use native APIs;
# on Linux JUCE needs libcurl for that, otherwise the check just reports
# "unavailable".
if(UNIX AND NOT APPLE)
    find_package(CURL)
    if(CURL_FOUND)
        target_compile_definitions(LiveTrackRNNoise PUBLIC JUCE_USE_CURL=1)
        target_link_libraries(LiveTrackRNNoise PRIVATE CURL::libcurl)
    else()
        message(WARNING "libcurl not found: update check will be unavailable on Linux")
        target_compile_definitions(LiveTrackRNNoise PUBLIC JUCE_USE_CURL=0)
    endif()
else()
    target_compile_definitions(LiveTrackRNNoise PUBLIC JUCE_USE_CURL=0)
endif()

# The FST headers have no vstfxstore.h, so the VST3 client must not try
# to include VST2 headers for preset compatibility (same as
# werman/noise-suppression-for-voice).
target_compile_definitions(LiveTrackRNNoise PUBLIC JUCE_VST3_CAN_REPLACE_VST2=0)

target_link_libraries(LiveTrackRNNoise
    PRIVATE
        juce::juce_audio_utils
        rnnoise
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Tests (engine: no JUCE; editor: JUCE GUI, needs a display or Xvfb)
# ---------------------------------------------------------------------------
option(LIVETRACK_RNNOISE_BUILD_TESTS "Build DenoiseEngine and editor tests" OFF)
if(LIVETRACK_RNNOISE_BUILD_TESTS)
    enable_testing()
    if(_lt_avx)
        add_executable(livetrack_linear_test tests/linear_test.c)
        target_include_directories(livetrack_linear_test PRIVATE
            ${rnnoise_SOURCE_DIR}/src cmake/rnnoise-shim)
        target_link_libraries(livetrack_linear_test PRIVATE rnnoise)
        add_test(NAME linear_dispatch COMMAND livetrack_linear_test)

        add_executable(livetrack_fft_test tests/fft_test.c)
        target_include_directories(livetrack_fft_test PRIVATE
            ${rnnoise_SOURCE_DIR}/src cmake/rnnoise-shim)
        target_link_libraries(livetrack_fft_test PRIVATE rnnoise)
        add_test(NAME fft_parity COMMAND livetrack_fft_test)

        # Each process constructs at most one model-specific layout.
        find_package(Threads REQUIRED)
        add_executable(livetrack_packed_test tests/packed_test.cpp)
        add_dependencies(livetrack_packed_test livetrack_model_header)
        target_include_directories(livetrack_packed_test PRIVATE
            Source "${CMAKE_CURRENT_BINARY_DIR}/generated" ${rnnoise_SOURCE_DIR}/src cmake/rnnoise-shim)
        target_link_libraries(livetrack_packed_test PRIVATE rnnoise Threads::Threads)
        foreach(_case embedded synthetic column unaligned count shape negative absent)
            add_test(NAME packed_${_case} COMMAND livetrack_packed_test ${_case})
            set_tests_properties(packed_${_case} PROPERTIES SKIP_RETURN_CODE 77)
        endforeach()
    endif()
    add_executable(livetrack_rnnoise_engine_test
        tests/engine_test.cpp
        Source/DenoiseEngine.cpp)
    add_dependencies(livetrack_rnnoise_engine_test livetrack_model_header)
    target_include_directories(livetrack_rnnoise_engine_test PRIVATE
        Source
        "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(livetrack_rnnoise_engine_test PRIVATE rnnoise)
    add_test(NAME engine COMMAND livetrack_rnnoise_engine_test)

    add_executable(livetrack_stereo_test tests/stereo_test.cpp)
    add_dependencies(livetrack_stereo_test livetrack_model_header)
    target_include_directories(livetrack_stereo_test PRIVATE Source "${CMAKE_CURRENT_BINARY_DIR}/generated")
    if(_lt_avx)
        target_compile_definitions(livetrack_stereo_test PRIVATE LIVETRACK_AVX_DISPATCH=1)
    endif()
    target_link_libraries(livetrack_stereo_test PRIVATE rnnoise)
    add_test(NAME stereo_parity COMMAND livetrack_stereo_test)

    # Regression test for the Model selector showing "(no choices)":
    # ComboBoxAttachment does not populate items, the editor must.
    add_executable(livetrack_rnnoise_editor_test
        tests/editor_test.cpp)
    target_include_directories(livetrack_rnnoise_editor_test PRIVATE
        Source
        "${CMAKE_CURRENT_BINARY_DIR}/LiveTrackRNNoise_artefacts/JuceLibraryCode")
    target_link_libraries(livetrack_rnnoise_editor_test
        PRIVATE LiveTrackRNNoise juce::juce_gui_basics rnnoise)
    add_test(NAME editor COMMAND livetrack_rnnoise_editor_test)
endif()
