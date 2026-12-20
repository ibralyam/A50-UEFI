#include <stdio.h>
#include <string.h>
#include "../src/fbcon.h"
#define TW 160
#define TH 64
static u32 buf[TW * TH];
static int check(const char *n, int ok) { printf("%-40s %s\n", n, ok ? "ok" : "FAIL"); return !ok; }
static int lit(int x0, int y0, int w, int h) { int n = 0; for (int y = y0; y < y0 + h; y++) for (int x = x0; x < x0 + w; x++) n += buf[y * TW + x] != 0xFF0000 && buf[y * TW + x] != 0; return n; }
int main(void)
{
    int fails = 0;
    struct fb f = { buf, TW, TH, TW, 0 };
    struct fbcon c; fbcon_init(&c, &f, 0, 0, 1, 0xFFFFFF, 0x000000);
    fails += check("geometry 20 cols x 4 rows", c.cols == 20 && c.rows == 4);
    fbcon_puts(&c, "AB\nC");
    fails += check("cursor after AB\\nC", c.cx == 1 && c.cy == 1);
    fails += check("line 1 has pixels", lit(0, 0, 16, 16) > 10);
    fails += check("line 2 has pixels", lit(0, 16, 8, 16) > 5);
    fbcon_puts(&c, "\n\n\n");                          /* 4th newline wraps: screen clears */
    fails += check("wrap clears screen, cursor at top", c.cy == 0 && lit(0, 0, TW, TH) == 0);
    for (int i = 0; i < 25; i++) fbcon_putc(&c, 'x');   /* more than 20 columns wraps to next line */
    fails += check("long line wraps", c.cy == 1 && c.cx == 5);
    fbcon_init(&c, &f, 0, 0, 1, 0xFFFFFF, 0); memset(buf, 0, sizeof buf);
    fbcon_hex(&c, 0xA50, 4);
    fails += check("hex 4 digits -> 4 cells", c.cx == 4);
    struct fbcon z; struct fb tiny = { buf, 4, 4, 4, 0 };
    fbcon_init(&z, &tiny, 0, 0, 1, 1, 0); fbcon_puts(&z, "abc");
    fails += check("too small screen: no crash", z.cols == 0);
    return fails;
}
