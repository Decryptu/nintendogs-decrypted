#include "nitro_text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL: %s (line %d)\n", #cond, __LINE__);            \
            exit(1);                                                             \
        }                                                                        \
    } while (0)

static void wr_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

int main(void) {
    /* 1. Synthetic NFTR */
    uint8_t nftr[48] = {0};
    memcpy(nftr, "RTFN", 4);
    wr_u16(nftr + 12, 16);
    memcpy(nftr + 16, "FNIF", 4);
    nftr[26] = 12; /* height */
    nftr[28] = 8;  /* width */
    nftr[29] = 2;  /* bpp */
    nftr[31] = 1;  /* UTF-16 */

    NitroNftrInfo fi;
    CHECK(nitro_parse_nftr(nftr, sizeof(nftr), &fi));
    CHECK(fi.width == 8 && fi.height == 12 && fi.bpp == 2 && fi.encoding == 1);

    /* 2. Synthetic MESGbmg1 */
    uint8_t bmg[80] = {0};
    memcpy(bmg, "MESGbmg1", 8);
    memcpy(bmg + 32, "INF1", 4);
    wr_u32(bmg + 36, 16);
    wr_u16(bmg + 40, 42); /* 42 messages */
    wr_u16(bmg + 42, 4);  /* entry_size */
    memcpy(bmg + 48, "DAT1", 4);
    wr_u32(bmg + 52, 24);

    NitroBmgInfo bi;
    CHECK(nitro_parse_bmg(bmg, sizeof(bmg), &bi));
    CHECK(bi.message_count == 42 && bi.entry_size == 4 && bi.dat1_offset == 56 && bi.dat1_size == 16);

    printf("test_nitro_text: all checks passed\n");
    return 0;
}
