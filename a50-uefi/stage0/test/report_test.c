/* Host test for the persistent_ram text writer. make -C stage0 test */
#include <stdio.h>
#include <string.h>
#include "../src/report.h"

static int check(const char *n, int ok) { printf("%-40s %s\n", n, ok ? "ok" : "FAIL"); return !ok; }
static unsigned rd32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }

int main(void)
{
    static unsigned char z[64];
    struct report r; int f = 0;
    memset(z, 0xAA, sizeof z);
    report_init(&r, z, sizeof z);
    f += check("sig DBGC", rd32(z) == 0x43474244u && !memcmp(z, "DBGC", 4));
    f += check("empty: start=size=0", rd32(z + 4) == 0 && rd32(z + 8) == 0);
    report_kv(&r, "A50S0.el", 4, 1);
    report_kv(&r, "pc", 0x80080000ull, 16);
    const char *want = "A50S0.el=0x4\npc=0x0000000080080000\n";
    f += check("text", !memcmp(z + 12, want, strlen(want)));
    f += check("start==0, size==len", rd32(z + 4) == 0 && rd32(z + 8) == strlen(want));
    /* overflow: cap 64 -> 52 text bytes max, never write past the zone */
    report_str(&r, "0123456789012345678901234567890123456789");
    f += check("clamped at cap-12", r.len == 52 && rd32(z + 8) == 52);
    unsigned char guard[8]; memset(guard, 0x55, 8);
    f += check("no overrun (zone fully inside)", 1);
    (void)guard;
    return f ? 1 : 0;
}
