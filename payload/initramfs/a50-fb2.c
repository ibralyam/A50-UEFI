/* a50-fb2 (v77): tiny text console on the A50 panel through a DECON BUFFER window fed by an ION dma-buf.
 * Reads text on stdin, draws it on screen. \f clears, ANSI escapes dropped, lines scroll. Usage: a50-fb2 [scale 1..4] [n]
 * 'n' = do not unblank first. The old /dev/fb0 pan path (a50-fb) never lights the panel on this kernel; this one does.
 * Sequence that worked on device: FBIOBLANK(0), wait, then S3CFB_WIN_CONFIG with an ION buffer. Does not touch storage. */
#include "../../stage0/src/font8x16.h"
typedef unsigned long u64;
typedef long s64;
typedef unsigned int u32;
static s64 sc(s64 n, s64 a, s64 b, s64 c, s64 d, s64 e, s64 f)
{
    register s64 x8 __asm__("x8") = n; register s64 x0 __asm__("x0") = a; register s64 x1 __asm__("x1") = b;
    register s64 x2 __asm__("x2") = c; register s64 x3 __asm__("x3") = d; register s64 x4 __asm__("x4") = e;
    register s64 x5 __asm__("x5") = f;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory");
    return x0;
}
static void err(const char *s) { u64 n = 0; while (s[n]) n++; sc(64, 2, (s64)s, (s64)n, 0, 0, 0); }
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
#define MARGIN 28   /* px; the panel corners and the first column were cut at the edge in v77 */
#define MAXC 160
#define MAXR 160
static struct wdata d;
static struct { u32 w[40]; } var;
static int fmt = 3;   /* DECON_PIXEL_FORMAT_BGRA_8888 = memory bytes B,G,R,A = word 0xAARRGGBB (inferred from the 2026-12-22 colour test photo: format 0 showed our bytes as A,R,G,B). Override with fN. */
static u32 pack(u32 r, u32 g, u32 b) { return 0xFF000000u | (r << 16) | (g << 8) | b; }
struct ion_alloc_old { u64 len, align; u32 heap, flags; int handle; int pad; };
struct ion_fd_old { int handle; int fd; };
struct ion_alloc_new { u64 len; u32 heap, flags, fd, unused; };
static u32 *fbm;
static int fbfd, bufd, scale, cols, rows, cx, cy, testmode;
static u32 fgc, bgc;
static char grid[MAXR][MAXC];
static void show(void)
{
    d.retire_fence = -1; d.fd_odma = -1;
    struct win *c = &d.config[0];
    c->state = 2; c->fd_idma[0] = bufd; c->fd_idma[1] = -1; c->fd_idma[2] = -1;
    c->acq_fence = -1; c->rel_fence = -1; c->plane_alpha = 255; c->blending = 0; c->idma_type = 2; c->format = (u32)fmt;
    c->src.x = 0; c->src.y = 0; c->src.w = W; c->src.h = H; c->src.f_w = W; c->src.f_h = H; c->dst = c->src;
    sc(29, fbfd, S3CFB_WIN_CONFIG, (s64)&d, 0, 0, 0);
    if (d.retire_fence >= 0) sc(57, d.retire_fence, 0, 0, 0, 0, 0);   /* close(): do not leak the sync fd */
}
static void draw(void)
{
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++) {
            unsigned ch = (unsigned char)grid[r][c];
            const unsigned char *g = (ch >= 0x20 && ch <= 0x7e) ? font8x16[ch - 0x20] : font8x16[0];
            for (int y = 0; y < 16; y++)
                for (int sy = 0; sy < scale; sy++) {
                    u32 *p = fbm + (u64)(MARGIN + r * 16 * scale + y * scale + sy) * W + (u32)(MARGIN + c * 8 * scale);
                    for (int x = 0; x < 8; x++) {
                        u32 v = (g[y] & (0x80 >> x)) ? fgc : bgc;
                        for (int sx = 0; sx < scale; sx++) *p++ = v;
                    }
                }
        }
    show();
}
static void clr(void) { for (int r = 0; r < MAXR; r++) for (int c = 0; c < MAXC; c++) grid[r][c] = ' '; cx = cy = 0; }
static void nl(void)
{
    cx = 0;
    if (++cy >= rows) {
        for (int r = 1; r < rows; r++) for (int c = 0; c < MAXC; c++) grid[r - 1][c] = grid[r][c];
        for (int c = 0; c < MAXC; c++) grid[rows - 1][c] = ' ';
        cy = rows - 1;
    }
}
int main(int argc, char **argv)
{
    int unblank = 1;
    scale = 2;
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] >= '1' && argv[i][0] <= '4' && !argv[i][1]) scale = argv[i][0] - '0';
        else if (argv[i][0] == 'n') unblank = 0;
        else if (argv[i][0] == 't') testmode = 1;
        else if (argv[i][0] == 'f' && argv[i][1] >= '0' && argv[i][1] <= '5') fmt = argv[i][1] - '0';
    }
    fbfd = (int)sc(56, -100, (s64)"/dev/fb0", 2, 0, 0, 0);
    if (fbfd < 0) { err("a50-fb2: cannot open /dev/fb0\n"); return 1; }
    if (unblank) { sc(29, fbfd, 0x4611, 0, 0, 0, 0); sleep_s(5); }   /* FBIOBLANK(0) by value, then let DECON settle */
    int ion = (int)sc(56, -100, (s64)"/dev/ion", 2, 0, 0, 0);
    if (ion < 0) { err("a50-fb2: cannot open /dev/ion\n"); return 1; }
    u64 len = (u64)W * H * 4;
    bufd = -1;
    { struct ion_alloc_new a = { len, 1, 0, 0, 0 };
      if (sc(29, ion, 0xC0184900u, (s64)&a, 0, 0, 0) == 0) bufd = (int)a.fd; }
    if (bufd < 0) { struct ion_alloc_old a = { len, 4096, 1, 0, 0, 0 };
      if (sc(29, ion, 0xC0204900u, (s64)&a, 0, 0, 0) == 0) { struct ion_fd_old f = { a.handle, -1 }; if (sc(29, ion, 0xC0084904u, (s64)&f, 0, 0, 0) == 0) bufd = f.fd; } }
    if (bufd < 0) { err("a50-fb2: ION alloc failed\n"); return 1; }
    s64 m = sc(222, 0, (s64)len, 3, 1, bufd, 0);
    if (m < 0 && m > -4096) { err("a50-fb2: mmap failed\n"); return 1; }
    fbm = (u32 *)m;
    fgc = pack(255, 255, 255); bgc = pack(0, 0, 40);
    cols = (W - 2 * MARGIN) / (8 * scale); rows = (H - 2 * MARGIN) / (16 * scale);
    if (cols > MAXC) cols = MAXC;
    if (rows > MAXR) rows = MAXR;
    for (u64 i = 0; i < (u64)W * H; i++) fbm[i] = bgc;
    if (testmode) {   /* colour calibration: 4 stripes, labels say what we asked for */
        static const struct { u32 r, g, b; const char *n; } t[4] = { {255,0,0,"RED"}, {0,255,0,"GREEN"}, {0,0,255,"BLUE"}, {255,255,255,"WHITE"} };
        for (int k = 0; k < 4; k++)
            for (int y = k * (H / 4); y < (k + 1) * (H / 4); y++) { u32 c = pack(t[k].r, t[k].g, t[k].b); for (int x = 0; x < W; x++) fbm[(u64)y * W + x] = c; }
        for (int k = 0; k < 4; k++) {
            const char *n = t[k].n;
            for (int i = 0; n[i]; i++) {
                const unsigned char *g = font8x16[(unsigned char)n[i] - 0x20];
                for (int y = 0; y < 16 * 6; y++) for (int x = 0; x < 8 * 6; x++)
                    if (g[y / 6] & (0x80 >> (x / 6))) fbm[(u64)(k * (H / 4) + 60 + y) * W + 60 + i * 48 + x] = 0xFF000000u;
            }
        }
        show();
        for (;;) sleep_s(3600);
    }
    clr();
    const char *hi = "a50-fb2 ready\n"; for (; *hi; hi++) { if (*hi == '\n') nl(); else grid[cy][cx++] = *hi; }
    draw();
    char buf[1024];
    int esc = 0;
    for (;;) {
        s64 n = sc(63, 0, (s64)buf, sizeof buf, 0, 0, 0);
        if (n <= 0) break;
        for (s64 i = 0; i < n; i++) {
            unsigned char ch = (unsigned char)buf[i];
            if (esc == 1) { esc = (ch == '[') ? 2 : 0; continue; }
            if (esc == 2) { if (ch >= 0x40 && ch <= 0x7e) esc = 0; continue; }
            if (ch == 0x1b) { esc = 1; continue; }
            if (ch == '\f') { clr(); continue; }
            if (ch == '\n') { nl(); continue; }
            if (ch == '\r') { cx = 0; continue; }
            if (ch == '\t') { cx = (cx + 8) & ~7; if (cx >= cols) nl(); continue; }
            if (ch < 0x20) continue;
            if (cx >= cols) nl();
            grid[cy][cx++] = (char)ch;
        }
        draw();
    }
    /* stdin closed: keep the picture (and the buffer) alive; exiting would free the ION buffer while DECON may still read it */
    for (;;) sleep_s(3600);
    return 0;
}
__asm__(".global _start\n_start:\n ldr x0,[sp]\n add x1,sp,#8\n mov x2,sp\n and x2,x2,#-16\n mov sp,x2\n bl main\n mov x8,#93\n svc 0\n");
