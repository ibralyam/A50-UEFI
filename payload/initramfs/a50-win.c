/* a50-win: show a test picture on the panel through a DECON BUFFER window (S3CFB_WIN_CONFIG) fed by an ION dma-buf.
 * v77 experiment. Needs the panel unblanked first:  a50-fb 2 u ; sleep 10.   Holds the picture ~15 s, then switches
 * to a solid colour window (so the ION buffer is never freed while DECON could still read it) and exits.
 * Tries the legacy ION ABI (handle + SHARE) first, then the new ABI (NEW_ALLOC). Prints what worked. No storage access. */
#include "../../stage0/src/font8x16.h"
typedef unsigned long u64; typedef long s64; typedef unsigned int u32;
static s64 sc(s64 n, s64 a, s64 b, s64 c, s64 d, s64 e, s64 f)
{
    register s64 x8 __asm__("x8") = n; register s64 x0 __asm__("x0") = a; register s64 x1 __asm__("x1") = b;
    register s64 x2 __asm__("x2") = c; register s64 x3 __asm__("x3") = d; register s64 x4 __asm__("x4") = e;
    register s64 x5 __asm__("x5") = f;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory");
    return x0;
}
static void put(const char *s) { u64 n = 0; while (s[n]) n++; sc(64, 2, (s64)s, (s64)n, 0, 0, 0); }
static void rep(const char *tag, s64 r)
{
    char b[48]; int n = 0; while (tag[n]) { b[n] = tag[n]; n++; }
    b[n++] = '='; u64 v = (u64)(r < 0 ? -r : r); if (r < 0) b[n++] = '-';
    char t[24]; int k = 0; do { t[k++] = '0' + v % 10; v /= 10; } while (v);
    while (k) b[n++] = t[--k];
    b[n++] = '\n'; sc(64, 2, (s64)b, n, 0, 0, 0);
}
static void sleep_s(s64 s) { s64 ts[2] = {s, 0}; sc(101, (s64)ts, 0, 0, 0, 0, 0); }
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
#define W 1080
#define H 2340
static struct wdata d;
static struct { u32 w[40]; } var;
static u32 pack(u32 r, u32 g, u32 b)
{
    u32 *v = var.w;   /* offsets: red@8 green@11 blue@14, lengths follow offsets */
    return (r >> (8 - v[9]) << v[8]) | (g >> (8 - v[12]) << v[11]) | (b >> (8 - v[15]) << v[14]);
}
struct ion_alloc_old { u64 len, align; u32 heap, flags; int handle; int pad; };
struct ion_fd_old { int handle; int fd; };
struct ion_alloc_new { u64 len; u32 heap, flags, fd, unused; };
static void text(u32 *fb, int x0, int y0, int sc_, const char *s, u32 fg)
{
    for (int i = 0; s[i]; i++) {
        unsigned ch = (unsigned char)s[i];
        const unsigned char *g = (ch >= 0x20 && ch <= 0x7e) ? font8x16[ch - 0x20] : font8x16[0];
        for (int y = 0; y < 16 * sc_; y++)
            for (int x = 0; x < 8 * sc_; x++)
                if (g[y / sc_] & (0x80 >> (x / sc_))) fb[(u64)(y0 + y) * W + x0 + i * 8 * sc_ + x] = fg;
    }
}
int main(void)
{
    int fb = (int)sc(56, -100, (s64)"/dev/fb0", 2, 0, 0, 0);
    if (fb < 0 || sc(29, fb, 0x4600, (s64)&var, 0, 0, 0) < 0) { put("a50-win: cannot read fb0 var\n"); return 1; }
    int ion = (int)sc(56, -100, (s64)"/dev/ion", 2, 0, 0, 0);
    rep("ion_open", ion);
    if (ion < 0) return 1;
    u64 len = (u64)W * H * 4;
    int fd = -1;
    { struct ion_alloc_old a = { len, 4096, 1, 0, 0, 0 };
      s64 r = sc(29, ion, 0xC0204900u, (s64)&a, 0, 0, 0); rep("ion_alloc_old", r);
      if (r == 0) { struct ion_fd_old f = { a.handle, -1 }; r = sc(29, ion, 0xC0084904u, (s64)&f, 0, 0, 0); rep("ion_share_old", r); if (r == 0) fd = f.fd; } }
    if (fd < 0) { struct ion_alloc_new a = { len, 1, 0, 0, 0 };
      s64 r = sc(29, ion, 0xC0184900u, (s64)&a, 0, 0, 0); rep("ion_alloc_new", r); if (r == 0) fd = (int)a.fd; }
    rep("buf_fd", fd);
    if (fd < 0) { put("a50-win: no ION buffer\n"); return 1; }
    s64 m = sc(222, 0, (s64)len, 3, 1, fd, 0); rep("mmap_ok", m < 0 && m > -4096 ? m : 0);
    if (m < 0 && m > -4096) return 1;
    u32 *p = (u32 *)m;
    u32 bars[6] = { pack(255,0,0), pack(0,255,0), pack(0,0,255), pack(255,255,255), pack(255,255,0), pack(0,0,0) };
    for (int y = 0; y < H; y++) { u32 c = bars[(y * 6) / H]; for (int x = 0; x < W; x++) p[(u64)y * W + x] = c; }
    text(p, 40, 60, 8, "A50 LINUX", pack(0,0,0));
    text(p, 40, 260, 4, "red green blue", pack(255,255,255));
    text(p, 40, 1500, 5, "buffer window", pack(255,0,255));
    d.retire_fence = -1; d.fd_odma = -1;
    struct win *c = &d.config[0];
    c->state = 2;                              /* DECON_WIN_STATE_BUFFER */
    c->fd_idma[0] = fd; c->fd_idma[1] = -1; c->fd_idma[2] = -1;
    c->acq_fence = -1; c->rel_fence = -1; c->plane_alpha = 255;
    c->blending = 0; c->idma_type = 2;         /* IDMA_GF, the channel DPU_DMA2 used by the kernel fb */
    c->format = 1;                             /* DECON_PIXEL_FORMAT_ABGR_8888 (what the fb pan path uses for 32 bpp) */
    c->src.x = 0; c->src.y = 0; c->src.w = W; c->src.h = H; c->src.f_w = W; c->src.f_h = H;
    c->dst = c->src;
    rep("win_config_buffer", sc(29, fb, S3CFB_WIN_CONFIG, (s64)&d, 0, 0, 0));
    rep("retire_fence", d.retire_fence);
    sleep_s(15);
    /* switch back to a colour window so the buffer is released only after a new frame replaced it */
    for (int i = 0; i < 5; i++) { d.config[i].state = 0; }
    d.retire_fence = -1; d.fd_odma = -1;
    d.config[0].state = 1; d.config[0].color = 0x00000040;
    d.config[0].dst.x = 0; d.config[0].dst.y = 0; d.config[0].dst.w = W; d.config[0].dst.h = H; d.config[0].dst.f_w = W; d.config[0].dst.f_h = H;
    rep("win_config_color", sc(29, fb, S3CFB_WIN_CONFIG, (s64)&d, 0, 0, 0));
    sleep_s(3);
    return 0;
}
__asm__(".global _start\n_start:\n ldr x0,[sp]\n add x1,sp,#8\n mov x2,sp\n and x2,x2,#-16\n mov sp,x2\n bl main\n mov x8,#93\n svc 0\n");
