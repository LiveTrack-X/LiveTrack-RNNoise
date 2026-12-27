// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 LiveTrack
#pragma once

#include <rnnoise.h>

#ifdef __cplusplus
extern "C" {
#endif

// The two prepared states must be distinct and belong to the same audio stream.
void livetrack_continue_stream (DenoiseState* next, const DenoiseState* current);

#ifdef __cplusplus
}
#endif
