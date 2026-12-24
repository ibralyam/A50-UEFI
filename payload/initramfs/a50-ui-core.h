/* a50-ui-core.h: syscall-free logic of a50-ui (terminal emulator, keyboard layout, rendering). Unit-tested on the host:
 * tests/test_ui_core.c. Everything here works on memory only. */
#ifndef A50_UI_CORE_H
#define A50_UI_CORE_H
#include "../../stage0/src/font8x16.h"
typedef unsigned int u32;
typedef unsigned long u64;

#define W 1080
#define H 2340
#define SC 2                         /* terminal font scale: cell 16x32 */
#define CW (8 * SC)
#define CH (16 * SC)
#define TX0 24                       /* terminal origin */
#define TY0 24
#define COLS ((W - 2 * TX0) / CW)    /* 64 */
#define KB_TOP 1540                  /* keyboard area */
#define KB_ROWS 6
#define KB_RH 130
#define ROWS ((KB_TOP - 16 - TY0) / CH)   /* 46 */
#define MAXC 80
#define MAXR 64

enum { K_NONE = 0, K_SHIFT = 0x101, K_CTRL, K_SYM, K_ABC, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_LNC, K_CMD = 0x120 };
struct key { char lab[6]; int code; int w; };
struct krow { struct key k[12]; int n; };
#define NLYR 3
static struct krow layer[NLYR][KB_ROWS];

static const char *spec[NLYR][KB_ROWS] = {
    { "Esc10 Tab10 Ctl10 Sym10 Lnc12 Lt12 Dn12 Up12 Rt12", "1 2 3 4 5 6 7 8 9 0", "q w e r t y u i o p",
      "_5 a s d f g h j k l _5", "Shf15 z x c v b n m Bs15", "- / Spc40 . Ent30" },
    { "Esc10 Tab10 Ctl10 Abc10 Lnc12 Lt12 Dn12 Up12 Rt12", "! @ # $ % ^ & * ( )", "` ~ - _ = + [ ] { }",
      "_5 \\ | ; : ' \" , . ? _5", "< > / _30 Bs40", "- / Spc40 . Ent30" },
    { "Esc12 Tab12 Ctl12 Abc12 Lt13 Dn13 Up13 Rt13", "Bri-33 Bri+33 Beep34", "Batt33 IP33 Cpu34",
      "Clr33 Mem33 Ping34", "Sus33 Reb33 _34", "_30 Spc40 Ent30" },
};
/* launcher commands (layer 2). Commands ending in \r run at once; others wait for Ent. */
static const char *ui_cmds[] = {
    "a50-ctl bright down\r", "a50-ctl bright up\r", "a50-ctl beep\r", "a50-ctl batt\r",
    "ip -4 -br addr\r", "a50-ctl cpu\r", "clear\r", "cat /proc/loadavg /proc/uptime; head -3 /proc/meminfo\r",
    "ping -c 2 1.1.1.1\r", "a50-ctl suspend 15\r", "sync; echo b > /proc/sysrq-trigger"
};
static const char *ui_pending;

static int ui_eq(const char *a, const char *b, int n) { for (int i = 0; i < n; i++) if (a[i] != b[i]) return 0; return 1; }
static int ui_isdig(char c) { return c >= '0' && c <= '9'; }
static void ui_setkey(struct key *k, const char *tok, int len)
{
    for (int i = 0; i < 6; i++) k->lab[i] = 0;
    k->code = K_NONE; k->w = 10;
    if (len == 1) { k->lab[0] = tok[0]; k->code = (unsigned char)tok[0]; return; }
    if (tok[0] == '_') { int w = 0; for (int i = 1; i < len; i++) w = w * 10 + (tok[i] - '0'); k->w = w; return; }
    int nl = 0; while (nl < len && !ui_isdig(tok[nl])) nl++;
    int w = 0; for (int i = nl; i < len; i++) w = w * 10 + (tok[i] - '0');
    k->w = w;
#define NAME(s, l, c) if (nl == (int)sizeof(s) - 1 && ui_eq(tok, s, nl)) { for (int q = 0; q < (int)sizeof(l); q++) k->lab[q] = l[q]; k->code = c; return; }
    NAME("Esc", "Esc", 0x1b) NAME("Tab", "Tab", '\t') NAME("Ctl", "Ctl", K_CTRL) NAME("Sym", "Sym", K_SYM)
    NAME("Abc", "ABC", K_ABC) NAME("Lt", "<-", K_LEFT) NAME("Dn", "v", K_DOWN) NAME("Up", "^", K_UP)
    NAME("Rt", "->", K_RIGHT) NAME("Shf", "Shf", K_SHIFT) NAME("Bs", "BS", 0x7f) NAME("Spc", "space", ' ')
    NAME("Ent", "Ent", '\r')
    NAME("Lnc", "Menu", K_LNC)
    NAME("Bri-", "Bri-", K_CMD + 0) NAME("Bri+", "Bri+", K_CMD + 1) NAME("Beep", "Beep", K_CMD + 2) NAME("Batt", "Batt", K_CMD + 3)
    NAME("IP", "IP", K_CMD + 4) NAME("Cpu", "Cpu", K_CMD + 5) NAME("Clr", "Clr", K_CMD + 6) NAME("Mem", "Mem", K_CMD + 7)
    NAME("Ping", "Ping", K_CMD + 8) NAME("Sus", "Sus", K_CMD + 9) NAME("Reb", "Reb!", K_CMD + 10)
#undef NAME
}
static void ui_layout_init(void)
{
    for (int l = 0; l < NLYR; l++)
        for (int r = 0; r < KB_ROWS; r++) {
            const char *s = spec[l][r]; struct krow *kr = &layer[l][r]; kr->n = 0;
            while (*s) {
                while (*s == ' ') s++;
                const char *t = s; while (*s && *s != ' ') s++;
                if (s > t && kr->n < 12) ui_setkey(&kr->k[kr->n++], t, (int)(s - t));
            }
        }
}
/* returns key code at (x,y) or K_NONE; *lab receives nothing (code only) */
static int ui_hit(int lyr, int x, int y)
{
    if (y < KB_TOP || x < 0 || x >= W) return K_NONE;
    int r = (y - KB_TOP) / KB_RH; if (r >= KB_ROWS) return K_NONE;
    int acc = 0; struct krow *kr = &layer[lyr][r];
    for (int i = 0; i < kr->n; i++) {
        int x0 = acc * W / 100; acc += kr->k[i].w; int x1 = acc * W / 100;
        if (x >= x0 && x < x1) return kr->k[i].code;
    }
    return K_NONE;
}

/* ---- pixels ---- */
static u32 *pix;                     /* W*H ARGB buffer, set by the caller */
static u32 ui_rgb(u32 r, u32 g, u32 b) { return 0xFF000000u | (r << 16) | (g << 8) | b; }
static void ui_rect(int x0, int y0, int x1, int y1, u32 c)
{
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W) x1 = W; if (y1 > H) y1 = H;
    for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) pix[(u64)y * W + x] = c;
}
static void ui_glyph(int x0, int y0, int s, unsigned ch, u32 fg, u32 bg)
{
    const unsigned char *g = (ch >= 0x20 && ch <= 0x7e) ? font8x16[ch - 0x20] : font8x16[0];
    for (int y = 0; y < 16 * s; y++) {
        u32 *p = pix + (u64)(y0 + y) * W + x0;
        for (int x = 0; x < 8 * s; x++) p[x] = (g[y / s] & (0x80 >> (x / s))) ? fg : bg;
    }
}
static void ui_text_c(int cx, int cy, int s, const char *t, u32 fg, u32 bg)   /* centred at cx,cy */
{
    int n = 0; while (t[n]) n++;
    int x = cx - n * 8 * s / 2, y = cy - 16 * s / 2;
    for (int i = 0; i < n; i++) ui_glyph(x + i * 8 * s, y, s, (unsigned char)t[i], fg, bg);
}

/* ---- keyboard drawing ---- */
static int shift_on, ctrl_on, lyr_on;
#define C_BG ui_rgb(20, 24, 30)
#define C_KEY ui_rgb(58, 70, 86)
#define C_MOD ui_rgb(46, 125, 50)
#define C_TXT ui_rgb(255, 255, 255)
static void ui_draw_kbd(void)
{
    ui_rect(0, KB_TOP - 8, W, H, C_BG);
    for (int r = 0; r < KB_ROWS; r++) {
        struct krow *kr = &layer[lyr_on][r]; int acc = 0;
        for (int i = 0; i < kr->n; i++) {
            struct key *k = &kr->k[i];
            int x0 = acc * W / 100; acc += k->w; int x1 = acc * W / 100;
            if (k->code == K_NONE) continue;
            int y0 = KB_TOP + r * KB_RH;
            u32 bg = ((k->code == K_SHIFT && shift_on) || (k->code == K_CTRL && ctrl_on)) ? C_MOD : C_KEY;
            ui_rect(x0 + 4, y0 + 4, x1 - 4, y0 + KB_RH - 4, bg);
            char lab[6]; for (int j = 0; j < 6; j++) lab[j] = k->lab[j];
            if (shift_on && lab[0] >= 'a' && lab[0] <= 'z' && !lab[1]) lab[0] -= 32;
            ui_text_c((x0 + x1) / 2, y0 + KB_RH / 2, 3, lab, C_TXT, bg);
        }
    }
}
/* bytes to send for a key press; returns count (0 = key handled internally, state changed) */
static int ui_key_bytes(int code, char *out)
{
    if (code == K_SHIFT) { shift_on = !shift_on; return 0; }
    if (code == K_CTRL) { ctrl_on = !ctrl_on; return 0; }
    if (code == K_SYM) { lyr_on = 1; return 0; }
    if (code == K_ABC) { lyr_on = 0; return 0; }
    if (code == K_LNC) { lyr_on = 2; return 0; }
    if (code >= K_CMD && code < K_CMD + 11) { ui_pending = ui_cmds[code - K_CMD]; return 0; }
    if (code >= K_UP && code <= K_RIGHT) {
        out[0] = 0x1b; out[1] = '['; out[2] = code == K_UP ? 'A' : code == K_DOWN ? 'B' : code == K_RIGHT ? 'C' : 'D'; return 3;
    }
    if (code <= 0) return 0;
    int c = code;
    if (shift_on && c >= 'a' && c <= 'z') c -= 32;
    if (ctrl_on && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'))) c &= 0x1f;
    else if (ctrl_on && c >= '[' && c <= '_') c &= 0x1f;
    shift_on = 0; ctrl_on = 0;
    out[0] = (char)c; return 1;
}

/* ---- terminal emulator (VT100 subset) ---- */
static char grid[MAXR][MAXC];
static int cx_, cy_, tcols = COLS, trows = ROWS;
static unsigned char rdirty[MAXR];
static int st, par[4], npar, qmark;
static void t_clearrow(int r, int a, int b) { for (int c = a; c < b; c++) grid[r][c] = ' '; rdirty[r] = 1; }
static void t_reset(void) { for (int r = 0; r < MAXR; r++) t_clearrow(r, 0, MAXC); cx_ = cy_ = 0; st = 0; }
static void t_scroll(void)
{
    for (int r = 1; r < trows; r++) { for (int c = 0; c < MAXC; c++) grid[r - 1][c] = grid[r][c]; rdirty[r - 1] = 1; }
    t_clearrow(trows - 1, 0, MAXC);
}
static void t_nl(void) { rdirty[cy_] = 1; if (++cy_ >= trows) { t_scroll(); cy_ = trows - 1; } rdirty[cy_] = 1; }
static int pn(int i, int d) { return (i < npar && par[i] > 0) ? par[i] : d; }
static void t_csi(char f)
{
    rdirty[cy_] = 1;
    switch (f) {
    case 'A': cy_ -= pn(0, 1); if (cy_ < 0) cy_ = 0; break;
    case 'B': cy_ += pn(0, 1); if (cy_ >= trows) cy_ = trows - 1; break;
    case 'C': cx_ += pn(0, 1); if (cx_ >= tcols) cx_ = tcols - 1; break;
    case 'D': cx_ -= pn(0, 1); if (cx_ < 0) cx_ = 0; break;
    case 'G': cx_ = pn(0, 1) - 1; if (cx_ >= tcols) cx_ = tcols - 1; break;
    case 'd': cy_ = pn(0, 1) - 1; if (cy_ >= trows) cy_ = trows - 1; break;
    case 'H': case 'f': cy_ = pn(0, 1) - 1; cx_ = pn(1, 1) - 1;
        if (cy_ >= trows) cy_ = trows - 1; if (cx_ >= tcols) cx_ = tcols - 1; break;
    case 'J': { int m = npar ? par[0] : 0;
        if (m == 2 || m == 3) { for (int r = 0; r < trows; r++) t_clearrow(r, 0, MAXC); }
        else if (m == 0) { t_clearrow(cy_, cx_, MAXC); for (int r = cy_ + 1; r < trows; r++) t_clearrow(r, 0, MAXC); }
        else { for (int r = 0; r < cy_; r++) t_clearrow(r, 0, MAXC); t_clearrow(cy_, 0, cx_ + 1); } break; }
    case 'K': { int m = npar ? par[0] : 0;
        if (m == 0) t_clearrow(cy_, cx_, MAXC); else if (m == 1) t_clearrow(cy_, 0, cx_ + 1); else t_clearrow(cy_, 0, MAXC); break; }
    case 'P': { int n = pn(0, 1); for (int c = cx_; c < MAXC; c++) grid[cy_][c] = c + n < MAXC ? grid[cy_][c + n] : ' '; break; }
    case '@': { int n = pn(0, 1); for (int c = MAXC - 1; c >= cx_; c--) grid[cy_][c] = c - n >= cx_ ? grid[cy_][c - n] : ' '; break; }
    case 'X': { int n = pn(0, 1); for (int c = cx_; c < cx_ + n && c < MAXC; c++) grid[cy_][c] = ' '; break; }
    default: break;   /* colours (m), modes (h/l), etc: ignored */
    }
    rdirty[cy_] = 1;
}
static void t_put(unsigned char ch)
{
    switch (st) {
    case 1: /* after ESC */
        if (ch == '[') { st = 2; npar = 0; par[0] = par[1] = par[2] = par[3] = 0; qmark = 0; }
        else if (ch == ']') st = 3;
        else if (ch == '(' || ch == ')' || ch == '#') st = 4;
        else st = 0;
        return;
    case 2: /* CSI */
        if (ch == '?' || ch == '>' || ch == '!') { qmark = 1; return; }
        if (ch >= '0' && ch <= '9') { if (!npar) npar = 1; par[npar - 1] = par[npar - 1] * 10 + (ch - '0'); return; }
        if (ch == ';') { if (!npar) npar = 1; if (npar < 4) npar++; return; }
        if (ch >= 0x40 && ch <= 0x7e) { if (!qmark) t_csi((char)ch); st = 0; }
        return;
    case 3: /* OSC: until BEL or ESC */
        if (ch == 7) st = 0; else if (ch == 0x1b) st = 1; return;
    case 4: st = 0; return;
    }
    if (ch == 0x1b) { st = 1; return; }
    if (ch == '\n') { t_nl(); return; }
    if (ch == '\r') { rdirty[cy_] = 1; cx_ = 0; return; }
    if (ch == '\b') { if (cx_ > 0) cx_--; rdirty[cy_] = 1; return; }
    if (ch == '\t') { cx_ = (cx_ + 8) & ~7; if (cx_ >= tcols) cx_ = tcols - 1; return; }
    if (ch < 0x20 || ch == 0x7f) return;
    if (ch >= 0x80) ch = '?';
    if (cx_ >= tcols) { cx_ = 0; t_nl(); }
    grid[cy_][cx_++] = (char)ch; rdirty[cy_] = 1;
}
static void t_feed(const char *b, long n) { for (long i = 0; i < n; i++) t_put((unsigned char)b[i]); }

#define T_FG ui_rgb(224, 224, 224)
#define T_BG ui_rgb(12, 16, 24)
static void ui_draw_row(int r, int cursor_col)   /* cursor_col < 0: none */
{
    for (int c = 0; c < tcols; c++) {
        int inv = (c == cursor_col);
        ui_glyph(TX0 + c * CW, TY0 + r * CH, SC, (unsigned char)grid[r][c], inv ? T_BG : T_FG, inv ? T_FG : T_BG);
    }
}
#endif
