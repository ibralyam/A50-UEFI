#include "render.h"
#include "font8x16.h"

/* 8x8 font, LSB = leftmost pixel. Rows top to bottom. Index: 0-9, A-F, ':' */
static const u8 font[17][8] = {
    {0x3E,0x63,0x73,0x7B,0x6F,0x67,0x3E,0x00}, /* 0 */
    {0x0C,0x0E,0x0C,0x0C,0x0C,0x0C,0x3F,0x00}, /* 1 */
    {0x1E,0x33,0x30,0x1C,0x06,0x33,0x3F,0x00}, /* 2 */
    {0x1E,0x33,0x30,0x1C,0x30,0x33,0x1E,0x00}, /* 3 */
    {0x38,0x3C,0x36,0x33,0x7F,0x30,0x78,0x00}, /* 4 */
    {0x3F,0x03,0x1F,0x30,0x30,0x33,0x1E,0x00}, /* 5 */
    {0x1C,0x06,0x03,0x1F,0x33,0x33,0x1E,0x00}, /* 6 */
    {0x3F,0x33,0x30,0x18,0x0C,0x0C,0x0C,0x00}, /* 7 */
    {0x1E,0x33,0x33,0x1E,0x33,0x33,0x1E,0x00}, /* 8 */
    {0x1E,0x33,0x33,0x3E,0x30,0x18,0x0E,0x00}, /* 9 */
    {0x0C,0x1E,0x33,0x33,0x3F,0x33,0x33,0x00}, /* A */
    {0x3F,0x66,0x66,0x3E,0x66,0x66,0x3F,0x00}, /* B */
    {0x3C,0x66,0x03,0x03,0x03,0x66,0x3C,0x00}, /* C */
    {0x1F,0x36,0x66,0x66,0x66,0x36,0x1F,0x00}, /* D */
    {0x7F,0x46,0x16,0x1E,0x16,0x46,0x7F,0x00}, /* E */
    {0x7F,0x46,0x16,0x1E,0x16,0x06,0x0F,0x00}, /* F */
    {0x00,0x0C,0x0C,0x00,0x0C,0x0C,0x00,0x00}, /* : */
};

u32 fb_color(const struct fb *f, u32 rgb)
{
    if (!f->bgr)
        return rgb & 0x00FFFFFFu;
    return ((rgb & 0xFFu) << 16) | (rgb & 0xFF00u) | ((rgb >> 16) & 0xFFu);
}

void fb_rect(const struct fb *f, u32 x, u32 y, u32 w, u32 h, u32 rgb)
{
    u32 px = fb_color(f, rgb);
    for (u32 j = 0; j < h; j++) {
        if (y + j >= f->height) break;
        volatile u32 *row = f->base + (u64)(y + j) * f->stride_px;
        for (u32 i = 0; i < w; i++) {
            if (x + i >= f->width) break;
            row[x + i] = px;
        }
    }
}

void fb_fill(const struct fb *f, u32 rgb)
{
    fb_rect(f, 0, 0, f->width, f->height, rgb);
}

void fb_glyph(const struct fb *f, u32 x, u32 y, u32 ch, u32 scale, u32 rgb)
{
    if (ch > 16) return;
    for (u32 r = 0; r < 8; r++)
        for (u32 c = 0; c < 8; c++)
            if (font[ch][r] & (1u << c))
                fb_rect(f, x + c * scale, y + r * scale, scale, scale, rgb);
}

u32 fb_hex(const struct fb *f, u32 x, u32 y, u64 v, u32 digits, u32 scale, u32 rgb)
{
    for (u32 i = 0; i < digits; i++) {
        u32 shift = (digits - 1 - i) * 4;
        u32 nib = shift >= 64 ? 0 : (u32)((v >> shift) & 0xF);
        fb_glyph(f, x, y, nib, scale, rgb);
        x += 8 * scale;
    }
    return x;
}

u32 fb_char(const struct fb *f, u32 x, u32 y, char ch, u32 scale, u32 rgb)
{
    unsigned c = (unsigned char)ch;
    if (c < 0x20 || c > 0x7E) c = '?';
    const unsigned char *g = font8x16[c - 0x20];
    for (u32 row = 0; row < 16; row++)
        for (u32 col = 0; col < 8; col++)
            if (g[row] & (0x80u >> col))
                fb_rect(f, x + col * scale, y + row * scale, scale, scale, rgb);
    return x + 8 * scale;
}

u32 fb_text(const struct fb *f, u32 x, u32 y, const char *s, u32 scale, u32 rgb)
{
    u32 cx = x;
    for (; *s; s++) {
        if (*s == '\n') { cx = x; y += 16 * scale; continue; }
        cx = fb_char(f, cx, y, *s, scale, rgb);
    }
    return y;
}
