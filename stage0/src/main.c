/* stage0 -- Phase 0 diagnostic probe / tiny chainloader for SM-A505F.
 *
 * What it does, in order:
 *   1. installs an exception vector so faults show up on screen instead of
 *      hanging silently;
 *   2. paints colour bars + a table of hex values (see docs/PHASE0.md for the
 *      row meanings) onto the framebuffer at FB_BASE;
 *   3. optionally copies an appended payload (UEFI FD) to CHAIN_LOAD_ADDR and
 *      jumps to it with x0 = the DTB pointer s-boot gave us.
 *
 * Anything that needs a value we do not have yet (FB_BASE, CHAIN_LOAD_ADDR)
 * is compiled out when that value is 0 -- see device/a50/device.conf.
 */
#include "render.h"
#include "report.h"
#include "sfr.h"

#ifndef FB_BASE
#define FB_BASE 0ull
#endif
#ifndef FB_WIDTH
#define FB_WIDTH 1080u
#endif
#ifndef FB_HEIGHT
#define FB_HEIGHT 2340u
#endif
#ifndef FB_STRIDE_BYTES
#define FB_STRIDE_BYTES (FB_WIDTH * 4u)
#endif
#ifndef FB_BGR
#define FB_BGR 0
#endif
#ifndef CHAIN_LOAD_ADDR
#define CHAIN_LOAD_ADDR 0ull
#endif
#ifndef RESET_ACTION
#define RESET_ACTION 0         /* 0 none, 1 recovery, 2 download: SW reset after RESET_WAIT_S seconds */
#endif
#ifndef RESET_WAIT_S
#define RESET_WAIT_S 25
#endif
#ifndef DECON_TRIGGER
#define DECON_TRIGGER 0        /* 1 = after drawing, request a DECON frame (see do_trigger) */
#endif
/* ramoops zones, DERIVED from module params (unverified layout): 4 x 512 KiB in 0xf9d10000+2 MiB */
#define RAMOOPS_BASE   0xf9d10000ull
#define ZONE_SIZE      0x80000u

#ifndef DIAG_DELAY_ITERS
#define DIAG_DELAY_ITERS 400000000ull
#endif

struct chain_desc {
    char magic[8];       /* "A50CHAIN", located by tools/bootimg.py */
    u32  off;            /* payload offset from start of stage0.bin */
    u32  size;           /* payload size in bytes, 0 = none         */
};
__attribute__((section(".chain"), used))
static const struct chain_desc chain_desc = { "A50CHAIN", 0, 0 };

#define RD(reg) ({ u64 _v; __asm__ volatile("mrs %0, " #reg : "=r"(_v)); _v; })

static u64 current_el(void) { return RD(CurrentEL); }

static u64 sctlr_cur(void)
{
    switch (current_el() >> 2) {
    case 2:  return RD(sctlr_el2);
    case 3:  return RD(sctlr_el3);
    default: return RD(sctlr_el1);
    }
}

static struct fb make_fb(void)
{
    struct fb f = {
        (volatile u32 *)(unsigned long)FB_BASE,
        FB_WIDTH, FB_HEIGHT, FB_STRIDE_BYTES / 4u, FB_BGR
    };
    return f;
}

static void park(void) { for (;;) __asm__ volatile("wfi"); }

static void row(const struct fb *f, u32 i, u64 v, u32 swatch)
{
    u32 y = 160 + i * 44;
    fb_rect(f, 24, y, 36, 32, swatch);
    fb_hex(f, 80, y, v, 16, 4, 0xFFFFFF);
}


/* ---- FDT walk: list /memory* and /reserved-memory subtree reg entries from the DTB s-boot gave us (x0) ----
 * Freestanding, no tables with pointers (stays position independent). Entries are drawn straight to the
 * framebuffer: swatch (green = RAM, orange = reserved), base (10 hex digits), size (8 hex digits). */
static u32 be32(const volatile u8 *p)
{
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
}

static int str_eq(const volatile u8 *a, const char *b)
{
    while (*b) { if (*a++ != (u8)*b++) return 0; }
    return *a == 0;
}

static int str_prefix(const volatile u8 *a, const char *b)
{
    while (*b) { if (*a++ != (u8)*b++) return 0; }
    return 1;
}

#define FDT_MAXLINES 22
struct fdt_stats { u32 nmem, nres, shown; u32 hit_test; };

static void fdt_entry(const struct fb *f, struct fdt_stats *st, int is_res, u64 base, u64 size, u64 t0, u64 t1)
{
    int hit = (base < t1) && (base + size > t0);
    if (is_res) st->nres++; else st->nmem++;
    if (is_res && hit) st->hit_test++;
    if (st->shown >= FDT_MAXLINES) return;
    u32 y = 910 + st->shown * 30;
    fb_rect(f, 24, y, 24, 24, is_res ? (hit ? 0xFF0000 : 0xFF8000) : 0x00C040);
    u32 x = fb_hex(f, 64, y, base, 10, 3, 0xFFFFFF);
    fb_hex(f, x + 24, y, size, 8, 3, hit ? 0xFF8080 : 0xC0C0C0);
    st->shown++;
}

static void fdt_scan(const struct fb *f, u64 dtb, struct fdt_stats *st, u64 t0, u64 t1)
{
    const volatile u8 *h = (const volatile u8 *)(unsigned long)dtb;
    if (be32(h) != 0xD00DFEEDu) return;
    u32 off_struct = be32(h + 8), off_str = be32(h + 12);
    const volatile u8 *p = h + off_struct, *strs = h + off_str;
    u8 kind[8];                 /* 0 other, 1 memory node, 2 reserved-memory, 3 inside it */
    u32 root_sc = 2;            /* root #size-cells (this DTB: 1); address cells assumed 2 */
    int depth = -1;
    for (;;) {
        u32 tok = be32(p); p += 4;
        if (tok == 1) {                                   /* BEGIN_NODE */
            const volatile u8 *name = p;
            u32 n = 0; while (name[n]) n++;
            p += (n + 1 + 3) & ~3u;
            depth++;
            u8 k = 0;
            if (depth > 0 && depth < 8) {
                u8 par = kind[depth - 1];
                if (par == 2 || par == 3) k = 3;
                else if (depth == 1 && str_prefix(name, "memory")) k = 1;
                else if (depth == 1 && str_eq(name, "reserved-memory")) k = 2;
            }
            if (depth >= 0 && depth < 8) kind[depth] = k;
        } else if (tok == 2) {                            /* END_NODE */
            depth--;
        } else if (tok == 3) {                            /* PROP */
            u32 len = be32(p), noff = be32(p + 4);
            const volatile u8 *d = p + 8;
            p += 8 + ((len + 3) & ~3u);
            if (depth == 0 && len == 4 && str_eq(strs + noff, "#size-cells")) root_sc = be32(d);
            if (depth > 0 && depth < 8 && (kind[depth] == 1 || kind[depth] == 3) && str_eq(strs + noff, "reg")) {
                u32 ent = (kind[depth] == 1) ? (root_sc == 1 ? 12 : 16) : ((len % 12 == 0) ? 12 : ((len % 16 == 0) ? 16 : 0));
                if (ent) {
                    for (u32 o = 0; o + ent <= len; o += ent) {
                        u64 base = ((u64)be32(d + o) << 32) | be32(d + o + 4);
                        u64 size = (ent == 12) ? be32(d + o + 8)
                                               : (((u64)be32(d + o + 8) << 32) | be32(d + o + 12));
                        fdt_entry(f, st, kind[depth] == 3, base, size, t0, t1);
                    }
                }
            }
        } else if (tok == 4) {
            /* NOP */
        } else {
            break;                                        /* END or garbage */
        }
        if (depth < -1) break;
    }
}

/* DRAM test window: write an address-dependent pattern, read it back. Returns mismatches; *nz = number of
 * non-zero words that were there BEFORE (a hint that something lives there). 32-bit aligned accesses only. */
static u32 ram_test(u64 base, u32 words, u32 *nz)
{
    volatile u32 *m = (volatile u32 *)(unsigned long)base;
    u32 z = 0, bad = 0;
    for (u32 i = 0; i < words; i++) if (m[i]) z++;
    for (u32 i = 0; i < words; i++) m[i] = (i * 0x9E3779B1u) ^ 0xA5A5A5A5u;
    __asm__ volatile("dsb sy" ::: "memory");
    for (u32 i = 0; i < words; i++) if (m[i] != ((i * 0x9E3779B1u) ^ 0xA5A5A5A5u)) bad++;
    *nz = z;
    return bad;
}

static void delay(u64 n);
static u32 rd32(u64 a) { return *(volatile u32 *)(unsigned long)a; }

/* Flush a report zone to DRAM (MMU/caches state is unknown). */
static void flush_range(u64 a, u64 n)
{
    for (u64 p = a & ~63ull; p < a + n; p += 64)
        __asm__ volatile("dc civac, %0" :: "r"(p) : "memory");
    __asm__ volatile("dsb sy" ::: "memory");
}

/* Mirror every report line into ALL four ramoops zone starts (dump/console/ftrace/pmsg); the zone
 * layout is derived, and round 4 showed headers can decay, so redundancy raises the odds that at
 * least one zone is accepted by the kernel.  Flush after each line so that a bus hang during the
 * next MMIO read still leaves "last progress" in RAM. */
#define NZ 4
static struct report rz[NZ] __attribute__((section(".data")));
static void rep_begin(void)
{
    for (u32 i = 0; i < NZ; i++)
        report_init(&rz[i], (volatile void *)(unsigned long)(RAMOOPS_BASE + i * (u64)ZONE_SIZE), ZONE_SIZE,
                    i == 2 ? FTRACE_SIG : PRAM_SIG);   /* zone 2 = ftrace */
}
static void rep_flush(void)
{
    for (u32 i = 0; i < NZ; i++)
        flush_range(RAMOOPS_BASE + i * (u64)ZONE_SIZE, 4096u + rz[i].len);
}
static void rep_kv(const char *n, u64 v, u32 d)
{
    for (u32 i = 0; i < NZ; i++) report_kv(&rz[i], n, v, d);
    rep_flush();
}
static void rep_str(const char *s)
{
    for (u32 i = 0; i < NZ; i++) report_str(&rz[i], s);
    rep_flush();
}

/* READ-ONLY snapshot of the display pipeline as s-boot left it. */
static void probe_display(u32 *shown_idma0)
{
    rep_str("A50S0-REPORT-BEGIN v2\n");
    rep_str("step=decon_read\n");
    rep_kv("DECON.GLOBAL_CONTROL", rd32(DECON_F_BASE + DECON_GLOBAL_CONTROL), 8);
    rep_kv("DECON.SHADOW_UPDATE_REQ", rd32(DECON_F_BASE + DECON_SHADOW_REG_UPDATE_REQ), 8);
    rep_kv("DECON.HW_SW_TRIG_CONTROL", rd32(DECON_F_BASE + DECON_HW_SW_TRIG_CONTROL), 8);
    rep_kv("DECON.HW_TE_CNT", rd32(DECON_F_BASE + DECON_HW_TE_CNT), 8);
    rep_kv("DECON.WIN0_CONTROL_0", rd32(DECON_F_BASE + DECON_WIN_CONTROL_0(0)), 8);
    rep_kv("DECON.WIN1_CONTROL_0", rd32(DECON_F_BASE + DECON_WIN_CONTROL_0(1)), 8);
    rep_kv("DECON.DATA_PATH_CONTROL_0", rd32(DECON_F_BASE + DECON_DATA_PATH_CONTROL_0), 8);
    rep_kv("DECON.DATA_PATH_CONTROL_1", rd32(DECON_F_BASE + DECON_DATA_PATH_CONTROL_1), 8);
    rep_kv("DECON.DATA_PATH_CONTROL_2", rd32(DECON_F_BASE + DECON_DATA_PATH_CONTROL_2), 8);
    rep_kv("DECON.CLOCK_CONTROL_0", rd32(DECON_F_BASE + DECON_CLOCK_CONTROL_0), 8);
    rep_kv("DECON.WIN2_CONTROL_0", rd32(DECON_F_BASE + DECON_WIN_CONTROL_0(2)), 8);
    /* is the panel TE alive?  HW_TE_CNT sampled again after a busy wait: a changed value = TE pulses arrive */
    delay(60000000ull);
    rep_kv("DECON.HW_TE_CNT_later", rd32(DECON_F_BASE + DECON_HW_TE_CNT), 8);
    rep_str("step=idma_read\n");
#define IDMA_DUMP(n, base) do { \
        rep_kv("IDMA" #n ".ENABLE", rd32((base) + IDMA_ENABLE), 8); \
        rep_kv("IDMA" #n ".SRC_SIZE", rd32((base) + IDMA_SRC_SIZE), 8); \
        rep_kv("IDMA" #n ".BASE_ADDR_Y", rd32((base) + IDMA_IN_BASE_ADDR_Y), 8); \
    } while (0)
    /* no pointer tables: they would need relocations and break position independence */
    IDMA_DUMP(0, IDMA0_BASE);
    *shown_idma0 = rd32(IDMA0_BASE + IDMA_IN_BASE_ADDR_Y);
    IDMA_DUMP(1, IDMA1_BASE);
    IDMA_DUMP(2, IDMA2_BASE);
    rep_kv("IDMA2.IRQ", rd32(IDMA2_BASE + IDMA_IRQ), 8);
    IDMA_DUMP(3, IDMA3_BASE);
}

#if DECON_TRIGGER
/* The documented per-frame sequence from cal_9610/decon_reg.c:
 *   decon_reg_update_req_global(); (wait SHADOW_REG_UPDATE_REQ clears);
 *   decon_reg_set_trigger(ENABLE) with trig_mode HW:
 *       HW_SW_TRIG_CONTROL = (old & ~(HW_TRIG_EN|HW_TRIG_MASK_DECON)) | HW_TRIG_EN
 * In HW_TRIG mode DECON then sends a frame on the panel TE edge.  Whether s-boot left DECON in
 * a state where this shows OUR buffer is UNVERIFIED -> only the trigger zip does it. */
static void do_trigger(void)
{
    rep_str("step=trigger\n");
    volatile u32 *upd = (volatile u32 *)(unsigned long)(DECON_F_BASE + DECON_SHADOW_REG_UPDATE_REQ);
    volatile u32 *trg = (volatile u32 *)(unsigned long)(DECON_F_BASE + DECON_HW_SW_TRIG_CONTROL);
    *upd = *upd | DECON_UPDATE_GLOBAL;
    for (u32 i = 0; i < 2000000u && (*upd & DECON_UPDATE_GLOBAL); i++) { }
    rep_kv("trigger.update_req_after", *upd, 8);
    *trg = (*trg & ~(DECON_HW_TRIG_EN | DECON_HW_TRIG_MASK)) | DECON_HW_TRIG_EN;
    rep_kv("trigger.HW_SW_TRIG_CONTROL_after", *trg, 8);
    rep_kv("trigger.HW_TE_CNT_after", rd32(DECON_F_BASE + DECON_HW_TE_CNT), 8);
}
#endif

static void delay(u64 n) { for (volatile u64 i = 0; i < n; i++) { } }

#if CHAIN_LOAD_ADDR
static void chain(u64 dtb, u64 pc, u32 off, u32 size)
{
    u8 *dst = (u8 *)(unsigned long)CHAIN_LOAD_ADDR;
    const volatile u8 *src = (const volatile u8 *)(unsigned long)(pc + off);
    u64 d0 = CHAIN_LOAD_ADDR, d1 = CHAIN_LOAD_ADDR + size;
    u64 s0 = pc,              s1 = pc + off + size;
    if (d0 < s1 && s0 < d1)           /* overlap with ourselves: refuse */
        return;
    if (!(((u64)(unsigned long)dst | (u64)(unsigned long)src | size) & 7)) {   /* 8-byte copy: MMU is off, every access hits DRAM */
        volatile u64 *d64 = (volatile u64 *)dst;
        const volatile u64 *s64 = (const volatile u64 *)src;
        for (u32 i = 0; i < size / 8; i++) d64[i] = s64[i];
    } else {
        for (u32 i = 0; i < size; i++) dst[i] = src[i];
    }
    for (u64 a = d0 & ~63ull; a < d1; a += 64)
        __asm__ volatile("dc civac, %0" :: "r"(a) : "memory");
    __asm__ volatile("dsb sy; ic iallu; dsb sy; isb" ::: "memory");
    ((void (*)(u64, u64, u64, u64))dst)(dtb, 0, 0, 0);
}
#endif

void stage0_main(u64 x0, u64 x1, u64 x2, u64 x3, u64 pc)
{
    u64 dtb_hdr = 0;
    /* Read the FDT header only if x0 looks like a pointer. A bad pointer
     * faults into exception_main(), which is itself diagnostic. */
    if (x0 && !(x0 & 3)) {
        volatile u32 *h = (volatile u32 *)(unsigned long)x0;
        dtb_hdr = ((u64)__builtin_bswap32(h[0]) << 32) | __builtin_bswap32(h[1]);
    }

    if (!FB_BASE)
        park();                     /* nothing to draw on, see device.conf */

    struct fb f = make_fb();
    fb_fill(&f, 0x001030);                       /* dark blue background */
    fb_rect(&f, 0,   40, 360, 60, 0xFF0000);     /* should look RED      */
    fb_rect(&f, 360, 40, 360, 60, 0x00FF00);     /* should look GREEN    */
    fb_rect(&f, 720, 40, 360, 60, 0x0000FF);     /* should look BLUE     */

    row(&f,  0, current_el(),      0xFF0000);   /* 4 = EL1, 8 = EL2      */
    row(&f,  1, pc,                0xFF8000);   /* where s-boot put us   */
    row(&f,  2, x0,                0xFFFF00);   /* DTB pointer (normally)*/
    row(&f,  3, x1,                0x80FF00);
    row(&f,  4, x2,                0x00FF00);
    row(&f,  5, x3,                0x00FF80);
    row(&f,  6, dtb_hdr,           0x00FFFF);   /* D00DFEED:totalsize    */
    row(&f,  7, RD(midr_el1),      0x0080FF);
    row(&f,  8, RD(mpidr_el1),     0x0000FF);
    row(&f,  9, RD(cntfrq_el0),    0x8000FF);   /* 0 = firmware left unset */
    row(&f, 10, sctlr_cur(),       0xFF00FF);
    row(&f, 11, RD(id_aa64mmfr0_el1), 0xFF0080);
    row(&f, 12, FB_BASE,           0x808080);   /* compiled-in FB_BASE   */

    rep_begin();
    rep_kv("el", current_el() >> 2, 1);
    rep_kv("pc", pc, 16); rep_kv("x0", x0, 16); rep_kv("dtb_hdr", dtb_hdr, 16);
    rep_kv("midr", RD(midr_el1), 16); rep_kv("mpidr", RD(mpidr_el1), 16);
    rep_kv("cntfrq", RD(cntfrq_el0), 16); rep_kv("sctlr", sctlr_cur(), 16);
    rep_kv("fb_base_compiled", FB_BASE, 16);
    u32 idma0 = 0;
    probe_display(&idma0);
    row(&f, 13, idma0, 0x40C0C0);                /* IDMA0 scan-out address */
    /* Read-only PMU probe: offsets from Samsung sec_ext.h (generic header, "must modify according to
     * SoC"), so the values read here are what verifies or refutes them for Exynos 9610. */
    rep_kv("PMU.INFORM2_0x808", rd32(0x11860000ull + 0x808), 8);
    rep_kv("PMU.INFORM3_0x80C", rd32(0x11860000ull + 0x80C), 8);
    rep_kv("PMU.PS_HOLD_0x330C", rd32(0x11860000ull + 0x330C), 8);
    row(&f, 14, rd32(0x11860000ull + 0x80C), 0xC0C040);   /* INFORM3 */
    {
        /* candidate payload window 0x90000000 .. +1 MiB; skip the DRAM test if it overlaps us */
        const u64 TEST_BASE = 0x90000000ull, TEST_LEN = 0x100000ull;
        struct fdt_stats st = {0, 0, 0, 0};
        fdt_scan(&f, x0, &st, TEST_BASE, TEST_BASE + TEST_LEN);
        row(&f, 15, ((u64)st.nmem << 32) | st.nres, 0x40FF40);        /* #RAM entries : #reserved entries */
        u32 nz = 0xFFFFFFFFu, bad = 0xFFFFFFFFu;
        if (!(pc < TEST_BASE + TEST_LEN && pc + 0x100000ull > TEST_BASE)) bad = ram_test(TEST_BASE, TEST_LEN / 4, &nz);
        row(&f, 16, ((u64)bad << 32) | nz, 0xFF4040);                 /* mismatches : non-zero words before */
        rep_kv("fdt.ram_entries", st.nmem, 8); rep_kv("fdt.reserved_entries", st.nres, 8);
        rep_kv("fdt.reserved_hits_0x90000000", st.hit_test, 8);
        rep_kv("ramtest.mismatch", bad, 8); rep_kv("ramtest.nonzero_before", nz, 8);
    }
#if DECON_TRIGGER
    do_trigger();
#else
    rep_str("trigger=not-built\n");
#endif
    rep_str("A50S0-REPORT-END\n");
    /* 12 back-to-back copies in the pmsg zone (index 3) for offline majority voting; the other zones
     * keep a single copy.  Round 9 showed ~5% of bits decay after a forced reboot. */
    report_replicate(&rz[3], 12);
    flush_range(RAMOOPS_BASE + 3 * (u64)ZONE_SIZE, ZONE_SIZE);
    /* ftrace zone (index 2) too: its header was accepted by the kernel in every run so far, the pmsg
     * header only sometimes (decay hits the signature bytes at random). */
    report_replicate(&rz[2], 16);
    flush_range(RAMOOPS_BASE + 2 * (u64)ZONE_SIZE, ZONE_SIZE);

#if RESET_ACTION
    /* Reboot-reason handoff, replicating what the Mint 4.14 kernel does (sec_reboot.c) minus
     * exynos_acpm_reboot() (not replicable here; effect of skipping UNKNOWN) and the 9610
     * reset-sequencer DFD check.  Offsets from sec_ext.h in the 9610 kernel tree; the running kernel uses
     * them on this very SoC, but whether s-boot honours them from here is UNVERIFIED. */
    {
        u64 t0, now, hz;
        __asm__ volatile("mrs %0, cntpct_el0" : "=r"(t0));
        __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz));
        if (!hz) hz = 26000000ull;
        /* countdown bar: shrinks over RESET_WAIT_S seconds so the person sees it is alive */
        for (;;) {
            __asm__ volatile("mrs %0, cntpct_el0" : "=r"(now));
            u64 el = (now - t0) / (hz / 100);            /* hundredths of a second */
            if (el >= (u64)RESET_WAIT_S * 100) break;
            u32 w = (u32)(1080u - (el * 1080u) / ((u64)RESET_WAIT_S * 100));
            fb_rect(&f, 0, 1600, 1080, 30, 0x103060);
            fb_rect(&f, 0, 1600, w, 30, 0xFFA000);
            flush_range(FB_BASE, (u64)FB_STRIDE_BYTES * 1700u);
        }
        volatile u32 *pmu = (volatile u32 *)(unsigned long)0x11860000ull;
        u32 m = pmu[0x808 / 4];
        m = (m & ~(0xFFu << 16)) | (0x4Eu << 16);       /* SEC_REBOOT_NORMAL at END_OFFSET 16 */
        pmu[0x808 / 4] = m;
        pmu[0x80C / 4] = (RESET_ACTION == 1) ? 0x12345674u : 0x12345671u;  /* RECOVERY : DOWNLOAD */
        __asm__ volatile("dsb sy" ::: "memory");
        pmu[0x400 / 4] = 1;                               /* SWRESET */
        for (;;) __asm__ volatile("wfi");
    }
#endif

#if CHAIN_LOAD_ADDR
    volatile const struct chain_desc *d = &chain_desc;
    if (d->size) {
        /* Timer based (CNTPCT, 26 MHz): the old iteration-count delay runs with the MMU and I-cache off and
         * can take minutes, which looks like a hang. */
        u64 t0, now, hz;
        __asm__ volatile("mrs %0, cntpct_el0" : "=r"(t0));
        __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz));
        if (!hz) hz = 26000000ull;
        do { __asm__ volatile("mrs %0, cntpct_el0" : "=r"(now)); } while (now - t0 < 6 * hz);
        chain(x0, pc, d->off, d->size);
        fb_rect(&f, 0, 110, 1080, 20, 0xFF0000);  /* chain refused */
    }
#else
    (void)chain_desc; (void)x1; (void)x2; (void)x3;
#endif
    park();
}

/* Called from every exception vector. idx: 0-3 cur EL SP0, 4-7 cur EL SPx,
 * 8-11 lower EL A64, 12-15 lower EL A32; (idx & 3) = sync/irq/fiq/serror. */
void exception_main(u64 idx)
{
    u64 esr, elr, far;
    switch (current_el() >> 2) {
    case 2:  esr = RD(esr_el2); elr = RD(elr_el2); far = RD(far_el2); break;
    case 3:  esr = RD(esr_el3); elr = RD(elr_el3); far = RD(far_el3); break;
    default: esr = RD(esr_el1); elr = RD(elr_el1); far = RD(far_el1); break;
    }
    if (!FB_BASE)
        park();
    struct fb f = make_fb();
    fb_fill(&f, 0x700000);                       /* red screen = exception */
    row(&f, 0, idx, 0xFFFFFF);
    row(&f, 1, esr, 0xFFFF00);                   /* ESR: EC = bits 31:26   */
    row(&f, 2, elr, 0x00FFFF);                   /* faulting PC            */
    row(&f, 3, far, 0xFF00FF);                   /* faulting address       */
    park();
}

/* Compilers may emit these even with -ffreestanding. */
void *memcpy(void *d, const void *s, unsigned long n)
{
    volatile u8 *dd = d; const volatile u8 *ss = s;
    while (n--) *dd++ = *ss++;
    return d;
}
void *memset(void *d, int c, unsigned long n)
{
    volatile u8 *dd = d;
    while (n--) *dd++ = (u8)c;
    return d;
}
