/* Fake nvmap/nvhost for the original averne code: records, executes nothing. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include "nvhost_ioctl.h"
#include "nvmap_ioctl.h"
#include "dump.h"

static int nvmap_fd = -1, ctrl_fd = -1;
static unsigned chan_class[1024], sizes[4096], fence;

int open(const char *path, int flags, ...) {
    static int (*real)(const char *, int, ...);
    va_list ap; va_start(ap, flags); int mode = va_arg(ap, int); va_end(ap);
    if (!real) real = dlsym(RTLD_NEXT, "open");
    if (!strcmp(path, "/dev/nvmap")) return nvmap_fd = memfd_create("nvmap", 0);
    if (!strcmp(path, "/dev/nvhost-ctrl")) return ctrl_fd = memfd_create("ctrl", 0);
    if (!strncmp(path, "/dev/nvhost-", 12)) {
        int fd = memfd_create("chan", 0);
        chan_class[fd] = strstr(path, "nvdec") ? 0xf0 : strstr(path, "vic") ? 0x5d : 0xc0;
        return fd;
    }
    return real(path, flags, mode);
}
int open64(const char *p, int f, ...) { va_list ap; va_start(ap, f); int m = va_arg(ap, int); va_end(ap); return open(p, f, m); }

static unsigned char *view(int h) {
    static unsigned char *v[4096];
    if (!v[h]) v[h] = mmap(NULL, sizes[h], PROT_READ, MAP_SHARED, h, 0);
    return v[h];
}

static void submit(int fd, struct nvhost_submit_args *a) {
    struct nvhost_cmdbuf *cb = (void *)(uintptr_t)a->cmdbufs;
    struct nvhost_reloc *rl = (void *)(uintptr_t)a->relocs;
    struct nvhost_reloc_shift *sh = (void *)(uintptr_t)a->reloc_shifts;
    static unsigned words[65536]; static struct rel r[256];
    unsigned total = 0, i, j;
    for (i = 0; i < a->num_cmdbufs; i++) {
        for (j = 0; j < a->num_relocs; j++)
            if (rl[j].cmdbuf_mem == cb[i].mem && rl[j].cmdbuf_offset >= cb[i].offset &&
                rl[j].cmdbuf_offset < cb[i].offset + 4 * cb[i].words) {
                int h = rl[j].target;
                r[j] = (struct rel){ total + (rl[j].cmdbuf_offset - cb[i].offset) / 4, rl[j].target_offset, sh[j].shift, h, view(h), sizes[h] };
            }
        memcpy(words + total, view(cb[i].mem) + cb[i].offset, 4 * cb[i].words);
        total += cb[i].words;
    }
    dump(chan_class[fd], words, total, r, a->num_relocs);
    a->fence = ++fence;
}

int ioctl(int fd, unsigned long req, ...) {
    static int (*real)(int, unsigned long, void *);
    va_list ap; va_start(ap, req); void *arg = va_arg(ap, void *); va_end(ap);
    if (!real) real = dlsym(RTLD_NEXT, "ioctl");
    if (fd == nvmap_fd) {
        if (req == NVMAP_IOC_CREATE) {
            struct nvmap_create_handle *a = arg; unsigned size = a->size;
            int h = memfd_create("map", 0);
            sizes[h] = size; if (ftruncate(h, size)) return -1;
            a->handle = h; return 0;
        }
        if (req == NVMAP_IOC_FROM_VA) {
            struct nvmap_create_handle_from_va *a = arg;
            int h = memfd_create("va", 0);
            sizes[h] = a->size; if (ftruncate(h, a->size)) return -1;
            a->handle = h; return 0;
        }
        return 0;
    }
    if (fd == ctrl_fd) return 0;
    if (fd >= 0 && fd < 1024 && chan_class[fd]) {
        if (req == NVHOST_IOCTL_CHANNEL_GET_SYNCPOINT) { ((struct nvhost_get_param_arg *)arg)->value = fd; return 0; }
        if (req == NVHOST_IOCTL_CHANNEL_SUBMIT) submit(fd, arg);
        return 0;
    }
    return real(fd, req, arg);
}
