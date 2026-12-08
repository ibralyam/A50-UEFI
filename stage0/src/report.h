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

struct report {
    volatile u8 *zone;     /* zone base (header at zone[0..11])   */
    u32 cap;               /* zone size in bytes, incl. 12 header */
    u32 len;               /* bytes of text written so far        */
};

void report_init(struct report *r, volatile void *zone, u32 zone_size);
void report_str(struct report *r, const char *s);
void report_hex(struct report *r, u64 v, u32 digits);
/* "name=0xVALUE\n" */
void report_kv(struct report *r, const char *name, u64 v, u32 digits);

#endif
