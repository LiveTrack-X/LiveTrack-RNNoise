# Third-party notices

## RNNoise

LiveTrack RNNoise uses [RNNoise](https://github.com/xiph/rnnoise) v0.2 by Mozilla /
Xiph.Org and contributors, fetched at build time from the upstream release
tarball. RNNoise is licensed under the BSD 3-Clause License:

> Copyright (c) 2018 Gregor Richards
> Copyright (c) 2017 Mozilla
>
> Redistribution and use in source and binary forms, with or without
> modification, are permitted provided that the following conditions are
> met:
>
> - Redistributions of source code must retain the above copyright notice,
>   this list of conditions and the following disclaimer.
> - Redistributions in binary form must reproduce the above copyright
>   notice, this list of conditions and the following disclaimer in the
>   documentation and/or other materials provided with the distribution.
> - Neither the name of the copyright holder nor the names of its
>   contributors may be used to endorse or promote products derived from
>   this software without specific prior written permission.
>
> THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS
> IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
> THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
> PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR
> CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
> EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
> PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
> PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
> LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
> NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
> SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

The full license text also ships in the RNNoise tarball (`COPYING`).

**Modification:** LiveTrack RNNoise applies a small patch to the fetched
RNNoise sources at build time (`cmake/RnnoiseGainFloorPatch.cmake`):
a per-state band-gain floor (`gain_floor`) plus a
`rnnoise_set_gain_floor()` setter, used for the Attenuation Limit
parameter; and retrained-model support — the shipped LiveTrack model
was trained with the current upstream training architecture, whose
`dense_out`/`vad_dense` layers take the concatenation
[conv2, gru1, gru2, gru3] (1536 inputs), so the patch adds a
1536-wide init/concat path for the retrained blob (including the
current upstream energy-compensated gain smoothing on that path)
while the stock v0.2 arrays keep a separate 384-wide init and stock
behaviour. The BSD 3-Clause license above permits these modifications
and redistribution; the copyright notices are retained, and neither
the name of the copyright holder nor contributors is used to endorse
this project. With the Attenuation Limit at MAX the floor is 0, and
the Original model behaves as stock RNNoise v0.2.

The local wrapper in `cmake/rnnoise-shim/denoise_dispatch.c` carries the
current stream's signal history across a model change and resets learned
layer state. It uses the internal layout pinned to RNNoise v0.2. The
optional x64 AVX path also provides locally optimized float linear layers.

### Stereo processing

The stereo implementation in `cmake/rnnoise-shim/stereo_dispatch.c`
adapts frame processing, inference and recurrent updates from RNNoise
v0.2 files `denoise.c`, `rnn.c` and `nnet.c`. Their source notices follow.

```text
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
```

### Pitch analysis

The optimized x64 build generates a local copy of RNNoise v0.2
`pitch.c` with a different call for coarse pitch correlation. The
upstream source file includes the following notice.

```text
/* Copyright (c) 2007-2008 CSIRO
   Copyright (c) 2007-2009 Xiph.Org Foundation
   Written by Jean-Marc Valin */
/**
   @file pitch.c
   @brief Pitch analysis
 */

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
   A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER
   OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
   EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
   PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR
   PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF
   LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
   NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
   SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/
```

### Frequency transform

The x64 SSE2 transform in `cmake/rnnoise-shim/fft960.c` adapts the
960-point KISS-FFT butterflies from RNNoise v0.2 `src/kiss_fft.c`.

```
/*Copyright (c) 2003-2004, Mark Borgerding
  Lots of modifications by Jean-Marc Valin
  Copyright (c) 2005-2007, Xiph.Org Foundation
  Copyright (c) 2008,      Xiph.Org Foundation, CSIRO

  All rights reserved.

  Redistribution and use in source and binary forms, with or without
   modification, are permitted provided that the following conditions are met:

    * Redistributions of source code must retain the above copyright notice,
       this list of conditions and the following disclaimer.
    * Redistributions in binary form must reproduce the above copyright notice,
       this list of conditions and the following disclaimer in the
       documentation and/or other materials provided with the distribution.

  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
  ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
  LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
  CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
  SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
  CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
  ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
  POSSIBILITY OF SUCH DAMAGE.*/
```

## JUCE

LiveTrack RNNoise is built with [JUCE](https://juce.com) 7.0.12, fetched at build
time. JUCE is dual-licensed under the GPLv3 and a commercial license; this
project uses it under the GPLv3, consistent with LiveTrack RNNoise's own GPL-3.0
license. JUCE 7 is pinned deliberately: JUCE 8 removed VST2 support (see
the README "VST2" section).

## VST

VST is a trademark of Steinberg Media Technologies GmbH. The VST3 SDK
headers used at build time are the copies bundled with JUCE. The VST2
interface headers are not Steinberg's: they are the vendored
[FST](thirdparty/FST) headers (Free Studio Technology, GPL-3.0,
reverse-engineered without reference to the official VST SDK), used the
same way as in werman/noise-suppression-for-voice. See
`thirdparty/FST/LICENSE`.

## werman/noise-suppression-for-voice

The VAD Threshold, VAD Grace Period, Retroactive VAD Grace Period and
Mix controls, along with the gate and queue design, draw on
[werman/noise-suppression-for-voice](https://github.com/werman/noise-suppression-for-voice)
(GPL-3.0). LiveTrack RNNoise implements these independently, without
copying code. LiveTrack V1 defaults to a 60% voice threshold and adds
an adjustable closed level, a separate gate switch and sample-rate
conversion. See the [parameter reference](README.md#parameters) and
the [comparison with werman v1.22](docs/WERMAN_COMPARISON.ko.md).
