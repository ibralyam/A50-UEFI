/* Host test of the stage0 FDT walker: feed it a real DTB, dump the entries it finds as text. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/render.h"
static u32 fb_buf[1080 * 2340];
#include "../build/fdt_part.h"

int main(int argc, char **argv)
{
    if (argc < 2) return 2;
    FILE *fp = fopen(argv[1], "rb"); if (!fp) return 2;
    static unsigned char blob[1 << 20]; size_t n = fread(blob, 1, sizeof blob, fp); fclose(fp);
    struct fb f = { fb_buf, 1080, 2340, 1080, 0 };
    struct fdt_stats st = {0, 0, 0, 0};
    fdt_scan(&f, (u64)(unsigned long)blob, &st, 0x90000000ull, 0x90100000ull);
    printf("bytes=%zu ram=%u reserved=%u shown=%u hit=%u\n", n, st.nmem, st.nres, st.shown, st.hit_test);
    return 0;
}
