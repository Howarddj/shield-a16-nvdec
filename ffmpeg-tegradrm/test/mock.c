/* Fake TegraDRM render node: checks submissions, executes nothing. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <drm/drm.h>
#include <drm/tegra_drm.h>

#include "dump.h"
#define N 4096
static int drm_fd = -1;
static struct { int live; unsigned long long off, size; } gem[N];
static struct { int live; unsigned handle, ctx; } maps[N];
static unsigned ctx_class[64], nctx, nsp, spval[64];
static unsigned long long top;
static unsigned long submits, classes[256], failures, nmaps, nunmaps, ncreate, nclose;

#define CHECK(c, ...) do { if (!(c)) { failures++; fprintf(stderr, "MOCK FAIL: " __VA_ARGS__); fputc('\n', stderr); errno = EINVAL; return -1; } } while (0)
#include <errno.h>

static void report(void) {
    fprintf(stderr, "MOCK: submits=%lu nvdec=%lu vic=%lu gem=%lu/%lu maps=%lu/%lu failures=%lu\n",
            submits, classes[0xf0], classes[0x5d], ncreate, nclose, nmaps, nunmaps, failures);
}

int open(const char *path, int flags, ...) {
    static int (*real)(const char *, int, ...);
    va_list ap; va_start(ap, flags); int mode = va_arg(ap, int); va_end(ap);
    if (!real) real = dlsym(RTLD_NEXT, "open");
    if (!strcmp(path, "/dev/dri/renderD128")) {
        if (drm_fd < 0) atexit(report);
        return drm_fd = memfd_create("tegra", 0);
    }
    return real(path, flags, mode);
}

static int submit(struct drm_tegra_channel_submit *s) {
    struct drm_tegra_submit_buf *bufs = (void *)(uintptr_t)s->bufs_ptr;
    struct drm_tegra_submit_cmd *cmds = (void *)(uintptr_t)s->cmds_ptr;
    unsigned *w = (void *)(uintptr_t)s->gather_data_ptr, total = 0, incrs = 0, i, j, end;
    char *seen;

    CHECK(s->context && s->context <= nctx, "bad context");
    CHECK(s->num_cmds && s->gather_data_words, "empty submit");
    for (i = 0; i < s->num_cmds; i++) {
        CHECK(cmds[i].type == DRM_TEGRA_SUBMIT_CMD_GATHER_UPTR && !cmds[i].flags, "bad cmd");
        total += cmds[i].gather_uptr.words;
    }
    CHECK(total == s->gather_data_words, "gather length %u != %u", total, s->gather_data_words);
    seen = calloc(total, 1);
    for (i = 0; i < s->num_bufs; i++) {
        unsigned m = bufs[i].mapping, g = bufs[i].reloc.gather_offset_words;
        CHECK(m < N && maps[m].live && maps[m].ctx == s->context, "reloc %u: bad mapping", i);
        CHECK(gem[maps[m].handle].live, "reloc %u: closed buffer", i);
        CHECK(bufs[i].reloc.target_offset < gem[maps[m].handle].size, "reloc %u: offset past buffer", i);
        CHECK(!(bufs[i].reloc.target_offset & ((1u << bufs[i].reloc.shift) - 1)), "reloc %u: unaligned offset", i);
        CHECK(g < total && w[g] == 0xdeadbeef && !seen[g], "reloc %u: wrong gather word %u", i, g);
        seen[g] = 1;
    }
    for (i = 0; i < total; i = end) {
        unsigned op = w[i] >> 28, off = (w[i] >> 16) & 0xfff, count = w[i] & 0xffff;
        CHECK(op == 1 || op == 2, "opcode %u at word %u", op, i);
        end = i + 1 + count;
        CHECK(end <= total, "truncated opcode");
        if (op == 2 && off == 0) incrs += count;
        for (j = i + 1; j < end; j++)
            CHECK(w[j] != 0xdeadbeef || seen[j], "address word %u has no reloc", j);
    }
    free(seen);
    {
        struct rel r[256]; unsigned k;
        CHECK(s->num_bufs <= 256, "too many relocs");
        for (k = 0; k < s->num_bufs; k++) {
            unsigned h = maps[bufs[k].mapping].handle;
            static unsigned char *view[N];
            if (!view[h]) view[h] = mmap(NULL, gem[h].size, PROT_READ, MAP_SHARED, drm_fd, gem[h].off);
            r[k] = (struct rel){ bufs[k].reloc.gather_offset_words, bufs[k].reloc.target_offset, bufs[k].reloc.shift, h, view[h], gem[h].size };
        }
        dump(ctx_class[s->context], w, total, r, s->num_bufs);
    }
    CHECK(incrs == s->syncpt.increments && incrs, "syncpoint increments %u != %u", incrs, s->syncpt.increments);
    CHECK(s->syncpt.id < nsp, "bad syncpoint");
    s->syncpt.value = spval[s->syncpt.id] += incrs;
    submits++; classes[ctx_class[s->context] & 0xff]++;
    return 0;
}

int ioctl(int fd, unsigned long req, ...) {
    static int (*real)(int, unsigned long, void *);
    va_list ap; va_start(ap, req); void *arg = va_arg(ap, void *); va_end(ap);
    if (!real) real = dlsym(RTLD_NEXT, "ioctl");
    if (fd != drm_fd) return real(fd, req, arg);
    if (req == DRM_IOCTL_VERSION) { struct drm_version *v = arg; strcpy(v->name, "tegra"); return 0; }
    if (req == DRM_IOCTL_TEGRA_CHANNEL_OPEN) { struct drm_tegra_channel_open *a = arg; a->context = ++nctx; ctx_class[nctx] = a->host1x_class; return 0; }
    if (req == DRM_IOCTL_TEGRA_CHANNEL_CLOSE) return 0;
    if (req == DRM_IOCTL_TEGRA_SYNCPOINT_ALLOCATE) { struct drm_tegra_syncpoint_allocate *a = arg; a->id = nsp++; return 0; }
    if (req == DRM_IOCTL_TEGRA_SYNCPOINT_FREE) return 0;
    if (req == DRM_IOCTL_TEGRA_SYNCPOINT_WAIT) return 0;
    if (req == DRM_IOCTL_TEGRA_GEM_CREATE) {
        struct drm_tegra_gem_create *a = arg; static unsigned h;
        CHECK(a->size && h + 1 < N, "gem create");
        a->handle = ++h; gem[h].live = 1; gem[h].off = top; gem[h].size = a->size;
        top += (a->size + 4095) & ~4095ull; ncreate++;
        return ftruncate(drm_fd, top);
    }
    if (req == DRM_IOCTL_TEGRA_GEM_MMAP) { struct drm_tegra_gem_mmap *a = arg; CHECK(gem[a->handle].live, "mmap closed"); a->offset = gem[a->handle].off; return 0; }
    if (req == DRM_IOCTL_GEM_CLOSE) { struct drm_gem_close *a = arg; CHECK(a->handle < N && gem[a->handle].live, "double close"); gem[a->handle].live = 0; nclose++; return 0; }
    if (req == DRM_IOCTL_TEGRA_CHANNEL_MAP) {
        struct drm_tegra_channel_map *a = arg; static unsigned m;
        CHECK(gem[a->handle].live && m + 1 < N, "map");
        a->mapping = ++m; maps[m].live = 1; maps[m].handle = a->handle; maps[m].ctx = a->context; nmaps++; return 0;
    }
    if (req == DRM_IOCTL_TEGRA_CHANNEL_UNMAP) { struct drm_tegra_channel_unmap *a = arg; CHECK(maps[a->mapping].live && maps[a->mapping].ctx == a->context, "bad unmap"); maps[a->mapping].live = 0; nunmaps++; return 0; }
    if (req == DRM_IOCTL_TEGRA_CHANNEL_SUBMIT) return submit(arg);
    CHECK(0, "unknown ioctl %lx", req);
}
int open64(const char *p, int f, ...) { va_list ap; va_start(ap, f); int m = va_arg(ap, int); va_end(ap); return open(p, f, m); }
