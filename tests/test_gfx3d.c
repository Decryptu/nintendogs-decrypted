#include "nitro.h"
#include "ds_3d.h"

#include <math.h>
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

static void test_3d_raster_and_lighting(void) {
    Ds3dContext *ctx = ds3d_get_context();
    ds3d_init(ctx);
    ds3d_set_widescreen_aspect(ctx, 0.0f);

    G3X_SetClearColor(0x0000u, 0, 0x7FFF, 0, FALSE);
    G3_MtxMode(GX_MTXMODE_PROJECTION);
    G3_Identity();
    G3_MtxMode(GX_MTXMODE_POSITION_VECTOR);
    G3_Identity();

    /* Light 0 shining straight along -Z (full white), diffuse red material */
    G3_LightVector(GX_LIGHTID_0, 0, 0, -FX32_ONE);
    G3_LightColor(GX_LIGHTID_0, 0x7FFFu);
    G3_MaterialColorDiffAmb(0x001Fu, 0x0000u, FALSE);
    G3_MaterialColorSpecEmi(0x0000u, 0x0000u, FALSE);
    G3_PolygonAttr(1 << 0, GX_POLYGONMODE_MODULATE, GX_CULL_NONE, 1, 31, 0);
    G3_TexImageParam(GX_TEXFMT_NONE, 0, 0, 0, 0, 0, 0);

    G3_Begin(GX_BEGIN_TRIANGLES);
    G3_Normal(0, 0, FX32_ONE);
    G3_Vtx((fx16)(-FX32_ONE / 2), (fx16)(-FX32_ONE / 2), 0);
    G3_Vtx((fx16)( FX32_ONE / 2), (fx16)(-FX32_ONE / 2), 0);
    G3_Vtx(0,                     (fx16)( FX32_ONE / 2), 0);
    G3_End();

    CHECK(ctx->triangle_count == 1);
    ds3d_flush_software(ctx);
    CHECK(ctx->triangle_count == 0);

    /* Center pixel (128, 96) should be bright red with alpha 255 */
    uint32_t center = ctx->color_buf[96 * 256 + 128];
    CHECK((center & 0xFFu) >= 240u);
    CHECK(((center >> 8) & 0xFFu) == 0u);
    CHECK(((center >> 24) & 0xFFu) == 255u);
    /* Corner pixel (0, 0) should be clear (alpha 0) */
    CHECK(ctx->color_buf[0] == 0u);
}

static void test_widescreen_projection_and_raycast(void) {
    Ds3dContext *ctx = ds3d_get_context();
    ds3d_init(ctx);
    ds3d_resize_framebuffer(ctx, 1280, 720);

    /* Compare 4:3 vs 16:9 horizontal scale (m[0]) */
    ds3d_set_widescreen_aspect(ctx, 0.0f);
    G3_PerspectiveW(FX32_ONE / 2, (fx32)(0.866f * 4096.0f), (fx32)((4.0f / 3.0f) * 4096.0f),
                    FX32_ONE / 10, FX32_ONE * 100, FX32_ONE, TRUE);
    float m0_43 = ctx->proj_mtx.m[0];

    ds3d_set_widescreen_aspect(ctx, 16.0f / 9.0f);
    G3_PerspectiveW(FX32_ONE / 2, (fx32)(0.866f * 4096.0f), (fx32)((4.0f / 3.0f) * 4096.0f),
                    FX32_ONE / 10, FX32_ONE * 100, FX32_ONE, TRUE);
    float m0_169 = ctx->proj_mtx.m[0];
    CHECK(fabsf((m0_43 / m0_169) - (4.0f / 3.0f)) < 0.01f);

    float origin[3], dir[3];
    CHECK(ds3d_screen_to_ray(ctx, 640.0f, 360.0f, origin, dir));
    CHECK(fabsf(dir[0]) < 1e-4f && fabsf(dir[1]) < 1e-4f && dir[2] < -0.99f);

    /* Restore default 256x192 */
    ds3d_resize_framebuffer(ctx, 256, 192);
    ds3d_set_widescreen_aspect(ctx, 0.0f);
}

static void test_texture_decode_and_nsbmd(void) {
    Ds3dContext *ctx = ds3d_get_context();
    ds3d_init(ctx);

    uint16_t pltt[4] = {0x0000u, 0x001Fu, 0x03E0u, 0x7C00u};
    ds3d_load_pltt_vram(ctx, pltt, 0, sizeof(pltt));
    uint8_t tex16[2] = {0x21u, 0x30u}; /* pixels: 1 (red), 2 (green), 0 (transparent), 3 (blue) */
    ds3d_load_tex_vram(ctx, tex16, 0, sizeof(tex16));

    uint32_t out[4];
    CHECK(ds3d_decode_texture(ctx, GX_TEXFMT_PLTT16, 0, 0, 2, 2, true, out));
    CHECK((out[0] & 0xFFu) == 255u && ((out[0] >> 24) & 0xFFu) == 255u);
    CHECK(((out[1] >> 8) & 0xFFu) == 255u);
    CHECK(((out[2] >> 24) & 0xFFu) == 0u);
    CHECK(((out[3] >> 16) & 0xFFu) == 255u);

    /* Synthetic BMD0 header with MDL0 + TEX0 */
    uint8_t bmd[48] = {0};
    memcpy(bmd, "BMD0", 4);
    bmd[8] = 48;
    bmd[14] = 2; /* 2 blocks */
    bmd[16] = 24; /* block 0 offset */
    bmd[20] = 36; /* block 1 offset */
    memcpy(bmd + 24, "MDL0", 4);
    memcpy(bmd + 36, "TEX0", 4);

    DsNsbmdInfo info;
    CHECK(ds_parse_nsbmd(bmd, sizeof(bmd), &info));
    CHECK(info.has_mdl0 && info.has_tex0);
    CHECK(info.mdl0_offset == 24u && info.tex0_offset == 36u);
}

int main(void) {
    test_3d_raster_and_lighting();
    test_widescreen_projection_and_raycast();
    test_texture_decode_and_nsbmd();
    printf("test_gfx3d: all checks passed\n");
    return 0;
}
