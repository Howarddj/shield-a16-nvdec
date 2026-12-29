# shield-a16-nvdec

Hardware video decode work for LineageOS 23.2 (Android 16) on the Shield TV Pro 2019 (mdarcy).
Progress is tracked in the master repo: https://github.com/Howarddj/Shield-mdarcy-a16

## patches/
Two upstream Linux fixes (original authors kept) that put the Tegra210 NVDEC power domain under NVJPG.
Apply in order to `LineageOS/android_kernel_nvidia_kernel`, branch `lineage-23.2_6.12`:

    git am patches/*.patch

Status: applied cleanly on top of 23386fc; `pmc.o` and `tegra210-p2371-2180.dtb` compiled. Not run on hardware.

## FFmpeg decoder port
See [ffmpeg-tegradrm/](ffmpeg-tegradrm/).
