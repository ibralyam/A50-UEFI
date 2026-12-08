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
        report_init(&rz[i], (volatile void *)(unsigned long)(RAMOOPS_BASE + i * (u64)ZONE_SIZE), ZONE_SIZE);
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
    for (u32 i = 0; i < size; i++) dst[i] = src[i];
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
#if DECON_TRIGGER
    do_trigger();
#else
    rep_str("trigger=not-built\n");
#endif
    rep_str("A50S0-REPORT-END\n");

#if CHAIN_LOAD_ADDR
    volatile const struct chain_desc *d = &chain_desc;
    if (d->size) {
        delay(DIAG_DELAY_ITERS);
        chain(x0, pc, d->off, d->size);
        fb_rect(&f, 0, 110, 1080, 20, 0xFF0000);  /* chain refused */
    }
#else
    (void)chain_desc; (void)x1; (void)x2; (void)x3; (void)delay;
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
