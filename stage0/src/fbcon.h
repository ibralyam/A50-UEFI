/* Minimal text console on a linear framebuffer: fixed 8x16 glyphs, wraps lines, clears and restarts at the
 * top when the screen is full. No hardware access, no libc: shared by stage0, the test payload and (later)
 * the EDK2 SerialPortLib shim. */
#ifndef A50_FBCON_H
#define A50_FBCON_H
#include "render.h"

struct fbcon {
    struct fb f;
    u32 scale, fg, bg;
    u32 cols, rows, cx, cy;     /* cursor in character cells */
    u32 x0, y0;                 /* pixel origin of cell (0,0) */
};

void fbcon_init(struct fbcon *c, const struct fb *f, u32 x0, u32 y0, u32 scale, u32 fg, u32 bg);
void fbcon_putc(struct fbcon *c, char ch);          /* '\n' = new line, '\r' ignored, '\t' = 4 spaces */
void fbcon_puts(struct fbcon *c, const char *s);
void fbcon_hex(struct fbcon *c, u64 v, u32 digits);
#endif
