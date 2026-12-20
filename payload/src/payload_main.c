/* Chain-load test payload: proves stage0 can copy and run a second image at CHAIN_LOAD_ADDR.
 * Draws a GREEN screen with marker rows, counts down ~10 s, then asks s-boot for recovery (same
 * mechanism as stage0 v4, verified on device).  Nothing here is board-specific beyond FB_BASE and PMU. */
#include "../../stage0/src/render.h"

#ifndef FB_BASE
#error FB_BASE required
#endif

static u64 rd(void) { u64 v; __asm__ volatile("mrs %0, cntpct_el0" : "=r"(v)); return v; }

static void row(const struct fb *f, u32 i, u64 v, u32 swatch)
{
    u32 y = 160 + i * 44;
    fb_rect(f, 24, y, 36, 32, swatch);
    fb_hex(f, 80, y, v, 16, 4, 0xFFFFFF);
}

void payload_main(u64 dtb, u64 self)
{
    struct fb f = { (volatile u32 *)(unsigned long)FB_BASE, FB_WIDTH, FB_HEIGHT, FB_STRIDE_BYTES / 4u, FB_BGR };
    u64 el; __asm__ volatile("mrs %0, CurrentEL" : "=r"(el));
    fb_fill(&f, 0x006020);                              /* green background: unmistakably not stage0 */
    fb_rect(&f, 0, 40, 1080, 60, 0x00FF00);
    row(&f, 0, 0xC0DEC0DE00000001ull, 0x00FF00);        /* "payload alive" marker */
    row(&f, 1, self, 0xFFFF00);                         /* where we actually run: expect CHAIN_LOAD_ADDR */
    row(&f, 2, dtb, 0x00FFFF);                          /* DTB passed through */
    row(&f, 3, el, 0xFF0000);
    u64 hz; __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz));
    if (!hz) hz = 26000000ull;
    u64 t0 = rd();
    for (;;) {
        u64 el_cs = (rd() - t0) / (hz / 100);
        if (el_cs >= 1000) break;
        fb_rect(&f, 0, 1600, 1080, 30, 0x103060);
        fb_rect(&f, 0, 1600, (u32)(1080u - (el_cs * 1080u) / 1000u), 30, 0xFFA000);
    }
    volatile u32 *pmu = (volatile u32 *)(unsigned long)0x11860000ull;
    u32 m = pmu[0x808 / 4];
    pmu[0x808 / 4] = (m & ~(0xFFu << 16)) | (0x4Eu << 16);
    pmu[0x80C / 4] = 0x12345674u;                       /* SEC_RESET_REASON_RECOVERY */
    __asm__ volatile("dsb sy" ::: "memory");
    pmu[0x400 / 4] = 1;                                 /* SWRESET */
    for (;;) __asm__ volatile("wfi");
}
