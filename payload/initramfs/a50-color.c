/* a50-color: DECON solid-colour window test (no DMA, no framebuffer memory). Uses the Samsung S3CFB_WIN_CONFIG ioctl on /dev/fb0.
 * Usage: a50-color [RRGGBB hex, default 00ff00]. Run `a50-fb 2 u` (unblank) first and wait ~10 s.
 * Struct layout derived from dpu20 source (decon.h), checked by _Static_assert below. Does not touch storage. */
typedef unsigned long u64; typedef long s64; typedef unsigned int u32;
static s64 sc(s64 n, s64 a, s64 b, s64 c)
{
    register s64 x8 __asm__("x8") = n; register s64 x0 __asm__("x0") = a;
    register s64 x1 __asm__("x1") = b; register s64 x2 __asm__("x2") = c;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
    return x0;
}
static void put(const char *s) { u64 n = 0; while (s[n]) n++; sc(64, 2, (s64)s, (s64)n); }
static void rep(const char *tag, s64 r)
{
    char b[48]; int n = 0; while (tag[n]) { b[n] = tag[n]; n++; }
    b[n++] = '='; u64 v = (u64)(r < 0 ? -r : r); if (r < 0) b[n++] = '-';
    char t[24]; int k = 0; do { t[k++] = '0' + v % 10; v /= 10; } while (v);
    while (k) b[n++] = t[--k];
    b[n++] = '\n'; sc(64, 2, (s64)b, n);
}
struct frame { int x, y; u32 w, h, f_w, f_h; };
struct rect { int x, y; u32 w, h; };
struct win {
    u32 state;
    union {
        u32 color;
        struct {
            int fd_idma[3], acq_fence, rel_fence, plane_alpha;
            u32 blending, idma_type, format;
            struct { u64 addr[3]; u32 rot, eq, comp, hdr, minl, maxl; } dpp;
            struct rect block, transp, opaque;
            struct frame src;
        };
    };
    struct frame dst;
    unsigned char protection, compression;
};
struct wdata { int retire_fence, fd_odma; struct win config[5]; int remained; u32 rsv[7]; };
_Static_assert(sizeof(struct win) == 200, "win size");
_Static_assert(sizeof(struct wdata) == 1040, "wdata size");
#define S3CFB_WIN_CONFIG (0x40000000u | (1040u << 16) | ('F' << 8) | 209u)
static struct wdata d;
int main(int argc, char **argv)
{
    u32 col = 0x0000ff00;
    if (argc > 1) { col = 0; for (const char *p = argv[1]; *p; p++) { u32 c = *p; col <<= 4; col |= c <= '9' ? c - '0' : (c | 32) - 'a' + 10; } }
    int fd = (int)sc(56, -100, (s64)"/dev/fb0", 2);
    if (fd < 0) { put("a50-color: cannot open /dev/fb0\n"); return 1; }
    d.retire_fence = -1; d.fd_odma = -1;
    d.config[0].state = 1;            /* DECON_WIN_STATE_COLOR */
    d.config[0].color = col;
    d.config[0].dst.x = 0; d.config[0].dst.y = 0; d.config[0].dst.w = 1080; d.config[0].dst.h = 2340;
    d.config[0].dst.f_w = 1080; d.config[0].dst.f_h = 2340;
    rep("win_config", sc(29, fd, S3CFB_WIN_CONFIG, (s64)&d));
    rep("retire_fence", d.retire_fence);
    s64 ts[2] = {2, 0}; sc(101, (s64)ts, 0, 0);   /* nanosleep 2 s */
    return 0;
}
__asm__(".global _start\n_start:\n ldr x0,[sp]\n add x1,sp,#8\n mov x2,sp\n and x2,x2,#-16\n mov sp,x2\n bl main\n mov x8,#93\n svc 0\n");
