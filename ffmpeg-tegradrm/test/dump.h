/* Canonical dump of one submission, shared by both fake devices. */
static FILE *df;
static unsigned long long fnv(const unsigned char *p, size_t n) {
    unsigned long long h = 1469598103934665603ULL;
    while (n--) h = (h ^ *p++) * 1099511628211ULL;
    return h;
}
struct rel { unsigned word, off, shift; int target; unsigned char *mem; unsigned size; };
static void dump(unsigned cls, const unsigned *w, unsigned total, struct rel *r, unsigned nr) {
    int ids[64]; unsigned nid = 0, i, j, k, q;
    if (!df) { const char *p = getenv("DUMP"); if (!p) return; df = fopen(p, "w"); }
    fprintf(df, "S class=%x\n", cls);
    for (i = 0; i < total; i += 1 + (w[i] & 0xffff)) {
        unsigned op = w[i] >> 28, off = (w[i] >> 16) & 0xfff;
        if (op == 1 && off == 0x10 && (w[i] & 0xffff) == 2) {
            unsigned m = w[i + 1] * 4;
            for (k = 0; k < nr && r[k].word != i + 2; k++);
            if (k == nr) { fprintf(df, " %x = %x\n", m, w[i + 2]); continue; }
            for (q = 0; q < nid && ids[q] != r[k].target; q++);
            if (q == nid) ids[nid++] = r[k].target;
            fprintf(df, " %x -> buf%u +%x >>%u", m, q, r[k].off, r[k].shift);
            /* hash what the engine reads: up to the next pointer into the same buffer */
            if ((cls == 0xf0 && (m == 0x404 || m == 0x408 || m == 0x410 || m == 0x580 || m == 0x584)) ||
                (cls == 0x5d && m == 0x708)) {
                unsigned end = r[k].off + 0x20000;
                for (j = 0; j < nr; j++)
                    if (r[j].target == r[k].target && r[j].off > r[k].off && r[j].off < end) end = r[j].off;
                if (end > r[k].size) end = r[k].size;
                if (cls == 0x5d && end > r[k].off + 1552) end = r[k].off + 1552;
                fprintf(df, " len=%x data=%016llx", end - r[k].off, fnv(r[k].mem + r[k].off, end - r[k].off));
            }
            fputc('\n', df);
        } else {
            /* syncpoint increment: the id differs between devices */
            for (j = 0; j <= (w[i] & 0xffff) && i + j < total; j++)
                fprintf(df, " raw %x\n", j ? w[i + j] & ~0xffu : w[i + j]);
        }
    }
    fflush(df);
}
