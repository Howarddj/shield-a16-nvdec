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
