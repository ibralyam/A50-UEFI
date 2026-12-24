/* a50-ui: on-screen terminal + touch keyboard for the A50, no libc.
 *  - draws through a DECON BUFFER window fed by an ION dma-buf (same path as a50-fb2)
 *  - runs a shell on a pty (default /bin/bash -l), VT100 subset in a50-ui-core.h
 *  - touch keyboard from the sec_touchscreen evdev node (ABS_MT_POSITION_X/Y)
 * Usage (inside the chroot, panel already unblanked by the status screen):  a50-ui [u] [shell [args...]]
 * 'u' = unblank first. While running it SIGSTOPs "a50-status.sh" so the status screen cannot overwrite it; SIGTERM/SIGINT
 * resumes it, waits 7 s (so the status screen replaces our window before our buffer is freed) and exits. */
#include "a50-ui-core.h"
typedef long s64;
static s64 sc(s64 n, s64 a, s64 b, s64 c, s64 d, s64 e, s64 f)
{
    register s64 x8 __asm__("x8") = n; register s64 x0 __asm__("x0") = a; register s64 x1 __asm__("x1") = b;
    register s64 x2 __asm__("x2") = c; register s64 x3 __asm__("x3") = d; register s64 x4 __asm__("x4") = e;
    register s64 x5 __asm__("x5") = f;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory");
    return x0;
}
static void err(const char *s) { u64 n = 0; while (s[n]) n++; sc(64, 2, (s64)s, (s64)n, 0, 0, 0); }
static void sleep_ms(s64 ms) { s64 ts[2] = { ms / 1000, (ms % 1000) * 1000000 }; sc(101, (s64)ts, 0, 0, 0, 0, 0); }

/* ---- DECON window (layouts verified by static asserts, see a50-color.c) ---- */
struct frame { int x, y; u32 w, h, f_w, f_h; };
struct rect { int x, y; u32 w, h; };
struct win {
    u32 state;
    union { u32 color; struct { int fd_idma[3], acq_fence, rel_fence, plane_alpha; u32 blending, idma_type, format;
        struct { u64 addr[3]; u32 rot, eq, comp, hdr, minl, maxl; } dpp; struct rect block, transp, opaque; struct frame src; }; };
    struct frame dst; unsigned char protection, compression;
};
struct wdata { int retire_fence, fd_odma; struct win config[5]; int remained; u32 rsv[7]; };
_Static_assert(sizeof(struct win) == 200, "win size");
_Static_assert(sizeof(struct wdata) == 1040, "wdata size");
#define S3CFB_WIN_CONFIG (0x40000000u | (1040u << 16) | ('F' << 8) | 209u)
struct ion_new { u64 len; u32 heap, flags, fd, unused; };
static struct wdata d;
static int fbfd, bufd;
static void show(void)
{
    d.retire_fence = -1; d.fd_odma = -1;
    struct win *c = &d.config[0];
    c->state = 2; c->fd_idma[0] = bufd; c->fd_idma[1] = -1; c->fd_idma[2] = -1;
    c->acq_fence = -1; c->rel_fence = -1; c->plane_alpha = 255; c->blending = 0; c->idma_type = 2; c->format = 3;
    c->src.x = 0; c->src.y = 0; c->src.w = W; c->src.h = H; c->src.f_w = W; c->src.f_h = H; c->dst = c->src;
    sc(29, fbfd, S3CFB_WIN_CONFIG, (s64)&d, 0, 0, 0);
    if (d.retire_fence >= 0) sc(57, d.retire_fence, 0, 0, 0, 0, 0);
}

/* ---- status script pause ---- */
static int stopped[16], nstopped;
static int has(const char *h, int hn, const char *n)
{
    int nl = 0; while (n[nl]) nl++;
    for (int i = 0; i + nl <= hn; i++) { int j = 0; while (j < nl && h[i + j] == n[j]) j++; if (j == nl) return 1; }
    return 0;
}
static void status_signal(int sig, int collect)
{
    if (!collect) { for (int i = 0; i < nstopped; i++) sc(129, stopped[i], sig, 0, 0, 0, 0); return; }
    int dfd = (int)sc(56, -100, (s64)"/proc", 0x4000, 0, 0, 0);
    if (dfd < 0) return;
    static char db[8192];
    for (;;) {
        s64 n = sc(61, dfd, (s64)db, sizeof db, 0, 0, 0);
        if (n <= 0) break;
        for (s64 o = 0; o < n;) {
            unsigned short rl = *(unsigned short *)(db + o + 16);
            const char *nm = db + o + 19; int pid = 0, ok = 1;
            for (int i = 0; nm[i]; i++) { if (nm[i] < '0' || nm[i] > '9') { ok = 0; break; } pid = pid * 10 + (nm[i] - '0'); }
            if (ok && pid > 1) {
                char p[40] = "/proc/"; int l = 6; for (int i = 0; nm[i]; i++) p[l++] = nm[i];
                const char *sfx = "/cmdline"; for (int i = 0; sfx[i]; i++) p[l++] = sfx[i]; p[l] = 0;
                int f = (int)sc(56, -100, (s64)p, 0, 0, 0, 0);
                if (f >= 0) {
                    char cb[256]; s64 r = sc(63, f, (s64)cb, sizeof cb, 0, 0, 0); sc(57, f, 0, 0, 0, 0, 0);
                    if (r > 0 && has(cb, (int)r, "a50-status.sh") && nstopped < 16) { sc(129, pid, sig, 0, 0, 0, 0); stopped[nstopped++] = pid; }
                }
            }
            o += rl;
        }
    }
    sc(57, dfd, 0, 0, 0, 0, 0);
}

/* ---- pty shell ---- */
static int master = -1;
static const char *sh_argv[8] = { "/bin/bash", "-l", 0 };
static const char *sh_env[] = { "HOME=/root", "TERM=vt100", "LANG=C", "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin", 0 };
static int spawn(void)
{
    master = (int)sc(56, -100, (s64)"/dev/ptmx", 0x102, 0, 0, 0);
    if (master < 0) return -1;
    int zero = 0, n = 0;
    sc(29, master, 0x40045431, (s64)&zero, 0, 0, 0);          /* TIOCSPTLCK 0 */
    sc(29, master, 0x80045430, (s64)&n, 0, 0, 0);             /* TIOCGPTN */
    unsigned short ws[4] = { (unsigned short)trows, (unsigned short)tcols, 0, 0 };
    sc(29, master, 0x5414, (s64)ws, 0, 0, 0);                 /* TIOCSWINSZ */
    char path[32] = "/dev/pts/"; int l = 9; char t[12]; int k = 0;
    do { t[k++] = '0' + n % 10; n /= 10; } while (n);
    while (k) path[l++] = t[--k];
    path[l] = 0;
    s64 pid = sc(220, 17, 0, 0, 0, 0, 0);                     /* clone(SIGCHLD) = fork */
    if (pid == 0) {
        sc(157, 0, 0, 0, 0, 0, 0);                            /* setsid */
        int s = (int)sc(56, -100, (s64)path, 2, 0, 0, 0);
        if (s < 0) sc(93, 126, 0, 0, 0, 0, 0);
        sc(29, s, 0x540e, 0, 0, 0, 0);                        /* TIOCSCTTY */
        sc(24, s, 0, 0, 0, 0, 0); sc(24, s, 1, 0, 0, 0, 0); sc(24, s, 2, 0, 0, 0, 0);
        if (s > 2) sc(57, s, 0, 0, 0, 0, 0);
        sc(57, master, 0, 0, 0, 0, 0);
        sc(221, (s64)sh_argv[0], (s64)sh_argv, (s64)sh_env, 0, 0, 0);
        sc(93, 127, 0, 0, 0, 0, 0);
    }
    return pid < 0 ? -1 : 0;
}

/* ---- touch ---- */
static int tfd = -1, maxx = 1079, maxy = 2339;
static int open_touch(void)
{
    char p[24] = "/dev/input/event0";
    for (int i = 0; i < 16; i++) {
        if (i < 10) p[16] = '0' + i; else { p[16] = '1'; p[17] = '0' + (i - 10); p[18] = 0; }
        if (i < 10) p[17] = 0;
        int f = (int)sc(56, -100, (s64)p, 0, 0, 0, 0);
        if (f < 0) continue;
        char nm[256]; for (int j = 0; j < 256; j++) nm[j] = 0;
        sc(29, f, 0x81004506, (s64)nm, 0, 0, 0);               /* EVIOCGNAME(256) */
        if (has(nm, 256, "touchscreen")) {
            int ab[6];
            if (sc(29, f, 0x80184575, (s64)ab, 0, 0, 0) == 0 && ab[2] > 0) maxx = ab[2];
            if (sc(29, f, 0x80184576, (s64)ab, 0, 0, 0) == 0 && ab[2] > 0) maxy = ab[2];
            return f;
        }
        sc(57, f, 0, 0, 0, 0, 0);
    }
    return -1;
}

static volatile int quit;
static void on_sig(int s) { (void)s; quit = 1; }
static void set_sig(int sig)
{
    struct { void *h; u64 fl; void *rs; u64 m; } a = { (void *)on_sig, 0, 0, 0 };
    sc(134, sig, (s64)&a, 0, 8, 0, 0);
}

static void t_str(const char *s) { long n = 0; while (s[n]) n++; t_feed(s, n); }
static int kbdirty;
static void put_master(const char *b, int n) { if (master >= 0 && n > 0) sc(64, master, (s64)b, n, 0, 0, 0); }
static void press(int x, int y)
{
    int code = ui_hit(lyr_on, x, y);
    if (code == K_NONE) return;
    char out[4]; int n = ui_key_bytes(code, out);
    put_master(out, n);
    if (ui_pending) { const char *q = ui_pending; int l = 0; while (q[l]) l++; put_master(q, l); ui_pending = 0; }
    kbdirty = 1;
}

int main(int argc, char **argv)
{
    int unblank = 0, a = 1;
    if (a < argc && argv[a][0] == 'u' && !argv[a][1]) { unblank = 1; a++; }
    if (a < argc) { int k = 0; for (; a < argc && k < 7; a++) sh_argv[k++] = argv[a]; sh_argv[k] = 0; }
    ui_layout_init();
    fbfd = (int)sc(56, -100, (s64)"/dev/fb0", 2, 0, 0, 0);
    if (fbfd < 0) { err("a50-ui: cannot open /dev/fb0\n"); return 1; }
    int ion = (int)sc(56, -100, (s64)"/dev/ion", 2, 0, 0, 0);
    if (ion < 0) { err("a50-ui: cannot open /dev/ion\n"); return 1; }
    struct ion_new ia = { (u64)W * H * 4, 1, 0, 0, 0 };
    if (sc(29, ion, 0xC0184900u, (s64)&ia, 0, 0, 0) != 0) { err("a50-ui: ION alloc failed\n"); return 1; }
    bufd = (int)ia.fd;
    s64 m = sc(222, 0, (s64)W * H * 4, 3, 1, bufd, 0);
    if (m < 0 && m > -4096) { err("a50-ui: mmap failed\n"); return 1; }
    pix = (u32 *)m;
    tfd = open_touch();
    if (tfd < 0) err("a50-ui: no touchscreen found (keyboard will not react)\n");
    set_sig(15); set_sig(2);
    status_signal(19, 1);                                      /* SIGSTOP the status script */
    if (unblank) { sc(29, fbfd, 0x4611, 0, 0, 0, 0); sleep_ms(5000); }
    sleep_ms(1000);                                            /* let a last stale status frame go first */
    ui_rect(0, 0, W, KB_TOP - 8, T_BG);
    t_reset(); ui_draw_kbd();
    for (int r = 0; r < trows; r++) rdirty[r] = 1;
    if (spawn() < 0) t_str("[a50-ui] cannot start shell\r\n");
    int px = 0, py = 0, have_x = 0, have_y = 0, down = 0, newdown = 0, slot = 0, ocx = 0, ocy = 0;
    int dirty = 1;
    struct { int fd; short ev, rev; } pf[2];
    while (!quit) {
        pf[0].fd = master; pf[0].ev = 1; pf[0].rev = 0; pf[1].fd = tfd; pf[1].ev = 1; pf[1].rev = 0;
        s64 to[2] = { 0, 25000000 };
        s64 r = sc(73, (s64)pf, 2, dirty ? (s64)to : 0, 0, 8, 0);
        if (r < 0 && r != -4) break;
        if (r > 0 && pf[0].rev) {
            char b[1024]; s64 n = sc(63, master, (s64)b, sizeof b, 0, 0, 0);
            if (n > 0) { t_feed(b, n); dirty = 1; }
            else if (n <= 0 && n != -4 && n != -11) {           /* shell ended: say so and restart */
                sc(57, master, 0, 0, 0, 0, 0); sc(260, -1, 0, 1, 0, 0, 0);
                t_str("\r\n[shell ended, restarting]\r\n"); dirty = 1; sleep_ms(500);
                if (spawn() < 0) break;
            }
        }
        if (r > 0 && tfd >= 0 && pf[1].rev) {
            unsigned char eb[24 * 16]; s64 n = sc(63, tfd, (s64)eb, sizeof eb, 0, 0, 0);
            for (s64 o = 0; n > 0 && o + 24 <= n; o += 24) {
                unsigned short ty = *(unsigned short *)(eb + o + 16), co = *(unsigned short *)(eb + o + 18);
                int va = *(int *)(eb + o + 20);
                if (ty == 3) {
                    if (co == 0x2f) slot = va;
                    else if (slot == 0 && co == 0x35) { px = va; have_x = 1; }
                    else if (slot == 0 && co == 0x36) { py = va; have_y = 1; }
                    else if (slot == 0 && co == 0x39) { if (va >= 0) { if (!down) { down = 1; newdown = 1; } } else down = 0; }
                } else if (ty == 1 && co == 0x14a) { if (va) { if (!down) { down = 1; newdown = 1; } } else down = 0; }
                else if (ty == 0 && co == 0) {
                    if (newdown && have_x && have_y) {
                        long sx = (long)px * W / (maxx ? maxx : 1), sy = (long)py * H / (maxy ? maxy : 1);
                        press((int)sx, (int)sy); newdown = 0; dirty = 1;
                    }
                }
            }
        }
        if (r == 0 || r < 0 || dirty) {
            if (dirty) {
                rdirty[ocy] = 1; rdirty[cy_] = 1; ocy = cy_; ocx = cx_;
                for (int row = 0; row < trows; row++) if (rdirty[row]) { ui_draw_row(row, row == cy_ ? (cx_ < tcols ? cx_ : tcols - 1) : -1); rdirty[row] = 0; }
                if (kbdirty) { ui_draw_kbd(); kbdirty = 0; }
                show(); dirty = 0;
            }
        }
        (void)ocx;
    }
    status_signal(18, 0);                                      /* SIGCONT the status script */
    sleep_ms(7000);
    return 0;
}
__asm__(".global _start\n_start:\n ldr x0,[sp]\n add x1,sp,#8\n mov x2,sp\n and x2,x2,#-16\n mov sp,x2\n bl main\n mov x8,#93\n svc 0\n");
