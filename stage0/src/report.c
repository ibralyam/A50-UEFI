#include "report.h"

#define HDR 12u

static void put32(volatile u8 *p, u32 v)
{
    p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24);
}

static void sync_hdr(struct report *r)
{
    /* start stays 0 and only `size` grows.  Round-4 evidence: after a forced reboot DRAM bits decay
     * 1->0.  A decayed `size` is still >= start(0) so the kernel accepts the zone (text truncated at
     * worst); with start == size a decayed size would make start > size and the kernel throws the zone
     * away ("found existing invalid buffer, size 780, start 804" = 812 with one bit lost in each). */
    put32(r->zone + 4, 0);             /* start */
    put32(r->zone + 8, r->len);        /* size  */
}

void report_init(struct report *r, volatile void *zone, u32 zone_size, u32 sig)
{
    r->zone = (volatile u8 *)zone;
    r->cap  = zone_size;
    r->len  = 0;
    put32(r->zone + 0, sig);
    sync_hdr(r);
}

static void putc_(struct report *r, char c)
{
    if (r->len + HDR >= r->cap)
        return;                         /* full: drop, never wrap */
    r->zone[HDR + r->len++] = (u8)c;
}

void report_str(struct report *r, const char *s)
{
    while (*s)
        putc_(r, *s++);
    sync_hdr(r);                        /* header always matches the text */
}

void report_hex(struct report *r, u64 v, u32 digits)
{
    static const char hx[] = "0123456789abcdef";
    for (u32 i = digits; i-- > 0; )
        putc_(r, hx[(v >> (i * 4)) & 0xf]);
    sync_hdr(r);
}

void report_kv(struct report *r, const char *name, u64 v, u32 digits)
{
    report_str(r, name);
    report_str(r, "=0x");
    report_hex(r, v, digits);
    report_str(r, "\n");
}

u32 report_replicate(struct report *r, u32 k)
{
    u32 n = r->len, copies = 1;
    if (n == 0)
        return 0;
    while (copies < k && (copies + 1) * n + HDR <= r->cap) {
        for (u32 i = 0; i < n; i++)
            r->zone[HDR + copies * n + i] = r->zone[HDR + i];
        copies++;
    }
    put32(r->zone + 4, 0);
    put32(r->zone + 8, copies * n);
    return copies;
}
