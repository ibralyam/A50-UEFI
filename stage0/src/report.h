/* Text report writer for stage0.  Pure logic, no hardware access: it formats
 * lines into a Linux persistent_ram buffer so the report can be read back in
 * TWRP from /sys/fs/pstore after a reboot (display-independent channel).
 *
 * persistent_ram_buffer layout (Linux fs/pstore/ram_core.c, ecc off):
 *     u32 sig = 0x43474244 ("DBGC");  u32 start;  u32 size;  u8 data[]
 * With start == 0 and size == N the kernel's old-log reader returns data[0..N).
 * The zone offsets inside the 2 MiB ramoops region are DERIVED from the
 * module parameters (record/console/ftrace/pmsg = 512 KiB each): console at
 * +0x80000, pmsg at +0x180000.  That layout is NOT yet verified on the phone.
 */
#ifndef A50_REPORT_H
#define A50_REPORT_H
#include "render.h"

#define PRAM_SIG 0x43474244u
/* Round 6: ramoops expects sig == PRAM_SIG ^ param, where param is 0 for dump/console/pmsg but
 * LINUX_VERSION_CODE for the ftrace zone (from Linux 4.14 ramoops.c; NOT yet seen on the phone).
 * TWRP/Mint kernel is 4.14.194 -> (4<<16)|(14<<8)|194 = 0x040EC2. */
#define FTRACE_SIG (PRAM_SIG ^ 0x040EC2u)

struct report {
    volatile u8 *zone;     /* zone base (header at zone[0..11])   */
    u32 cap;               /* zone size in bytes, incl. 12 header */
    u32 len;               /* bytes of text written so far        */
};

void report_init(struct report *r, volatile void *zone, u32 zone_size, u32 sig);
void report_str(struct report *r, const char *s);
void report_hex(struct report *r, u64 v, u32 digits);
/* "name=0xVALUE\n" */
void report_kv(struct report *r, const char *name, u64 v, u32 digits);

/* Copy the text written so far k-1 more times back to back (k copies total, as far as the zone
 * allows) and set size = k*len.  Offline bit-wise majority voting over the copies recovers values
 * after DRAM decay.  Returns the number of copies stored. */
u32 report_replicate(struct report *r, u32 k);

#endif
