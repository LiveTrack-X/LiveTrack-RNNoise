/* Keep the probe in a baseline translation unit. The pinned RNNoise stores the
 * result in each DenoiseState and passes it down to the linear layers. */
#include "cpu_support.h"
#include "livetrack_dispatch.h"
#if defined(_MSC_VER)
#include <intrin.h>
#endif

int livetrack_has_avx(void)
{
#if defined(_MSC_VER)
    int r[4];
    __cpuid(r, 0);
    if (r[0] < 1) return 0;
    __cpuidex(r, 1, 0);
    /* AVX, OSXSAVE and OS support for both XMM and YMM state. */
    return (r[2] & 0x18000000) == 0x18000000 && (_xgetbv(0) & 6) == 6;
#else
    return __builtin_cpu_supports("avx") != 0;
#endif
}

#define rnn_select_arch livetrack_has_avx
#include "denoise.c"
