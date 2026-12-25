/* Shim for the RNNoise 0.2 release tarball, which omits os_support.h
 * even though src/vec.h (scalar path) and src/vec_neon.h (ARM NEON
 * path) include it. The x86 SSE2/AVX path never includes it, which is
 * why Windows/Linux x86_64 built fine while macOS arm64 failed.
 * Only OPUS_CLEAR is used by those headers. */
#ifndef LIVETRACK_RNNOISE_OS_SUPPORT_SHIM_H
#define LIVETRACK_RNNOISE_OS_SUPPORT_SHIM_H

#include <string.h>

#ifndef OPUS_CLEAR
#define OPUS_CLEAR(dst, n) (memset((dst), 0, (n) * sizeof(*(dst))))
#endif

#endif
