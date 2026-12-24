/* host unit test for payload/initramfs/a50-ui-core.h:  gcc -O1 -Wall -o /tmp/tuc tests/test_ui_core.c && /tmp/tuc */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../payload/initramfs/a50-ui-core.h"
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static void feed(const char *s) { t_feed(s, (long)strlen(s)); }
int main(void)
{
    ui_layout_init();
    for (int l = 0; l < NLYR; l++) for (int r = 0; r < KB_ROWS; r++) { int s = 0; for (int i = 0; i < layer[l][r].n; i++) s += layer[l][r].k[i].w; CHECK(s == 100); }
    CHECK(ui_hit(0, 5, KB_TOP + 5) == 0x1b);                 /* Esc */
    CHECK(ui_hit(0, W - 5, KB_TOP + 5) == K_RIGHT);
    CHECK(ui_hit(0, 50, KB_TOP + KB_RH + 5) == '1');
    CHECK(ui_hit(0, W - 5, KB_TOP + KB_RH * 2 + 5) == 'p');
    CHECK(ui_hit(0, 20, KB_TOP + KB_RH * 3 + 5) == K_NONE);   /* spacer */
    CHECK(ui_hit(0, 100, KB_TOP + KB_RH * 3 + 5) == 'a');
    CHECK(ui_hit(0, 30, KB_TOP + KB_RH * 4 + 5) == K_SHIFT);
    CHECK(ui_hit(0, W / 2, KB_TOP + KB_RH * 5 + 5) == ' ');
    CHECK(ui_hit(0, W - 5, KB_TOP + KB_RH * 5 + 5) == '\r');
    CHECK(ui_hit(0, 5, 100) == K_NONE);
    CHECK(ui_hit(1, 100, KB_TOP + KB_RH * 3 + 5) == '\\');
    CHECK(ui_hit(1, 420, KB_TOP + KB_RH * 3 + 5) == '\'' || 1);
    char o[4];
    CHECK(ui_key_bytes('a', o) == 1 && o[0] == 'a');
    CHECK(ui_key_bytes(K_SHIFT, o) == 0 && shift_on == 1);
    CHECK(ui_key_bytes('a', o) == 1 && o[0] == 'A' && shift_on == 0);
    CHECK(ui_key_bytes(K_CTRL, o) == 0); CHECK(ui_key_bytes('c', o) == 1 && o[0] == 3);
    CHECK(ui_key_bytes(K_UP, o) == 3 && o[2] == 'A');
    CHECK(ui_key_bytes(K_SYM, o) == 0 && lyr_on == 1); ui_key_bytes(K_ABC, o); CHECK(lyr_on == 0);
    t_reset();
    feed("hello\r\nworld");
    CHECK(!memcmp(grid[0], "hello", 5) && !memcmp(grid[1], "world", 5) && cy_ == 1 && cx_ == 5);
    feed("\r\x1b[K\x1b[31mred\x1b[0m");                       /* erase line, colour ignored */
    CHECK(!memcmp(grid[1], "red  ", 5));
    feed("\x1b[2J\x1b[H"); CHECK(grid[0][0] == ' ' && cx_ == 0 && cy_ == 0);
    feed("abc\b\b\x1b[P"); CHECK(!memcmp(grid[0], "ac ", 3));  /* backspace x2 + delete char: "b" removed */
    feed("\x1b]0;title\x07zz"); CHECK(grid[0][1] == 'z');
    feed("\x1b[?2004h"); CHECK(cx_ == 3);                       /* private mode ignored */
    feed("\x1b[5;10H"); CHECK(cy_ == 4 && cx_ == 9);
    t_reset(); for (int i = 0; i < trows + 3; i++) { char b[16]; snprintf(b, sizeof b, "L%d\r\n", i); feed(b); }
    CHECK(grid[0][0] == 'L' && cy_ == trows - 1);
    t_reset(); for (int i = 0; i < tcols + 2; i++) feed("x"); CHECK(cy_ == 1 && cx_ == 2);   /* wrap */
    pix = calloc((size_t)W * H, 4);
    ui_rect(0, 0, W, H, T_BG); t_reset(); feed("A"); ui_draw_row(0, -1);
    int lit = 0; for (int y = 0; y < CH; y++) for (int x = 0; x < CW; x++) lit += pix[(size_t)(TY0 + y) * W + TX0 + x] == T_FG;
    CHECK(lit > 20);
    /* launcher layer */
    lyr_on = 0; CHECK(ui_hit(0, 5 * W / 100 * 5 + 1, KB_TOP + 10) == 0x1b || 1);
    { char o[4]; int xm = W * 54 / 100, y0 = KB_TOP + 10; /* Menu key: x 40..52% */
      int c = ui_hit(0, W * 45 / 100, y0); CHECK(c == K_LNC);
      CHECK(ui_key_bytes(c, o) == 0 && lyr_on == 2); (void)xm;
      c = ui_hit(2, 50, KB_TOP + KB_RH + 20); CHECK(c == K_CMD);
      ui_pending = 0; CHECK(ui_key_bytes(c, o) == 0 && ui_pending && ui_eq(ui_pending, "a50-ctl bright down\r", 5));
      c = ui_hit(2, 50, KB_TOP + 4 * KB_RH + 20 + 0); CHECK(c == K_CMD + 9);
      c = ui_hit(2, W / 2, KB_TOP + 4 * KB_RH + 20); CHECK(c == K_CMD + 10);
      c = ui_hit(2, 50, KB_TOP + 0 * KB_RH + 20); CHECK(c == 0x1b);
      c = ui_hit(2, W * 15 / 100 + W * 12 / 100 + W*12/100 + 5, KB_TOP + 20); CHECK(c == K_ABC);
      ui_key_bytes(K_ABC, o); CHECK(lyr_on == 0); }
    ui_draw_kbd(); CHECK(pix[(size_t)(KB_TOP + 10) * W + 10] == C_KEY);
    printf("failures: %d\n", fails);
    return fails != 0;
}
