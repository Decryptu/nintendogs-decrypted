#include "upscaler.h"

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

static void test_flat_color_preservation(void) {
    uint32_t src[64];
    for (int i = 0; i < 64; ++i) src[i] = 0xFF336699u;

    uint32_t dst[256];
    for (int m = 0; m < DS_UPSCALE_MODE_COUNT; ++m) {
        int ow = 0, oh = 0;
        CHECK(ds_upscale_apply((DsUpscalerMode)m, src, 8, 8, dst, &ow, &oh));
        int f = ds_upscaler_factor((DsUpscalerMode)m);
        CHECK(ow == 8 * f && oh == 8 * f);
        for (int i = 0; i < ow * oh; ++i) {
            CHECK(dst[i] == 0xFF336699u);
        }
    }
}

static void test_diagonal_smoothing_mmpx_and_xbr(void) {
    /* 8x8 white background with a crisp 1px black diagonal line from (1,1) to (6,6). */
    const uint32_t W = 0xFFFFFFFFu;
    const uint32_t K = 0xFF000000u;
    uint32_t src[64];
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            src[y * 8 + x] = (x == y && x >= 1 && x <= 6) ? K : W;
        }
    }

    uint32_t out_mmpx[256];
    uint32_t out_xbr[256];
    int ow = 0, oh = 0;

    CHECK(ds_upscale_apply(DS_UPSCALE_MMPX_2X, src, 8, 8, out_mmpx, &ow, &oh));
    CHECK(ow == 16 && oh == 16);
    /* MMPX must reconstruct smooth diagonal connections rather than pure nearest-neighbor blocks. */
    int mmpx_non_block = 0;
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            uint32_t p = src[y * 8 + x];
            if (out_mmpx[(y * 2) * 16 + (x * 2)] != p ||
                out_mmpx[(y * 2) * 16 + (x * 2 + 1)] != p ||
                out_mmpx[(y * 2 + 1) * 16 + (x * 2)] != p ||
                out_mmpx[(y * 2 + 1) * 16 + (x * 2 + 1)] != p) {
                mmpx_non_block++;
            }
        }
    }
    CHECK(mmpx_non_block > 0);

    CHECK(ds_upscale_apply(DS_UPSCALE_XBR_2X, src, 8, 8, out_xbr, &ow, &oh));
    CHECK(ow == 16 && oh == 16);
    int xbr_non_block = 0;
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            uint32_t p = src[y * 8 + x];
            if (out_xbr[(y * 2) * 16 + (x * 2)] != p ||
                out_xbr[(y * 2) * 16 + (x * 2 + 1)] != p ||
                out_xbr[(y * 2 + 1) * 16 + (x * 2)] != p ||
                out_xbr[(y * 2 + 1) * 16 + (x * 2 + 1)] != p) {
                xbr_non_block++;
            }
        }
    }
    CHECK(xbr_non_block > 0);
}

static void test_gdapt_anti_dither(void) {
    /* 8x8 alternating checkerboard of two close warm tones (classic DS dithering). */
    const uint32_t c0 = 0xFF8080A0u;
    const uint32_t c1 = 0xFF606080u;
    uint32_t src[64];
    uint32_t dst[64];
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            src[y * 8 + x] = ((x + y) & 1) ? c1 : c0;
        }
    }
    ds_upscale_gdapt(src, dst, 8, 8);
    /* Interior checkerboard pixels must be blended to their midpoint (0xFF707090). */
    uint32_t mid = dst[3 * 8 + 3];
    CHECK(mid == 0xFF707090u);
    CHECK(dst[4 * 8 + 4] == 0xFF707090u);
    /* Border pixels remain untouched. */
    CHECK(dst[0] == src[0]);
}

static void test_hash_and_mipmap_downsample(void) {
    uint32_t a[16], b[16];
    for (int i = 0; i < 16; ++i) {
        a[i] = 0xFF000000u | (uint32_t)(i * 15);
        b[i] = a[i];
    }
    uint64_t ha = ds_upscale_hash_rgba(a, 4, 4);
    uint64_t hb = ds_upscale_hash_rgba(b, 4, 4);
    CHECK(ha != 0ULL && ha == hb);
    b[7] ^= 1u;
    CHECK(ds_upscale_hash_rgba(b, 4, 4) != ha);

    /* Alpha-aware 2x2 downsample: 1 opaque red + 3 transparent pixels -> red with ~25% alpha */
    uint32_t mip_src[4] = {0xFF0000FFu, 0x00000000u, 0x00000000u, 0x00000000u};
    uint32_t mip_dst[1] = {0};
    ds_downsample_2x_box(mip_src, 2, 2, mip_dst);
    CHECK((mip_dst[0] & 0xFFu) == 0xFFu);        /* Red preserved without dark fringe! */
    CHECK(((mip_dst[0] >> 24) & 0xFFu) == 64u);  /* Average alpha ~ 255/4 */
}

int main(void) {
    test_flat_color_preservation();
    test_diagonal_smoothing_mmpx_and_xbr();
    test_gdapt_anti_dither();
    test_hash_and_mipmap_downsample();
    printf("test_upscaler: all checks passed\n");
    return 0;
}
