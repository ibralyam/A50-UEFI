/* a50-fbinfo: read-only dump of fb0 fix/var info + first pixels. Only GET ioctls (no blank/pan/put). */
typedef unsigned long u64; typedef long s64; typedef unsigned int u32;
static s64 sc(s64 n, s64 a, s64 b, s64 c, s64 d, s64 e, s64 f)
{
    register s64 x8 __asm__("x8") = n; register s64 x0 __asm__("x0") = a; register s64 x1 __asm__("x1") = b;
    register s64 x2 __asm__("x2") = c; register s64 x3 __asm__("x3") = d; register s64 x4 __asm__("x4") = e; register s64 x5 __asm__("x5") = f;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory");
    return x0;
}
static void out(const char *s) { u64 n = 0; while (s[n]) n++; sc(64, 1, (s64)s, (s64)n, 0, 0, 0); }
static void hex(const char *k, u64 v)
{
    char b[64]; int n = 0; const char *h = "0123456789abcdef";
    while (*k) b[n++] = *k++;
    b[n++] = '0'; b[n++] = 'x';
    int started = 0;
    for (int i = 60; i >= 0; i -= 4) { int d = (v >> i) & 15; if (d || started || i == 0) { b[n++] = h[d]; started = 1; } }
    b[n++] = '\n'; b[n] = 0; out(b);
}
int main(void)
{
    int fd = (int)sc(56, -100, (s64)"/dev/fb0", 2, 0, 0, 0);
    if (fd < 0) { out("open fail\n"); return 1; }
    u32 var[40], fix[24];
    sc(29, fd, 0x4600, (s64)var, 0, 0, 0);
    sc(29, fd, 0x4602, (s64)fix, 0, 0, 0);
    hex("smem_start=", *(u64 *)&fix[4]); hex("smem_len=", fix[6]); hex("line_length=", fix[12]);
    hex("type=", fix[7]); hex("visual=", fix[9]); hex("ypanstep(+ywrap)=", fix[10]);
    hex("xres=", var[0]); hex("yres=", var[1]); hex("xres_v=", var[2]); hex("yres_v=", var[3]);
    hex("xoff=", var[4]); hex("yoff=", var[5]); hex("bpp=", var[6]);
    hex("red_off=", var[8]); hex("green_off=", var[11]); hex("blue_off=", var[14]); hex("transp_off=", var[17]);
    hex("nonstd=", var[19]); hex("activate=", var[20]); hex("vmode=", var[35]);
    long m = sc(222, 0, fix[6], 3, 1, fd, 0);
    if (m < 0 && m > -4096) { out("mmap fail\n"); return 0; }
    u32 *p = (u32 *)m;
    hex("px[0]=", p[0]); hex("px[100000]=", p[100000]); hex("px[last-1]=", p[fix[6] / 4 - 1]);
    return 0;
}
__asm__(".global _start\n_start:\n mov x2,sp\n and x2,x2,#-16\n mov sp,x2\n bl main\n mov x8,#93\n svc 0\n");
