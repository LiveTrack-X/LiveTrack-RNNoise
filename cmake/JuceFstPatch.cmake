# Makes JUCE 7.0.12's VST2 client compile against the vendored FST
# headers (thirdparty/FST, GPL-3.0) instead of the Steinberg VST2 SDK.
#
# FST does not define the AudioMasterOpcodesX enum type (its host
# opcodes live in t_fstHostOpcode), so the one place JUCE names that
# type is changed to plain int. This is the same change
# werman/noise-suppression-for-voice carries in its vendored JUCE.
#
# Implemented as a verified string replacement instead of a unified
# diff so it works identically on Windows/macOS/Linux without
# patch/git. Fails configure loudly if the upstream source does not
# match.

if(NOT DEFINED SOURCE_DIR)
    message(FATAL_ERROR "JuceFstPatch: SOURCE_DIR not set")
endif()

set(_file "${SOURCE_DIR}/modules/juce_audio_plugin_client/juce_audio_plugin_client_VST2.cpp")
file(READ "${_file}" _content)
string(FIND "${_content}" "int opcode;" _already)
if(_already EQUAL -1)
    string(FIND "${_content}" "Vst2::AudioMasterOpcodesX opcode;" _pos)
    if(_pos EQUAL -1)
        message(FATAL_ERROR
            "JuceFstPatch: pattern not found in ${_file}")
    endif()
    string(REPLACE "Vst2::AudioMasterOpcodesX opcode;" "int opcode;"
        _content "${_content}")
    file(WRITE "${_file}" "${_content}")
endif()

message(STATUS "LiveTrack RNNoise: JUCE FST compatibility patch applied")
