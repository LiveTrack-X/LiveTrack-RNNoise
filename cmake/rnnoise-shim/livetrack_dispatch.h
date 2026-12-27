#ifndef LIVETRACK_DISPATCH_H
#define LIVETRACK_DISPATCH_H

#include "nnet.h"

/* Selected once when rnnoise_init constructs a state, outside processBlock. */
int livetrack_has_avx(void);
void livetrack_linear(const LinearLayer *layer, float *out, const float *in, int use_avx);
void livetrack_float_rows_avx(const LinearLayer *layer, float *out, const float *in);

/* Requires shared float weights and a multiple of 32 rows. */
void livetrack_pair_rows_avx(const LinearLayer *layer, float *out_l, float *out_r,
                             const float *left, const float *right);

#endif
