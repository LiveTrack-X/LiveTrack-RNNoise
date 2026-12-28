# Applies the LiveTrack RNNoise extensions to the fetched RNNoise
# v0.2 sources (BSD-3-Clause; see THIRD_PARTY_NOTICES.md):
#   1. the gain-floor extension described below, and
#   2. retrained-model support: the shipped LiveTrack model was
#      trained with the current upstream training architecture, whose
#      dense_out/vad_dense layers take the concatenation
#      [conv2, gru1, gru2, gru3] (4 x 384 = 1536 inputs), while the
#      v0.2 tarball's init_rnnoise/compute_rnn only know the stock
#      model's 384-wide dense input (gru3 alone). Without this patch
#      rnnoise_create() rejects the retrained blob (NULL state) and
#      the plug-in silently falls back to Original as in the withdrawn
#      builds 46b2879 and eda85a8. The patch keeps the stock arrays on a separate
#      init_rnnoise_original() (384) and makes init_rnnoise() accept
#      the retrained 1536-wide dense/vad layers; compute_rnn() picks
#      the path from dense_out.nb_inputs, so both models run in one
#      binary. It also applies the current upstream gain-smoothing
#      update (energy-compensated lastg) on the retrained-model path
#      only, so the plug-in matches the runtime the model was
#      evaluated with; the stock path keeps v0.2 behaviour. It also
#      initialises RNNModel.file in rnnoise_model_from_buffer (stock
#      leaves it uninitialised, so rnnoise_model_free fclose()s a
#      garbage pointer -- caught by the engine regression test).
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

# --- Retrained-model architecture (1536-wide dense/vad) -------------------
# Stock arrays keep their own init; the blob path gets the 1536 init.
apply_replacement("${SOURCE_DIR}/src/rnnoise_data.h"
    "int init_rnnoise(RNNoise *model, const WeightArray *arrays);"
    "int init_rnnoise(RNNoise *model, const WeightArray *arrays); /* LiveTrack RNNoise retrained model: dense/vad take [conv2,gru1,gru2,gru3] = 1536 inputs */\nint init_rnnoise_original(RNNoise *model, const WeightArray *arrays); /* stock RNNoise v0.2 arrays: dense/vad take gru3 = 384 inputs */")

apply_replacement("${SOURCE_DIR}/src/rnnoise_data.c"
    "int init_rnnoise(RNNoise *model,const WeightArray *arrays) {"
    "int init_rnnoise_original(RNNoise *model,const WeightArray *arrays) { /* stock arrays, 384-wide dense/vad */")

apply_replacement("${SOURCE_DIR}/src/denoise.c"
    "int ret = init_rnnoise(&st->model, rnnoise_arrays);"
    "int ret = init_rnnoise_original(&st->model, rnnoise_arrays);")

# Append the retrained-model init (identical layer layout except
# dense_out/vad_dense nb_inputs 384 -> 1536).
file(READ "${SOURCE_DIR}/src/rnnoise_data.c" _rnnoise_data_c)
if(NOT _rnnoise_data_c MATCHES "init_rnnoise_livetrack_marker")
    file(APPEND "${SOURCE_DIR}/src/rnnoise_data.c" "
/* init_rnnoise_livetrack_marker: LiveTrack RNNoise retrained-model
   init. Same layers as init_rnnoise_original, but dense_out and
   vad_dense take the concatenation [conv2, gru1, gru2, gru3]
   (4 x 384 = 1536 inputs), matching the training architecture the
   shipped model blob was trained with. */
#ifndef DUMP_BINARY_WEIGHTS
int init_rnnoise(RNNoise *model,const WeightArray *arrays) {
if (linear_init(&model->conv1,arrays,\"conv1_bias\",NULL,NULL,\"conv1_weights_float\",NULL,NULL,NULL,195,128)) return 1;
if (linear_init(&model->conv2,arrays,\"conv2_bias\",\"conv2_subias\",\"conv2_weights_int8\",\"conv2_weights_float\",NULL,NULL,\"conv2_scale\",384,384)) return 1;
if (linear_init(&model->gru1_input,arrays,\"gru1_input_bias\",\"gru1_input_subias\",\"gru1_input_weights_int8\",\"gru1_input_weights_float\",\"gru1_input_weights_idx\",NULL,\"gru1_input_scale\",384,1152)) return 1;
if (linear_init(&model->gru1_recurrent,arrays,\"gru1_recurrent_bias\",\"gru1_recurrent_subias\",\"gru1_recurrent_weights_int8\",\"gru1_recurrent_weights_float\",\"gru1_recurrent_weights_idx\",\"gru1_recurrent_weights_diag\",\"gru1_recurrent_scale\",384,1152)) return 1;
if (linear_init(&model->gru2_input,arrays,\"gru2_input_bias\",\"gru2_input_subias\",\"gru2_input_weights_int8\",\"gru2_input_weights_float\",\"gru2_input_weights_idx\",NULL,\"gru2_input_scale\",384,1152)) return 1;
if (linear_init(&model->gru2_recurrent,arrays,\"gru2_recurrent_bias\",\"gru2_recurrent_subias\",\"gru2_recurrent_weights_int8\",\"gru2_recurrent_weights_float\",\"gru2_recurrent_weights_idx\",\"gru2_recurrent_weights_diag\",\"gru2_recurrent_scale\",384,1152)) return 1;
if (linear_init(&model->gru3_input,arrays,\"gru3_input_bias\",\"gru3_input_subias\",\"gru3_input_weights_int8\",\"gru3_input_weights_float\",\"gru3_input_weights_idx\",NULL,\"gru3_input_scale\",384,1152)) return 1;
if (linear_init(&model->gru3_recurrent,arrays,\"gru3_recurrent_bias\",\"gru3_recurrent_subias\",\"gru3_recurrent_weights_int8\",\"gru3_recurrent_weights_float\",\"gru3_recurrent_weights_idx\",\"gru3_recurrent_weights_diag\",\"gru3_recurrent_scale\",384,1152)) return 1;
if (linear_init(&model->dense_out,arrays,\"dense_out_bias\",NULL,NULL,\"dense_out_weights_float\",NULL,NULL,NULL,1536,32)) return 1;
if (linear_init(&model->vad_dense,arrays,\"vad_dense_bias\",NULL,NULL,\"vad_dense_weights_float\",NULL,NULL,NULL,1536,1)) return 1;
return 0;
}
#endif /* DUMP_BINARY_WEIGHTS */
")
endif()

# compute_rnn: branch on dense width. 1536 = retrained model, dense/vad
# read [conv2, gru1, gru2, gru3]; 384 = stock model, gru3 alone.
apply_replacement("${SOURCE_DIR}/src/rnn.c"
    "  float tmp[MAX_NEURONS];\n  float tmp2[MAX_NEURONS];"
    "  float tmp[MAX_NEURONS];\n  float tmp2[MAX_NEURONS];\n  float cat[CONV2_OUT_SIZE + GRU1_OUT_SIZE + GRU2_OUT_SIZE + GRU3_OUT_SIZE]; /* LiveTrack RNNoise retrained-model concat */")

apply_replacement("${SOURCE_DIR}/src/rnn.c"
    "  compute_generic_conv1d(&model->conv2, tmp2, rnn->conv2_state, tmp, CONV2_IN_SIZE, ACTIVATION_TANH, arch);\n  compute_generic_gru(&model->gru1_input, &model->gru1_recurrent, rnn->gru1_state, tmp2, arch);\n  compute_generic_gru(&model->gru2_input, &model->gru2_recurrent, rnn->gru2_state, rnn->gru1_state, arch);\n  compute_generic_gru(&model->gru3_input, &model->gru3_recurrent, rnn->gru3_state, rnn->gru2_state, arch);\n  compute_generic_dense(&model->dense_out, gains, rnn->gru3_state, ACTIVATION_SIGMOID, arch);\n  compute_generic_dense(&model->vad_dense, vad, rnn->gru3_state, ACTIVATION_SIGMOID, arch);"
    "  if (model->dense_out.nb_inputs == CONV2_OUT_SIZE + GRU1_OUT_SIZE + GRU2_OUT_SIZE + GRU3_OUT_SIZE) {\n    /* LiveTrack RNNoise retrained model (1536-wide dense/vad). */\n    compute_generic_conv1d(&model->conv2, cat, rnn->conv2_state, tmp, CONV2_IN_SIZE, ACTIVATION_TANH, arch);\n    compute_generic_gru(&model->gru1_input, &model->gru1_recurrent, rnn->gru1_state, cat, arch);\n    compute_generic_gru(&model->gru2_input, &model->gru2_recurrent, rnn->gru2_state, rnn->gru1_state, arch);\n    compute_generic_gru(&model->gru3_input, &model->gru3_recurrent, rnn->gru3_state, rnn->gru2_state, arch);\n    RNN_COPY(&cat[CONV2_OUT_SIZE], rnn->gru1_state, GRU1_OUT_SIZE);\n    RNN_COPY(&cat[CONV2_OUT_SIZE+GRU1_OUT_SIZE], rnn->gru2_state, GRU2_OUT_SIZE);\n    RNN_COPY(&cat[CONV2_OUT_SIZE+GRU1_OUT_SIZE+GRU2_OUT_SIZE], rnn->gru3_state, GRU3_OUT_SIZE);\n    compute_generic_dense(&model->dense_out, gains, cat, ACTIVATION_SIGMOID, arch);\n    compute_generic_dense(&model->vad_dense, vad, cat, ACTIVATION_SIGMOID, arch);\n  } else {\n    /* Stock RNNoise v0.2 model (384-wide dense/vad, gru3 alone). */\n    compute_generic_conv1d(&model->conv2, tmp2, rnn->conv2_state, tmp, CONV2_IN_SIZE, ACTIVATION_TANH, arch);\n    compute_generic_gru(&model->gru1_input, &model->gru1_recurrent, rnn->gru1_state, tmp2, arch);\n    compute_generic_gru(&model->gru2_input, &model->gru2_recurrent, rnn->gru2_state, rnn->gru1_state, arch);\n    compute_generic_gru(&model->gru3_input, &model->gru3_recurrent, rnn->gru3_state, rnn->gru2_state, arch);\n    compute_generic_dense(&model->dense_out, gains, rnn->gru3_state, ACTIVATION_SIGMOID, arch);\n    compute_generic_dense(&model->vad_dense, vad, rnn->gru3_state, ACTIVATION_SIGMOID, arch);\n  }")

# Gain smoothing on the retrained path matches current upstream
# (energy-compensated lastg); stock path keeps v0.2 lastg = g.
apply_replacement("${SOURCE_DIR}/src/denoise.c"
    "      g[i] = MAX16(g[i], st->gain_floor); /* LiveTrack RNNoise attenuation limit */\n      st->lastg[i] = g[i];"
    "      g[i] = MAX16(g[i], st->gain_floor); /* LiveTrack RNNoise attenuation limit */\n      if (st->model.dense_out.nb_inputs == CONV2_OUT_SIZE + GRU1_OUT_SIZE + GRU2_OUT_SIZE + GRU3_OUT_SIZE)\n        st->lastg[i] = MIN16(1.f, g[i]*(st->delayed_Ex[i]+1e-3f)/(Ex[i]+1e-3f)); /* retrained model: upstream energy-compensated smoothing */\n      else\n        st->lastg[i] = g[i];")

apply_replacement("${SOURCE_DIR}/src/denoise.c"
    "  model->blob = NULL;\n  model->const_blob = ptr;\n  model->blob_len = len;\n  return model;"
    "  model->blob = NULL;\n  model->const_blob = ptr;\n  model->blob_len = len;\n  model->file = NULL; /* LiveTrack RNNoise: stock leaves this uninitialised; rnnoise_model_free would fclose garbage */\n  return model;")

# Propagate model and stream initialization failures through RNNoise's
# existing null-state contract. The processor decides what is audible.
apply_replacement("${SOURCE_DIR}/src/denoise.c"
    "  model = malloc(sizeof(*model));\n  model->blob = NULL;"
    "  model = malloc(sizeof(*model));\n  if (model == NULL) return NULL;\n  model->blob = NULL;")

apply_replacement("${SOURCE_DIR}/src/denoise.c"
    "  st = malloc(rnnoise_get_size());\n  ret = rnnoise_init(st, model);"
    "  st = malloc(rnnoise_get_size());\n  if (st == NULL) return NULL;\n  ret = rnnoise_init(st, model);")

apply_replacement("${SOURCE_DIR}/src/parse_lpcnet_weights.c"
    "  *list = calloc(capacity*sizeof(WeightArray), 1);"
    "  *list = calloc(capacity*sizeof(WeightArray), 1);\n  if (*list == NULL) return -1;")

apply_replacement("${SOURCE_DIR}/src/parse_lpcnet_weights.c"
    "        *list = realloc(*list, capacity*sizeof(WeightArray));"
    "        WeightArray *grown = realloc(*list, capacity*sizeof(WeightArray));\n        if (grown == NULL) {\n          free(*list);\n          *list = NULL;\n          return -1;\n        }\n        *list = grown;")

message(STATUS "LiveTrack RNNoise: RNNoise gain-floor + retrained-model patches applied")
