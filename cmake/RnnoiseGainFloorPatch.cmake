# Applies the LiveTrack RNNoise gain-floor extension to the fetched
# RNNoise v0.2 sources (BSD-3-Clause; see THIRD_PARTY_NOTICES.md).
#
# RNNoise's public API only exposes processed audio, not the per-band
# gains, so an attenuation limit cannot be implemented from outside
# without reintroducing dry signal broadband. This patch adds a
# per-state gain floor inside denoise.c:
#   - DenoiseState gains a `gain_floor` field (0 = unlimited, the
#     memset in rnnoise_init makes that the default, so stock behaviour
#     and model compatibility are unchanged).
#   - The band gains g[i] are clamped to at least gain_floor before
#     being interpolated and applied.
#   - rnnoise_set_gain_floor() is declared in rnnoise.h.
#
# Implemented as verified string replacements instead of a unified diff
# so it works identically on Windows/macOS/Linux without patch/git.
# Fails configure loudly if the upstream source does not match.

if(NOT DEFINED SOURCE_DIR)
    message(FATAL_ERROR "RnnoiseGainFloorPatch: SOURCE_DIR not set")
endif()

function(apply_replacement file old new)
    file(READ "${file}" content)
    string(FIND "${content}" "${new}" already)
    if(NOT already EQUAL -1)
        return() # already patched (re-configure over a populated tree)
    endif()
    string(FIND "${content}" "${old}" pos)
    if(pos EQUAL -1)
        message(FATAL_ERROR
            "RnnoiseGainFloorPatch: pattern not found in ${file}:\n${old}")
    endif()
    string(REPLACE "${old}" "${new}" content "${content}")
    file(WRITE "${file}" "${content}")
endfunction()

apply_replacement("${SOURCE_DIR}/src/denoise.c"
    "  float lastg[NB_BANDS];"
    "  float lastg[NB_BANDS];\n  float gain_floor; /* LiveTrack RNNoise: attenuation-limit gain floor, 0 = unlimited */")

apply_replacement("${SOURCE_DIR}/src/denoise.c"
    "      g[i] = MAX16(g[i], alpha*st->lastg[i]);"
    "      g[i] = MAX16(g[i], alpha*st->lastg[i]);\n      g[i] = MAX16(g[i], st->gain_floor); /* LiveTrack RNNoise attenuation limit */")

# Append the setter at the end of denoise.c (guarded by the same
# already-patched check via a marker search).
file(READ "${SOURCE_DIR}/src/denoise.c" _denoise_c)
if(NOT _denoise_c MATCHES "rnnoise_set_gain_floor")
    file(APPEND "${SOURCE_DIR}/src/denoise.c" "
/* LiveTrack RNNoise extension: set the per-band gain floor used as an
   attenuation limit. floor is linear (0 = unlimited, 1 = no
   attenuation). Model weights are unaffected. */
void rnnoise_set_gain_floor(DenoiseState *st, float floor) {
  if (floor < 0.f) floor = 0.f;
  if (floor > 1.f) floor = 1.f;
  st->gain_floor = floor;
}
")
endif()

apply_replacement("${SOURCE_DIR}/include/rnnoise.h"
    "RNNOISE_EXPORT void rnnoise_model_free(RNNModel *model);"
    "RNNOISE_EXPORT void rnnoise_model_free(RNNModel *model);

/**
 * LiveTrack RNNoise extension (not upstream): set the per-band gain
 * floor used as an attenuation limit. floor is linear: 0 = unlimited
 * attenuation (stock behaviour), 1 = no attenuation. E.g. a 15 dB
 * attenuation limit is floor = 10^(-15/20) ~= 0.178.
 */
RNNOISE_EXPORT void rnnoise_set_gain_floor(DenoiseState *st, float floor);")

message(STATUS "LiveTrack RNNoise: RNNoise gain-floor patch applied")
