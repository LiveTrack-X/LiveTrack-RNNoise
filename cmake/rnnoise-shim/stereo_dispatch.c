// SPDX-License-Identifier: GPL-3.0-or-later AND BSD-2-Clause
// Copyright (C) 2026 LiveTrack
// Stereo adaptation of RNNoise v0.2 denoise.c, rnn.c and nnet.c.
/* Copyright (c) 2024 Jean-Marc Valin
 * Copyright (c) 2018 Gregor Richards
 * Copyright (c) 2017 Mozilla
 * Copyright (c) 2018 Mozilla
 * Copyright (c) 2008-2011 Octasic Inc.
 * Copyright (c) 2012-2017 Jean-Marc Valin */
/*
   Redistribution and use in source and binary forms, with or without
   modification, are permitted provided that the following conditions
   are met:

   - Redistributions of source code must retain the above copyright
   notice, this list of conditions and the following disclaimer.

   - Redistributions in binary form must reproduce the above copyright
   notice, this list of conditions and the following disclaimer in the
   documentation and/or other materials provided with the distribution.

   THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
   ``AS IS'' AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
   LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
   A PARTICULAR PURPOSE ARE DISCLAIMED.  IN NO EVENT SHALL THE FOUNDATION OR
   CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
   EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
   PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
   PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
   LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
   NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
   SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#if defined(LIVETRACK_AVX_DISPATCH)
/* The v0.2 analysis and synthesis paths both use the same forward plan.
 * This hook is local to denoise.c. Leave the generic FFT available for
 * the reference test, other plans and non-x64 builds. */
#include "fft960.h"
#undef rnn_fft
#define rnn_fft(plan, in, out, arch) ((void)(arch), livetrack_fft960(plan, in, out))
#endif

/* Compile in one translation unit to reuse RNNoise's private frame functions
 * and state layout. The stock single-channel entry point stays available. */
#include "denoise_dispatch.c"
#include <stdlib.h>

#if defined(LIVETRACK_AVX_DISPATCH)
#undef rnn_fft
#if WINDOW_SIZE != 960
#error Review the FFT plan for this RNNoise revision.
#endif
#if CONV1_IN_SIZE + CONV1_STATE_SIZE > CONV2_IN_SIZE + CONV2_STATE_SIZE || CONV1_OUT_SIZE != CONV2_IN_SIZE
#error Review the V1 stereo convolution buffer sizes for this RNNoise revision.
#endif
#if GRU1_OUT_SIZE != GRU2_OUT_SIZE || GRU2_OUT_SIZE != GRU3_OUT_SIZE || GRU1_OUT_SIZE != CONV2_OUT_SIZE
#error Review the V1 stereo history layout for this RNNoise revision.
#endif
enum { width = GRU1_OUT_SIZE, joined = CONV2_OUT_SIZE + GRU1_OUT_SIZE + GRU2_OUT_SIZE + GRU3_OUT_SIZE };

static int compatible(const LinearLayer *a, const LinearLayer *b, int rows, int columns)
{
    return a->nb_inputs == columns && a->nb_outputs == rows && (rows % 32) == 0
        && b->nb_inputs == columns && b->nb_outputs == rows && a->float_weights
        && a->float_weights == b->float_weights && a->weights_idx == b->weights_idx
        && a->bias == b->bias && a->diag == b->diag
        && (!a->diag || (rows == 3 * columns && columns % 8 == 0));
}

static int same_v1_model(const RNNoise *a, const RNNoise *b)
{
    return compatible(&a->dense_out, &b->dense_out, NB_BANDS, joined)
        && compatible(&a->conv1, &b->conv1, CONV1_OUT_SIZE, CONV1_IN_SIZE + CONV1_STATE_SIZE)
        && compatible(&a->conv2, &b->conv2, CONV2_OUT_SIZE, CONV2_IN_SIZE + CONV2_STATE_SIZE)
        && compatible(&a->gru1_input, &b->gru1_input, 3 * width, width)
        && compatible(&a->gru1_recurrent, &b->gru1_recurrent, 3 * width, width)
        && compatible(&a->gru2_input, &b->gru2_input, 3 * width, width)
        && compatible(&a->gru2_recurrent, &b->gru2_recurrent, 3 * width, width)
        && compatible(&a->gru3_input, &b->gru3_input, 3 * width, width)
        && compatible(&a->gru3_recurrent, &b->gru3_recurrent, 3 * width, width);
}

typedef struct
{
    kiss_fft_cpx spectrum[FREQ_SIZE], pitch[FREQ_SIZE];
    float energy[NB_BANDS], pitch_energy[NB_BANDS], correlation[NB_BANDS];
    float gain[NB_BANDS], features[NB_FEATURES], vad;
} FrameAnalysis;

/* Bound callback stack use. These arrays hold only temporary values, never
 * signal history. Each stream owns a separate workspace allocated by prepare. */
struct LiveTrackPair
{
    DenoiseState *left, *right;
    FrameAnalysis frames[2];
    float hidden[2][CONV1_OUT_SIZE], features[2][joined];
    float gates[2][3 * width], feedback[2][3 * width];
};

static int analyse_channel(DenoiseState *st, FrameAnalysis *frame, const float *input)
{
    static const float a[2] = { -1.99599f, 0.996f };
    static const float b[2] = { -2, 1 };
    float x[FRAME_SIZE];
    rnn_biquad(x, st->mem_hp_x, input, b, a, FRAME_SIZE);
    frame->vad = 0;
    return !rnn_compute_frame_features(st, frame->spectrum, frame->pitch, frame->energy,
                                      frame->pitch_energy, frame->correlation, frame->features, x);
}

/* Mirror the V1 gain floor and delayed-frame synthesis. Silence still moves
 * the spectrum history so either channel can restart independently. */
static void render_channel(DenoiseState *st, FrameAnalysis *frame, float *output, int active)
{
    if (active)
    {
        float gains[FREQ_SIZE] = { 1 };
        rnn_pitch_filter(st->delayed_X, st->delayed_P, st->delayed_Ex, st->delayed_Ep,
                         st->delayed_Exp, frame->gain);
        for (int i = 0; i < NB_BANDS; ++i)
        {
            const float smooth = MAX16(frame->gain[i], .6f * st->lastg[i]);
            frame->gain[i] = MAX16(smooth, st->gain_floor);
            st->lastg[i] = MIN16(1.f, frame->gain[i] * (st->delayed_Ex[i] + .001f) / (frame->energy[i] + .001f));
        }
        interp_band_gain(gains, frame->gain);
        for (int i = 0; i < FREQ_SIZE; ++i)
        {
            st->delayed_X[i].r *= gains[i];
            st->delayed_X[i].i *= gains[i];
        }
    }
    frame_synthesis(st, output, st->delayed_X);
    RNN_COPY(st->delayed_X, frame->spectrum, FREQ_SIZE);
    RNN_COPY(st->delayed_P, frame->pitch, FREQ_SIZE);
    RNN_COPY(st->delayed_Ex, frame->energy, NB_BANDS);
    RNN_COPY(st->delayed_Ep, frame->pitch_energy, NB_BANDS);
    RNN_COPY(st->delayed_Exp, frame->correlation, NB_BANDS);
}

static void finish_gru(float *state, float *gates, const float *feedback)
{
    float *reset = gates + width;
    float *candidate = gates + 2 * width;
    for (int i = 0; i < 2 * width; ++i) gates[i] += feedback[i];
    compute_activation_c(gates, gates, 2 * width, ACTIVATION_SIGMOID);
    for (int i = 0; i < width; ++i) candidate[i] += feedback[2 * width + i] * reset[i];
    compute_activation_c(candidate, candidate, width, ACTIVATION_TANH);
    for (int i = 0; i < width; ++i)
        state[i] = gates[i] * state[i] + (1 - gates[i]) * candidate[i];
}

static void gru_pair(LiveTrackPair *work, const LinearLayer *input, const LinearLayer *recurrent,
                     float *state_l, float *state_r, const float *left, const float *right)
{
    float (*gates)[3 * width] = work->gates;
    float (*feedback)[3 * width] = work->feedback;
    livetrack_pair_rows_avx(input, gates[0], gates[1], left, right);
    livetrack_pair_rows_avx(recurrent, feedback[0], feedback[1], state_l, state_r);
    finish_gru(state_l, gates[0], feedback[0]);
    finish_gru(state_r, gates[1], feedback[1]);
}

static void conv_pair(const LinearLayer *layer, float *out_l, float *out_r,
                      float *mem_l, float *mem_r, const float *left, const float *right, int size)
{
    float input[2][CONV2_IN_SIZE + CONV2_STATE_SIZE];
    const int keep = layer->nb_inputs - size;
    RNN_COPY(input[0], mem_l, keep);
    RNN_COPY(input[1], mem_r, keep);
    RNN_COPY(input[0] + keep, left, size);
    RNN_COPY(input[1] + keep, right, size);
    livetrack_pair_rows_avx(layer, out_l, out_r, input[0], input[1]);
    compute_activation_c(out_l, out_l, layer->nb_outputs, ACTIVATION_TANH);
    compute_activation_c(out_r, out_r, layer->nb_outputs, ACTIVATION_TANH);
    RNN_COPY(mem_l, input[0] + size, keep);
    RNN_COPY(mem_r, input[1] + size, keep);
}

static void append_history(float *features, const RNNState *history)
{
    RNN_COPY(features + width, history->gru1_state, width);
    RNN_COPY(features + 2 * width, history->gru2_state, width);
    RNN_COPY(features + 3 * width, history->gru3_state, width);
}

static void infer_pair(LiveTrackPair *work, FrameAnalysis *a, FrameAnalysis *b)
{
    DenoiseState *left = work->left;
    DenoiseState *right = work->right;
    float (*hidden)[CONV1_OUT_SIZE] = work->hidden;
    float (*features)[joined] = work->features;
    const RNNoise *model = &left->model;
    RNNState *l = &left->rnn;
    RNNState *r = &right->rnn;
    conv_pair(&model->conv1, hidden[0], hidden[1], l->conv1_state, r->conv1_state,
              a->features, b->features, CONV1_IN_SIZE);
    conv_pair(&model->conv2, features[0], features[1], l->conv2_state, r->conv2_state,
              hidden[0], hidden[1], CONV2_IN_SIZE);
    gru_pair(work, &model->gru1_input, &model->gru1_recurrent, l->gru1_state, r->gru1_state, features[0], features[1]);
    gru_pair(work, &model->gru2_input, &model->gru2_recurrent, l->gru2_state, r->gru2_state, l->gru1_state, r->gru1_state);
    gru_pair(work, &model->gru3_input, &model->gru3_recurrent, l->gru3_state, r->gru3_state, l->gru2_state, r->gru2_state);
    append_history(features[0], l);
    append_history(features[1], r);
    livetrack_pair_rows_avx(&model->dense_out, a->gain, b->gain, features[0], features[1]);
    compute_activation_c(a->gain, a->gain, NB_BANDS, ACTIVATION_SIGMOID);
    compute_activation_c(b->gain, b->gain, NB_BANDS, ACTIVATION_SIGMOID);
    compute_generic_dense(&left->model.vad_dense, &a->vad, features[0], ACTIVATION_SIGMOID, left->arch);
    compute_generic_dense(&right->model.vad_dense, &b->vad, features[1], ACTIVATION_SIGMOID, right->arch);
}
#endif

LiveTrackPair *livetrack_create_pair(DenoiseState *left, DenoiseState *right)
{
#if defined(LIVETRACK_AVX_DISPATCH)
    /* States keep their model on a stream switch. Analyse compatibility once,
     * not at the start of each 10 ms frame. */
    if (left && right && left != right && left->arch && right->arch
        && same_v1_model(&left->model, &right->model))
    {
        LiveTrackPair *work = (LiveTrackPair *)malloc(sizeof(*work));
        if (work)
        {
            memset(work, 0, sizeof(*work));
            work->left = left;
            work->right = right;
        }
        return work;
    }
#else
    (void)left;
    (void)right;
#endif
    return NULL;
}

void livetrack_destroy_pair(LiveTrackPair *work)
{
    free(work);
}

float livetrack_process_pair(LiveTrackPair *work, DenoiseState *left, DenoiseState *right,
                             float *out_l, float *out_r, const float *in_l, const float *in_r)
{
#if defined(LIVETRACK_AVX_DISPATCH)
    if (work && work->left == left && work->right == right)
    {
        FrameAnalysis *a = &work->frames[0], *b = &work->frames[1];
        const int active_l = analyse_channel(left, a, in_l);
        const int active_r = analyse_channel(right, b, in_r);
        if (active_l && active_r)
            infer_pair(work, a, b);
        else if (active_l)
            compute_rnn(&left->model, &left->rnn, a->gain, &a->vad, a->features, left->arch);
        else if (active_r)
            compute_rnn(&right->model, &right->rnn, b->gain, &b->vad, b->features, right->arch);
        render_channel(left, a, out_l, active_l);
        render_channel(right, b, out_r, active_r);
        return MAX16(a->vad, b->vad);
    }
#else
    (void)work;
#endif
    const float a = rnnoise_process_frame(left, out_l, in_l);
    const float b = rnnoise_process_frame(right, out_r, in_r);
    return MAX16(a, b);
}

#if defined(LIVETRACK_AVX_DISPATCH)
#include "packed.h"
#endif

int livetrack_prepare_embedded(const DenoiseState *state)
{
#if defined(LIVETRACK_AVX_DISPATCH)
    if (state && state->arch)
    {
        const RNNoise *m = &state->model;
        const LinearLayer *layers[LT_MATRIX_COUNT] = {
            &m->gru1_input, &m->gru1_recurrent, &m->gru2_input, &m->gru2_recurrent,
            &m->gru3_input, &m->gru3_recurrent
        };
        const int packed = livetrack_prepare_packed(layers);
        const int dense = livetrack_prepare_convolutions(&m->conv1, &m->conv2);
        return packed && dense;
    }
#else
    (void)state;
#endif
    return 0;
}
