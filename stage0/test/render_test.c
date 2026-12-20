/* Host test: render hex digits into a RAM buffer and compare with ASCII art.
 * Build/run:  make -C stage0 test */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/render.h"

#define W 80
#define H 8

static int check(const char *name, int ok)
{
    printf("%-40s %s\n", name, ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}

int main(void)
{
    static u32 buf[W * H];
    struct fb f = { buf, W, H, W, 0 };
    int fails = 0;

    /* 1. glyph '0' at scale 1 must match the known bitmap rows */
    fb_fill(&f, 0);
    fb_hex(&f, 0, 0, 0x0, 1, 1, 0xFFFFFF);
    const char *expect0[8] = {
        ".#####..", "##...##.", "##..###.", "##.####.",
        "####.##.", "###..##.", ".#####..", "........" };
    int ok = 1;
    for (int r = 0; r < 8; r++)
        for (int c = 0; c < 8; c++) {
            int on = buf[r * W + c] != 0;
            if (on != (expect0[r][c] == '#')) ok = 0;
        }
    fails += check("glyph 0 bitmap", ok);

    /* 2. DEADBEEF must light pixels in all 8 digit cells */
    fb_fill(&f, 0);
    fb_hex(&f, 0, 0, 0xDEADBEEFull, 8, 1, 0xFFFFFF);
    ok = 1;
    for (int d = 0; d < 8; d++) {
        int lit = 0;
        for (int r = 0; r < 8; r++)
            for (int c = 0; c < 8; c++)
                lit |= buf[r * W + d * 8 + c] != 0;
        ok &= lit;
    }
    fails += check("DEADBEEF lights 8 cells", ok);
    for (int r = 0; r < 8; r++) {
        for (int c = 0; c < 64; c++) putchar(buf[r * W + c] ? '#' : '.');
        putchar('\n');
    }

    /* 3. colour swap */
    struct fb g = { buf, W, H, W, 1 };
    fails += check("bgr swap 0x112233 -> 0x332211",
                   fb_color(&g, 0x112233) == 0x332211);
    fails += check("rgb passthrough", fb_color(&f, 0x112233) == 0x112233);

    /* 4. clipping must not write outside the buffer */
    memset(buf, 0, sizeof buf);
    fb_rect(&f, W - 2, H - 2, 50, 50, 0xFFFFFF);
    int n = 0;
    for (int i = 0; i < W * H; i++) n += buf[i] != 0;
    fails += check("clip to 2x2 corner", n == 4);

    /* 5. stride != width */
    static u32 buf2[100 * H];
    struct fb s = { buf2, 10, H, 100, 0 };
    fb_rect(&s, 0, 1, 1, 1, 0xFFFFFF);
    fails += check("stride honoured", buf2[100] != 0 && buf2[10] == 0);

    /* 6. text, on a taller 80x48 buffer */
    enum { TW = 80, TH = 48 };
    static u32 tb[TW * TH];
    struct fb t = { tb, TW, TH, TW, 0 };
    memset(tb, 0, sizeof tb);
    fb_char(&t, 8, 8, 'A', 1, 0xFFFFFF);
    int inside = 0, outside = 0;
    for (int y = 0; y < TH; y++)
        for (int x = 0; x < TW; x++)
            if (tb[y * TW + x]) { if (x >= 8 && x < 16 && y >= 8 && y < 24) inside++; else outside++; }
    fails += check("fb_char 'A' only in its cell", inside > 10 && outside == 0);
    memset(tb, 0, sizeof tb);
    u32 ly = fb_text(&t, 4, 4, "AB\nAB", 1, 0xFFFFFF);
    int second_line = 0;
    for (int y = 20; y < 36; y++) for (int x = 4; x < 20; x++) second_line += tb[y * TW + x] != 0;
    fails += check("fb_text newline -> next row", ly == 20 && second_line > 20);
    memset(tb, 0, sizeof tb);
    fb_char(&t, 0, 0, '\x01', 1, 0xFFFFFF);          /* unprintable draws '?' */
    int q = 0; for (int i = 0; i < TW * TH; i++) q += tb[i] != 0;
    fails += check("unprintable -> '?'", q > 5);

    return fails ? 1 : 0;
}
