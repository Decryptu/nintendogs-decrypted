#include "nitro.h"
#include "ds_2d.h"
#include "compositor.h"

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

static void test_rgb555_and_text_bg(void) {
    /* Pure red = 0x001F, green = 0x03E0, blue = 0x7C00 */
    uint32_t red = ds2d_rgb555_to_rgba8888(0x001Fu, 255u);
    CHECK((red & 0xFFu) == 255u);
    CHECK(((red >> 8) & 0xFFu) == 0u);
    CHECK(((red >> 16) & 0xFFu) == 0u);

    Ds2dEngine *eng = ds2d_get_engine(0);
    ds2d_engine_init(eng);

    uint16_t pltt[4] = {0x0000u, 0x001Fu, 0x03E0u, 0x7C00u};
    GX_LoadBGPltt(pltt, 0, sizeof(pltt));
    GX_SetVisiblePlane(GX_PLANEMASK_BG1 | GX_PLANEMASK_OBJ);

    G2_SetBG1Control(GX_BG_TYPE_TEXT, GX_BG_SCRSIZE_TEXT_256x256, GX_BG_COLORMODE_16, 0x0000u, 0x4000u);
    G2_SetBG1Priority(2);

    /* Tile 1: 4bpp solid color index 1 (red) */
    uint8_t tile_red[32];
    memset(tile_red, 0x11u, sizeof(tile_red));
    GX_LoadBGChar(1, tile_red, 32u, sizeof(tile_red));

    /* Screen entry (0,0) = tile 1 */
    uint16_t scr_entry = 1u;
    GX_LoadBGScr(1, &scr_entry, 0, sizeof(scr_entry));

    /* OAM sprite 0: 8x8 at (2,2), 4bpp color index 2 (green), priority 1 (in front of BG1) */
    GX_LoadOBJPltt(pltt, 0, sizeof(pltt));
    uint8_t tile_green[32];
    memset(tile_green, 0x22u, sizeof(tile_green));
    GX_LoadOBJ(tile_green, 32u, sizeof(tile_green));

    GXOamAttr oam[DS_OAM_COUNT];
    for (int i = 0; i < DS_OAM_COUNT; ++i) {
        oam[i].attr0 = (2u << 8); /* Disabled */
        oam[i].attr1 = 0;
        oam[i].attr2 = 0;
    }
    oam[0].attr0 = 2u; /* y=2, 4bpp, square, normal */
    oam[0].attr1 = 2u; /* x=2, 8x8 */
    oam[0].attr2 = 1u | (1u << 10); /* tile 1, priority 1 */
    GX_LoadOAM(oam, 0, sizeof(oam));

    ds2d_engine_render(eng);

    /* (0,0) should be red from BG1 */
    CHECK(eng->framebuffer[0] == ds2d_rgb555_to_rgba8888(0x001Fu, 255u));
    /* (3,3) should be green from OBJ0 */
    CHECK(eng->framebuffer[3 * DS_SCREEN_WIDTH + 3] == ds2d_rgb555_to_rgba8888(0x03E0u, 255u));

    /* Test alpha blending: 50% OBJ over BG1 */
    G2_SetBlendAlpha(GX_BLEND_PLANEMASK_OBJ, GX_BLEND_PLANEMASK_BG1, 8, 8);
    ds2d_engine_render(eng);
    uint32_t blended = eng->framebuffer[3 * DS_SCREEN_WIDTH + 3];
    uint8_t br = (uint8_t)(blended & 0xFFu);
    uint8_t bg = (uint8_t)((blended >> 8) & 0xFFu);
    CHECK(br >= 120u && br <= 135u);
    CHECK(bg >= 120u && bg <= 135u);
    G2_BlendNone();
}

static void test_affine_bg_and_parsers(void) {
    Ds2dEngine *eng = ds2d_get_engine(1);
    ds2d_engine_init(eng);

    uint16_t pltt[4] = {0x0000u, 0x7C00u, 0x03E0u, 0x001Fu};
    GXS_LoadBGPltt(pltt, 0, sizeof(pltt));
    GXS_SetVisiblePlane(GX_PLANEMASK_BG2);
    G2S_SetBG2Control(GX_BG_TYPE_AFFINE, GX_BG_SCRSIZE_AFFINE_128x128, GX_BG_COLORMODE_256, 0x0000u, 0x4000u);

    uint8_t tile1[64];
    memset(tile1, 1u, sizeof(tile1));
    GXS_LoadBGChar(2, tile1, 64u, sizeof(tile1));

    uint8_t map[16 * 16];
    memset(map, 0, sizeof(map));
    map[0] = 1u;
    GXS_LoadBGScr(2, map, 0, sizeof(map));

    MtxFx22 id;
    id.m[0][0] = FX32_ONE; id.m[0][1] = 0;
    id.m[1][0] = 0;        id.m[1][1] = FX32_ONE;
    G2S_SetBG2Affine(&id, 0, 0, 0, 0);

    ds2d_engine_render(eng);
    CHECK(eng->framebuffer[0] == ds2d_rgb555_to_rgba8888(0x7C00u, 255u));
    CHECK(eng->framebuffer[10] == ds2d_rgb555_to_rgba8888(0x0000u, 255u));

    /* Synthetic NCLR check */
    uint8_t nclr[16 + 24 + 4] = {0};
    memcpy(nclr, "RLCN", 4);
    nclr[12] = 16; nclr[14] = 1;
    memcpy(nclr + 16, "TTLP", 4);
    nclr[20] = 28; /* section size */
    nclr[24] = 3;  /* 4bpp */
    nclr[32] = 4;  /* pal_size = 4 bytes (2 colors) */
    nclr[36] = 16; /* pal_off = 16 from section+8 */
    nclr[40] = 0x1Fu; nclr[41] = 0x00u;
    nclr[42] = 0xE0u; nclr[43] = 0x03u;

    DsNclrInfo info;
    CHECK(ds_parse_nclr(nclr, sizeof(nclr), &info));
    CHECK(info.color_count == 2u);
    CHECK(!info.is_8bpp);
    CHECK(info.colors[0] == 0x001Fu);
}

static void test_compositor_layouts(void) {
    DsCompositorConfig cfg;
    DsCompositorLayout lay;
    ds_compositor_default_config(&cfg);

    /* 16:9 Widescreen + PiP */
    cfg.layout = PLATFORM_LAYOUT_WIDESCREEN_PIP;
    ds_compositor_compute_layout(&cfg, 1280, 720, &lay);
    CHECK(lay.bottom_rect.w == 1280 && lay.bottom_rect.h == 720);
    CHECK(lay.top_rect.w > 0 && lay.top_rect.h > 0);
    CHECK(lay.top_rect.x + lay.top_rect.w <= 1280);

    uint16_t tx = 0, ty = 0;
    CHECK(ds_compositor_window_to_touch(&lay, 640, 360, &tx, &ty));
    CHECK(tx == 128 && ty == 96);

    /* Stacked */
    cfg.layout = PLATFORM_LAYOUT_STACKED;
    ds_compositor_compute_layout(&cfg, 800, 600, &lay);
    CHECK(lay.top_rect.h == 300 && lay.bottom_rect.h == 300);
    CHECK(lay.bottom_rect.y == 300);
    CHECK(!ds_compositor_window_to_touch(&lay, 400, 100, &tx, &ty)); /* Top screen */
    CHECK(ds_compositor_window_to_touch(&lay, 400, 450, &tx, &ty));  /* Bottom screen */

    /* Side-by-side */
    cfg.layout = PLATFORM_LAYOUT_SIDE_BY_SIDE;
    ds_compositor_compute_layout(&cfg, 1024, 384, &lay);
    CHECK(lay.top_rect.w == 512 && lay.bottom_rect.w == 512);
    CHECK(lay.bottom_rect.x == 512);
}

int main(void) {
    test_rgb555_and_text_bg();
    test_affine_bg_and_parsers();
    test_compositor_layouts();
    printf("test_gfx2d: all checks passed\n");
    return 0;
}
