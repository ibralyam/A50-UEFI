/* a50-fb: tiny framebuffer text console for the A50 (no libc). Reads text on stdin, draws it on /dev/fb0.
 * Kernel 4.14 here has no VT/fbcon, so this is the only way to show text. \f clears, ANSI escapes are dropped,
 * lines scroll. Usage: a50-fb [scale]   (scale 1..4, default 2 => 16x32 glyphs).
 * Does not touch any storage. */
#include "../../stage0/src/font8x16.h"
typedef unsigned long u64;
typedef long s64;
typedef unsigned int u32;
static s64 sc(s64 n, s64 a, s64 b, s64 c, s64 d, s64 e, s64 f)
{
    register s64 x8 __asm__("x8") = n;
    register s64 x0 __asm__("x0") = a;
    register s64 x1 __asm__("x1") = b;
    register s64 x2 __asm__("x2") = c;
    register s64 x3 __asm__("x3") = d;
    register s64 x4 __asm__("x4") = e;
    register s64 x5 __asm__("x5") = f;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory");
    return x0;
}
#define AT_FDCWD (-100)
static int opn(const char *p) { return (int)sc(56, AT_FDCWD, (s64)p, 2, 0, 0, 0); }
static s64 ioc(int fd, u64 req, void *arg) { return sc(29, fd, (s64)req, (s64)arg, 0, 0, 0); }
static void err(const char *s) { u64 n = 0; while (s[n]) n++; sc(64, 2, (s64)s, (s64)n, 0, 0, 0); }
static void rep(const char *tag, s64 r)   /* prints "tag=<ret>\n" to stderr (v76: show ioctl results) */
{
    char b[48]; int n = 0; while (tag[n]) { b[n] = tag[n]; n++; }
    b[n++] = '=';
    u64 v = (u64)(r < 0 ? -r : r); if (r < 0) b[n++] = '-';
    char t[24]; int k = 0; do { t[k++] = '0' + v % 10; v /= 10; } while (v);
    while (k) b[n++] = t[--k];
    b[n++] = '\n'; sc(64, 2, (s64)b, n, 0, 0, 0);
}

#define MAXC 160
#define MAXR 160
static char grid[MAXR][MAXC];
static int cols, rows, cx, cy;
static u32 *fbm;
static u32 stride4, W, H, yoff;
static u32 fgc, bgc;
static int scale, fbfd, dopan, dounblank;
static struct { u32 w[40]; } var;   /* struct fb_var_screeninfo = 160 bytes */

static u32 pack(u32 r, u32 g, u32 b)
{
    u32 *v = var.w;   /* red@8 green@11 blue@14 (offsets, in u32 words) */
    return (r >> (8 - v[9]) << v[8]) | (g >> (8 - v[12]) << v[11]) | (b >> (8 - v[15]) << v[14]);
}
static void draw(void)
{
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++) {
            unsigned ch = (unsigned char)grid[r][c];
            const unsigned char *g = (ch >= 0x20 && ch <= 0x7e) ? font8x16[ch - 0x20] : font8x16[0];
            for (int y = 0; y < 16; y++)
                for (int sy = 0; sy < scale; sy++) {
                    u32 *p = fbm + (u64)(yoff + (u32)(r * 16 * scale + y * scale + sy)) * stride4 + (u32)(c * 8 * scale);
                    for (int x = 0; x < 8; x++) {
                        u32 v = (g[y] & (0x80 >> x)) ? fgc : bgc;
                        for (int sx = 0; sx < scale; sx++) *p++ = v;
                    }
                }
        }
    if (dopan) rep("pan", ioc(fbfd, 0x4606, &var));   /* FBIOPAN_DISPLAY: OFF by default, untested on this DECON */
}
static void clr(void)
{
    for (int r = 0; r < MAXR; r++) for (int c = 0; c < MAXC; c++) grid[r][c] = ' ';
    cx = cy = 0;
}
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
    scale = 2;
    for (int i = 1; i < argc; i++) {
        if (argv[i][0] >= '1' && argv[i][0] <= '4' && !argv[i][1]) scale = argv[i][0] - '0';
        else if (argv[i][0] == 'p') dopan = 1;
        else if (argv[i][0] == 'u') dounblank = 1;
    }
    int fd = opn("/dev/fb0");
    if (fd < 0) { err("a50-fb: cannot open /dev/fb0\n"); return 1; }
    fbfd = fd;
    /* FBIOBLANK takes the blank mode BY VALUE (0 = unblank), not a pointer. v69 passed &int, so the Samsung
     * decon_fb_notifier_event logger read a pointer's low bits as the mode (negative => bad table index) and oopsed. */
    if (dounblank) rep("unblank", ioc(fd, 0x4611, (void *)0));
    if (ioc(fd, 0x4600, &var) < 0) { err("a50-fb: FBIOGET_VSCREENINFO failed\n"); return 1; }
    u32 fix[24];
    if (ioc(fd, 0x4602, fix) < 0) { err("a50-fb: FBIOGET_FSCREENINFO failed\n"); return 1; }
    W = var.w[0]; H = var.w[1];
    u32 len = fix[6], line = fix[12];   /* smem_len @24, line_length @48 */
    if (var.w[6] != 32) { err("a50-fb: only 32bpp supported\n"); return 1; }
    stride4 = line / 4; yoff = 0; var.w[5] = 0; var.w[4] = 0;
    long m = sc(222, 0, len, 3, 1, fd, 0);   /* mmap(PROT_READ|WRITE, MAP_SHARED) */
    if (m < 0 && m > -4096) { err("a50-fb: mmap failed\n"); return 1; }
    fbm = (u32 *)m;
    fgc = pack(255, 255, 255); bgc = pack(0, 0, 40);
    cols = (int)W / (8 * scale); rows = (int)H / (16 * scale);
    if (cols > MAXC) cols = MAXC;
    if (rows > MAXR) rows = MAXR;
    for (u32 y = 0; y < H; y++) for (u32 x = 0; x < W; x++) fbm[(u64)y * stride4 + x] = bgc;
    clr();
    const char *hi = "a50-fb ready\n"; for (; *hi; hi++) { if (*hi == '\n') nl(); else grid[cy][cx++] = *hi; }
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
    return 0;
}
__asm__(".global _start\n_start:\n ldr x0,[sp]\n add x1,sp,#8\n mov x2,sp\n and x2,x2,#-16\n mov sp,x2\n bl main\n mov x8,#93\n svc 0\n");
