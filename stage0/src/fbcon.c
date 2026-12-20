#include "fbcon.h"

void fbcon_init(struct fbcon *c, const struct fb *f, u32 x0, u32 y0, u32 scale, u32 fg, u32 bg)
{
    c->f = *f; c->scale = scale; c->fg = fg; c->bg = bg; c->x0 = x0; c->y0 = y0;
    c->cols = (f->width  > x0) ? (f->width  - x0) / (8u * scale)  : 0;
    c->rows = (f->height > y0) ? (f->height - y0) / (16u * scale) : 0;
    c->cx = c->cy = 0;
}

static void newline(struct fbcon *c)
{
    c->cx = 0;
    if (++c->cy >= c->rows) {                          /* full: clear the text area, start at the top */
        fb_rect(&c->f, c->x0, c->y0, c->cols * 8u * c->scale, c->rows * 16u * c->scale, c->bg);
        c->cy = 0;
    }
}

void fbcon_putc(struct fbcon *c, char ch)
{
    if (!c->cols || !c->rows) return;
    if (ch == '\r') return;
    if (ch == '\n') { newline(c); return; }
    if (ch == '\t') { for (int i = 0; i < 4; i++) fbcon_putc(c, ' '); return; }
    if (c->cx >= c->cols) newline(c);
    u32 px = c->x0 + c->cx * 8u * c->scale, py = c->y0 + c->cy * 16u * c->scale;
    fb_rect(&c->f, px, py, 8u * c->scale, 16u * c->scale, c->bg);
    fb_char(&c->f, px, py, ch, c->scale, c->fg);
    c->cx++;
}

void fbcon_puts(struct fbcon *c, const char *s) { for (; *s; s++) fbcon_putc(c, *s); }

void fbcon_hex(struct fbcon *c, u64 v, u32 digits)
{
    for (u32 i = digits; i > 0; i--) {
        u32 n = (u32)(v >> ((i - 1) * 4)) & 0xF;
        fbcon_putc(c, (char)(n < 10 ? '0' + n : 'A' + n - 10));
    }
}
