#include "nsbmd.h"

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

/* Build a minimal valid synthetic BMD0 (MDL0 + TEX0 with 8x8 COMP4x4 texture + 1 triangle) */
int main(void) {
    uint8_t bmd[512];
    memset(bmd, 0, sizeof(bmd));
    memcpy(bmd, "BMD0", 4);
    wr_u16(bmd + 12, 16);
    wr_u16(bmd + 14, 2);   /* 2 blocks: MDL0 + TEX0 */
    wr_u32(bmd + 16, 24);  /* MDL0 offset */
    wr_u32(bmd + 20, 256); /* TEX0 offset */

    /* --- MDL0 at offset 24 (size 232) --- */
    uint8_t *mdl = bmd + 24;
    memcpy(mdl, "MDL0", 4);
    wr_u32(mdl + 4, 232);
    /* Model dict at mdl+8 (size 36) */
    mdl[9] = 1;           /* 1 model */
    wr_u16(mdl + 10, 36); /* dict_size */
    wr_u16(mdl + 14, 12); /* ofs_entry */
    wr_u16(mdl + 20, 4);  /* entry_size */
    wr_u32(mdl + 24, 48); /* model_off rel to mdl */
    memcpy(mdl + 28, "test_tri", 8);

    /* Model at mdl+48 */
    uint8_t *mb = mdl + 48;
    wr_u32(mb + 4, 176); /* sbc_off (points to 0x01 RET) */
    wr_u32(mb + 8, 180); /* mat_off */
    wr_u32(mb + 12, 64); /* shp_off */
    wr_u32(mb + 0x24, 4096); /* pos_scale = 1.0 */
    mb[176] = 0x01; /* SBC RET */

    /* Shape dict at mb+64 (size 36) */
    uint8_t *shps = mb + 64;
    shps[1] = 1;
    wr_u16(shps + 2, 36);
    wr_u16(shps + 6, 12);
    wr_u16(shps + 12, 4);
    wr_u32(shps + 16, 40); /* shpd offset rel to shps */
    memcpy(shps + 20, "poly0", 5);

    /* ShpData at shps+40 */
    uint8_t *shpd = shps + 40;
    wr_u32(shpd + 8, 16);  /* ofs_dl */
    wr_u32(shpd + 12, 40); /* size_dl */

    /* GX display list at shpd+16: BEGIN_VTXS(0=TRIANGLES), 3x VTX_10, END_VTXS */
    uint8_t *dl = shpd + 16;
    dl[0] = 0x40; dl[1] = 0x24; dl[2] = 0x24; dl[3] = 0x24;
    wr_u32(dl + 4, 0); /* TRIANGLES */
    wr_u32(dl + 8, 0); /* v0 (0,0,0) */
    wr_u32(dl + 12, 64u); /* v1 (1,0,0) */
    wr_u32(dl + 16, (64u << 10)); /* v2 (0,1,0) */
    dl[20] = 0x41; /* END_VTXS */

    /* --- TEX0 at offset 256 (size 256) --- */
    uint8_t *t0 = bmd + 256;
    memcpy(t0, "TEX0", 4);
    wr_u32(t0 + 4, 256);
    wr_u16(t0 + 14, 64);  /* tex_dict_off */
    wr_u32(t0 + 20, 144); /* tex_data_off */
    wr_u32(t0 + 36, 144); /* tex4x4_off */
    wr_u32(t0 + 40, 160); /* pltt_idx_off */
    wr_u16(t0 + 52, 104); /* pltt_dict_off */
    wr_u32(t0 + 56, 176); /* pltt_data_off */

    /* Tex dict at t0+64 (1 entry, 8x8 COMP4x4 fmt=5) */
    uint8_t *td = t0 + 64;
    td[1] = 1; wr_u16(td + 2, 36); wr_u16(td + 6, 12); wr_u16(td + 12, 4);
    /* param: offset=0, w=8 (0<<20), h=8 (0<<23), fmt=5 (5<<26) */
    wr_u32(td + 16, (5u << 26));
    memcpy(td + 20, "fur4x4", 6);

    /* Pltt dict at t0+104 (1 entry) */
    uint8_t *pd = t0 + 104;
    pd[1] = 1; wr_u16(pd + 2, 36); wr_u16(pd + 6, 12); wr_u16(pd + 12, 4);
    wr_u16(pd + 16, 0);
    memcpy(pd + 20, "fur4x4_pl", 9);

    /* 4 blocks of COMP4x4 (16 bytes at t0+144): all pixels index 2 */
    memset(t0 + 144, 0xAA, 16);
    /* Palette index table at t0+160: mode=3 (5/8 + 3/8 interpolation), pltt_off=0 */
    for (int i = 0; i < 4; ++i) wr_u16(t0 + 160 + i * 2, (3u << 14));
    /* Palette colors at t0+176: c0 = pure red (0x001F), c1 = pure blue (0x7C00) */
    wr_u16(t0 + 176, 0x001Fu);
    wr_u16(t0 + 178, 0x7C00u);

    NsbmdModel model;
    CHECK(nsbmd_load_from_memory(bmd, sizeof(bmd), &model));
    CHECK(model.vertex_count == 3u);
    CHECK(model.texture_count == 1u);
    CHECK(model.textures[0].width == 8 && model.textures[0].height == 8);
    CHECK(model.textures[0].rgba != NULL);
    /* Mode 3 index 2 = 5/8 red + 3/8 blue -> R > 120, B > 60, G == 0 */
    uint32_t px = model.textures[0].rgba[0];
    uint8_t r = (uint8_t)(px & 0xFFu);
    uint8_t g = (uint8_t)((px >> 8) & 0xFFu);
    uint8_t b = (uint8_t)((px >> 16) & 0xFFu);
    CHECK(r > 120u && g == 0u && b > 60u);

    nsbmd_free(&model);
    printf("test_comp4x4: all checks passed (interpolated RGB=%u,%u,%u)\n", r, g, b);
    return 0;
}
