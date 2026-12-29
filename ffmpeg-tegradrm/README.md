# FFmpeg nvtegra on TegraDRM
Patch against [averne/FFmpeg](https://github.com/averne/FFmpeg) branch `nvtegra`, commit `caeec83`.
Licence: GPL-2.0-or-later, as the code it changes.

    git am 0001-*.patch
    ./configure --cross-prefix=aarch64-linux-gnu- --arch=aarch64 --target-os=linux --enable-cross-compile \
      --enable-gpl --enable-nvtegra
    ffmpeg -hwaccel nvtegra -hwaccel_output_format nvtegra -i in.mkv -f null -

## Status
Never run on Tegra hardware. Tested on x86 (with AddressSanitizer) against `test/mock.c`, a fake
TegraDRM node that checks submissions and executes nothing, so no picture output has been verified.
HEVC 8-bit 1080p, HEVC 10-bit 4K, H.264 720p and frame download passed. ARM64 cross-build succeeds.

    gcc -shared -fPIC -O1 test/mock.c -o mock.so -ldl
    ASAN_OPTIONS=verify_asan_link_order=0 LD_PRELOAD=./mock.so ffmpeg ...   # x86 build with --toolchain=gcc-asan

## Known limits
- No decoder clock control in the TegraDRM uAPI: 4K may be too slow.
- Buffers may need contiguous (CMA) memory if NVDEC has no IOMMU; not checked.
- Frame download copies through write-combined buffers, so it will be slow.
- No Android build or Codec2 component yet.

## Cross-check against the original (2026-12-29)
`test/mockhost.c` records what unpatched averne code sends over nvmap/nvhost, `test/mock.c` what the
port sends over TegraDRM; both write a canonical dump when `DUMP=file` is set (`test/dump.h`).
Methods, buffer offsets and hashed input structures matched for HEVC (720p scaling lists/slices,
1080p, 1080p and 4K 10-bit), H.264 (720p progressive and interlaced) and 8-bit/10-bit download
(run with `-threads 1`; compare as sorted submissions, as thread order and `-frames:v` overrun vary).
This shows the port behaves like the original, not that either works on the upstream kernel.

    gcc -shared -fPIC -O1 -I<ffmpeg>/libavutil test/mockhost.c -o mockhost.so -ldl
