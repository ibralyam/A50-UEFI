/* A50 test PID 1 (no libc, raw arm64 syscalls). Proves our own userspace runs on the UEFI -> kernel chain, and logs what the
 * kernel sees (block devices, framebuffer) to /dev/kmsg (readable in TWRP via /proc/last_kmsg) and to tty0 (fbcon, if built in).
 * Does NOT write to any storage and does NOT touch partitions. */
typedef unsigned long u64;
typedef long s64;

static s64 sc(s64 n, s64 a, s64 b, s64 c, s64 d, s64 e)
{
    register s64 x8 __asm__("x8") = n;
    register s64 x0 __asm__("x0") = a;
    register s64 x1 __asm__("x1") = b;
    register s64 x2 __asm__("x2") = c;
    register s64 x3 __asm__("x3") = d;
    register s64 x4 __asm__("x4") = e;
    __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4) : "memory");
    return x0;
}

#define SYS_mount 40
#define SYS_openat 56
#define SYS_close 57
#define SYS_getdents64 61
#define SYS_write 64
#define SYS_nanosleep 101
#define SYS_mkdirat 34
#define SYS_unlinkat 35
#define SYS_mknodat 33
#define SYS_symlinkat 36
#define SYS_clone 220
#define SYS_execve 221
#define SYS_setsid 157
#define SYS_ioctl 29
#define SYS_dup3 24
#define SYS_wait4 260
#define SYS_exit 93
#define SYS_read 63
#define SYS_reboot 142
#define AT_FDCWD (-100)

static u64 slen(const char *s) { u64 n = 0; while (s[n]) n++; return n; }
static s64 wr(int fd, const char *s) { return sc(SYS_write, fd, (s64)s, (s64)slen(s), 0, 0); }
static void mnt(const char *src, const char *dst, const char *fs)
{
    sc(SYS_mkdirat, AT_FDCWD, (s64)dst, 0755, 0, 0);
    sc(SYS_mount, (s64)src, (s64)dst, (s64)fs, 0, 0);
}
static int opn(const char *p, int fl) { return (int)sc(SYS_openat, AT_FDCWD, (s64)p, fl, 0, 0); }

static char out[4096];
static int olen;
static void put(const char *s) { while (*s && olen < (int)sizeof(out) - 2) out[olen++] = *s++; }
static void flush(int fd1, int fd2)
{
    out[olen++] = '\n'; out[olen] = 0;
    if (fd1 >= 0) wr(fd1, out);
    if (fd2 >= 0) wr(fd2, out);
    olen = 0;
}

struct dirent64 { u64 ino; s64 off; unsigned short reclen; unsigned char type; char name[]; };

static void list_dir(const char *dir, const char *tag, int kmsg, int tty)
{
    int fd = opn(dir, 0x10000 /* O_DIRECTORY */);
    static char buf[4096];
    if (fd < 0) { put(tag); put(" <cannot open>"); flush(kmsg, tty); return; }
    for (;;) {
        s64 n = sc(SYS_getdents64, fd, (s64)buf, sizeof(buf), 0, 0);
        if (n <= 0) break;
        for (s64 p = 0; p < n;) {
            struct dirent64 *d = (struct dirent64 *)(buf + p);
            if (d->name[0] != '.') { put(tag); put(d->name); flush(kmsg, tty); }
            p += d->reclen;
        }
    }
    sc(SYS_close, fd, 0, 0, 0, 0);
}

static s64 wfile(const char *path, const char *val, int kmsg)
{
    int fd = opn(path, 1);
    s64 r = -1;
    if (fd >= 0) { r = wr(fd, val); sc(SYS_close, fd, 0, 0, 0, 0); }
    if (r < 0) { put("A50INIT: write failed: "); put(path); flush(kmsg, -1); }
    return r;
}
static void mk(const char *dir) { sc(SYS_mkdirat, AT_FDCWD, (s64)dir, 0755, 0, 0); }

/* USB CDC-ACM serial gadget through configfs. Windows 10/11 binds the inbox usbser driver -> a new COM port appears. */
static void usb_gadget(int kmsg)
{
    mnt("configfs", "/config", "configfs");
    const char *g = "/config/usb_gadget/g1";
    mk("/config/usb_gadget"); mk(g);
    wfile("/config/usb_gadget/g1/idVendor", "0x1d6b", kmsg);
    wfile("/config/usb_gadget/g1/idProduct", "0x0104", kmsg);
    mk("/config/usb_gadget/g1/strings"); mk("/config/usb_gadget/g1/strings/0x409");
    wfile("/config/usb_gadget/g1/strings/0x409/manufacturer", "A50 UEFI project", kmsg);
    wfile("/config/usb_gadget/g1/strings/0x409/product", "A50 own init (serial)", kmsg);
    wfile("/config/usb_gadget/g1/strings/0x409/serialnumber", "a50init0001", kmsg);
    mk("/config/usb_gadget/g1/configs"); mk("/config/usb_gadget/g1/configs/c.1");
    mk("/config/usb_gadget/g1/configs/c.1/strings"); mk("/config/usb_gadget/g1/configs/c.1/strings/0x409");
    wfile("/config/usb_gadget/g1/configs/c.1/strings/0x409/configuration", "serial", kmsg);
    mk("/config/usb_gadget/g1/functions"); mk("/config/usb_gadget/g1/functions/acm.usb0");
    sc(SYS_symlinkat, (s64)"/config/usb_gadget/g1/functions/acm.usb0", AT_FDCWD, (s64)"/config/usb_gadget/g1/configs/c.1/f2", 0, 0);
    /* RNDIS network (Windows binds its inbox driver through the MS OS descriptor compatible id) */
    wfile("/config/usb_gadget/g1/bDeviceClass", "0xEF", kmsg);
    wfile("/config/usb_gadget/g1/bDeviceSubClass", "0x02", kmsg);
    wfile("/config/usb_gadget/g1/bDeviceProtocol", "0x01", kmsg);
    wfile("/config/usb_gadget/g1/idProduct", "0x0105", kmsg);
    wfile("/config/usb_gadget/g1/strings/0x409/product", "A50 own init (serial+net)", kmsg);
    mk("/config/usb_gadget/g1/functions/rndis.usb0");
    mk("/config/usb_gadget/g1/os_desc");
    wfile("/config/usb_gadget/g1/os_desc/use", "1", kmsg);
    wfile("/config/usb_gadget/g1/os_desc/b_vendor_code", "0xcd", kmsg);
    wfile("/config/usb_gadget/g1/os_desc/qw_sign", "MSFT100", kmsg);
    wfile("/config/usb_gadget/g1/functions/rndis.usb0/os_desc/interface.rndis/compatible_id", "RNDIS", kmsg);
    wfile("/config/usb_gadget/g1/functions/rndis.usb0/os_desc/interface.rndis/sub_compatible_id", "5162001", kmsg);
    sc(SYS_symlinkat, (s64)"/config/usb_gadget/g1/functions/rndis.usb0", AT_FDCWD, (s64)"/config/usb_gadget/g1/configs/c.1/f1", 0, 0);
    sc(SYS_symlinkat, (s64)"/config/usb_gadget/g1/configs/c.1", AT_FDCWD, (s64)"/config/usb_gadget/g1/os_desc/c.1", 0, 0);
    /* NCM too: Windows 11 has an inbox driver for it (RNDIS fails with Code 10 on this host) */
    mk("/config/usb_gadget/g1/functions/ncm.usb0");
    sc(SYS_symlinkat, (s64)"/config/usb_gadget/g1/functions/ncm.usb0", AT_FDCWD, (s64)"/config/usb_gadget/g1/configs/c.1/f3", 0, 0);
}

static int first_udc(char *udc)
{
    int fd = opn("/sys/class/udc", 0x10000);
    static char buf[1024];
    udc[0] = 0;
    if (fd < 0) return 0;
    s64 n = sc(SYS_getdents64, fd, (s64)buf, sizeof(buf), 0, 0);
    for (s64 q = 0; q < n;) {
        struct dirent64 *d = (struct dirent64 *)(buf + q);
        if (d->name[0] != '.') { int i = 0; while (d->name[i] && i < 63) { udc[i] = d->name[i]; i++; } udc[i] = 0; break; }
        q += d->reclen;
    }
    sc(SYS_close, fd, 0, 0, 0, 0);
    return udc[0] != 0;
}

int main(void)
{
    mnt("proc", "/proc", "proc");
    mnt("sysfs", "/sys", "sysfs");
    mnt("devtmpfs", "/dev", "devtmpfs");
    int kmsg = opn("/dev/kmsg", 1 /* O_WRONLY */);
    int tty = opn("/dev/tty0", 1);
    put("A50INIT: PID 1 is running (own userspace, no Android init)"); flush(kmsg, tty);
    list_dir("/sys/class/block", "A50INIT: block ", kmsg, tty);
    list_dir("/sys/class/graphics", "A50INIT: fb ", kmsg, tty);
    usb_gadget(kmsg);
    int bound = 0;
    s64 shell = 0;
    for (unsigned beat = 0;; beat++) {
        struct { s64 s, n; } ts = { 1, 0 };
        sc(SYS_nanosleep, (s64)&ts, 0, 0, 0, 0);
        if (!bound) {
            char udc[64];
            if (first_udc(udc)) {
                put("A50INIT: UDC appeared: "); put(udc); put(" after beat "); { char d[4] = { '0' + (beat / 100) % 10, '0' + (beat / 10) % 10, '0' + beat % 10, 0 }; put(d); } flush(kmsg, -1);
                if (wfile("/config/usb_gadget/g1/UDC", udc, kmsg) < 0) {
                    put("A50INIT: bind with RNDIS failed, falling back to serial only"); flush(kmsg, -1);
                    sc(SYS_unlinkat, AT_FDCWD, (s64)"/config/usb_gadget/g1/os_desc/c.1", 0, 0, 0);
                    sc(SYS_unlinkat, AT_FDCWD, (s64)"/config/usb_gadget/g1/configs/c.1/f1", 0, 0, 0);
                    sc(SYS_unlinkat, AT_FDCWD, (s64)"/config/usb_gadget/g1/configs/c.1/f3", 0, 0, 0);
                    wfile("/config/usb_gadget/g1/idProduct", "0x0104", kmsg);
                    wfile("/config/usb_gadget/g1/UDC", udc, kmsg);
                }
                bound = 1;
            } else if (beat == 40) {
                put("A50INIT: no UDC after 40 s, trying DT name 13200000.dwc3"); flush(kmsg, -1);
                wfile("/config/usb_gadget/g1/UDC", "13200000.dwc3", kmsg);
                bound = 2;
            }
            if (beat == 5 || beat == 20 || beat == 39) {
                list_dir("/sys/class/udc", "A50INIT: udc dir ", kmsg, -1);
                list_dir("/sys/bus/platform/drivers/dwc3", "A50INIT: dwc3 drv ", kmsg, -1);
                list_dir("/sys/bus/platform/drivers/exynos5-usbdrd-phy", "A50INIT: usbphy drv ", kmsg, -1);
            }
        }
        if (bound && shell == 0 && beat >= 3) {
            s64 pid = sc(SYS_clone, 17 /* SIGCHLD */, 0, 0, 0, 0);
            if (pid == 0) {
                static char *argv[] = { "/bin/sh", "/a50-shell.sh", 0 };
                static char *envp[] = { "PATH=/usr/sbin:/usr/bin:/sbin:/bin", "HOME=/root", "TERM=vt100", "PS1=a50# ", 0 };
                int t = -1;
                for (int tries = 0; tries < 50 && t < 0; tries++) {
                    t = opn("/dev/ttyGS0", 2 | 0x100);      /* O_RDWR | O_NOCTTY */
                    if (t < 0) { struct { s64 s, n; } w = { 0, 200000000 }; sc(SYS_nanosleep, (s64)&w, 0, 0, 0, 0); }
                }
                if (t < 0) sc(SYS_exit, 1, 0, 0, 0, 0);
                sc(SYS_setsid, 0, 0, 0, 0, 0);
                sc(SYS_ioctl, t, 0x540E /* TIOCSCTTY */, 0, 0, 0);
                sc(SYS_dup3, t, 0, 0, 0, 0); sc(SYS_dup3, t, 1, 0, 0, 0); sc(SYS_dup3, t, 2, 0, 0, 0);
                wr(1, "\r\nA50 Linux shell on our own boot chain (Alpine userland). Type commands.\r\n");
                sc(SYS_execve, (s64)"/bin/sh", (s64)argv, (s64)envp, 0, 0);
                wr(1, "exec /bin/sh failed\r\n");
                sc(SYS_exit, 1, 0, 0, 0, 0);
            }
            shell = pid;
            put("A50INIT: shell spawned"); flush(kmsg, -1);
            if (sc(SYS_clone, 17, 0, 0, 0, 0) == 0) {
                static char *nargv[] = { "/bin/sh", "/a50-net.sh", 0 };
                static char *nenvp[] = { "PATH=/usr/sbin:/usr/bin:/sbin:/bin", 0 };
                int k = opn("/dev/kmsg", 1);
                if (k >= 0) { sc(SYS_dup3, k, 1, 0, 0, 0); sc(SYS_dup3, k, 2, 0, 0, 0); }
                sc(SYS_execve, (s64)"/bin/sh", (s64)nargv, (s64)nenvp, 0, 0);
                sc(SYS_exit, 1, 0, 0, 0, 0);
            }
        }
        if (shell > 0) {
            int st = 0;
            s64 w4 = sc(SYS_wait4, -1, (s64)&st, 1 /* WNOHANG */, 0, 0); if (w4 == shell) { shell = 0; put("A50INIT: shell exited, respawning"); flush(kmsg, -1); }
        }
        if (beat % 10 == 0) {
            put("A50INIT: alive "); { char d[4] = { '0' + (beat / 100) % 10, '0' + (beat / 10) % 10, '0' + beat % 10, 0 }; put(d); }
            flush(kmsg, -1);
        }
    }
}

void _start(void) { __asm__ volatile("bl main\n1: b 1b"); }
