/* Pure drawing helpers: no hardware access, no libc. Built both freestanding
 * (for the payload) and on the host (for stage0/test/render_test.c). */
#ifndef A50_RENDER_H
#define A50_RENDER_H

typedef unsigned char      u8;
typedef unsigned int       u32;
typedef unsigned long long u64;

struct fb {
    volatile u32 *base;    /* pixel memory (32 bit/pixel)            */
    u32 width, height;     /* in pixels                              */
    u32 stride_px;         /* stride in PIXELS (bytes / 4)           */
    int bgr;               /* 1: swap R/B (xbgr8888)                 */
};

u32  fb_color(const struct fb *f, u32 rgb);               /* 0xRRGGBB -> pixel */
void fb_fill(const struct fb *f, u32 rgb);
void fb_rect(const struct fb *f, u32 x, u32 y, u32 w, u32 h, u32 rgb);
/* 8x8 glyph from the hex font, scaled. ch: 0..15 = '0'..'F', 16 = ':' */
void fb_glyph(const struct fb *f, u32 x, u32 y, u32 ch, u32 scale, u32 rgb);
/* Draw `digits` hex digits of v, most significant first. Returns x after. */
u32  fb_hex(const struct fb *f, u32 x, u32 y, u64 v, u32 digits, u32 scale, u32 rgb);

/* Printable ASCII (0x20..0x7E) 8x16 glyph, scaled. Returns x after the glyph. Other chars draw as '?'. */
u32  fb_char(const struct fb *f, u32 x, u32 y, char c, u32 scale, u32 rgb);
/* Draw a NUL-terminated string; '\n' moves to the next line (16*scale px) at the original x. Returns final y. */
u32  fb_text(const struct fb *f, u32 x, u32 y, const char *s, u32 scale, u32 rgb);

#endif
