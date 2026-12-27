/* Override the existing RNNoise linear layer hook only. Activations and
 * integer matrices retain their baseline rounding and accumulation. */
#define OVERRIDE_COMPUTE_LINEAR
#include "livetrack_dispatch.h"

void livetrack_linear(const LinearLayer *layer, float *out, const float *in, int use_avx)
{
    if (use_avx && layer->float_weights != NULL && layer->nb_outputs % 32 == 0
        && (layer->diag == NULL || layer->nb_outputs == 3 * layer->nb_inputs))
        livetrack_float_rows_avx(layer, out, in);
    else
        compute_linear_c(layer, out, in);
}

#define compute_linear livetrack_linear
#include "nnet.c"
