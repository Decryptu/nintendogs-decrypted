#ifndef NINTENDOGS_PLATFORM_GFX_UPSCALER_H
#define NINTENDOGS_PLATFORM_GFX_UPSCALER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum DsUpscalerMode {
    DS_UPSCALE_NONE          = 0, /* 1x native passthrough */
    DS_UPSCALE_MMPX_2X       = 1, /* Style-preserving 2x pixel-art magnification (MMPX) */
    DS_UPSCALE_XBR_2X        = 2, /* Edge-directed 2x YCbCr perceptual upscaler (xBR) */
    DS_UPSCALE_GDAPT_MMPX_2X = 3, /* Selective checkerboard anti-dither + MMPX 2x */
    DS_UPSCALE_MODE_COUNT    = 4
} DsUpscalerMode;

/* Human-readable short name for UI / CLI / logs. */
const char *ds_upscaler_name(DsUpscalerMode mode);

/* Output scale factor for a given upscaler mode (1 or 2). */
int ds_upscaler_factor(DsUpscalerMode mode);

/* Fast 64-bit FNV-1a hash of an RGBA8888 buffer (for dirty-frame skipping). */
uint64_t ds_upscale_hash_rgba(const uint32_t *rgba, int width, int height);

/* Selective checkerboard anti-dither pass (GDAPT-style).
 * Smooths alternating 2-color checkerboard dithering while keeping sharp edges intact.
 * src and dst may not alias; both are width * height RGBA8888 (0xAABBGGRR). */
void ds_upscale_gdapt(const uint32_t *src, uint32_t *dst, int width, int height);

/* MMPX 2x style-preserving pixel-art magnification.
 * dst must hold (width * 2) * (height * 2) uint32_t pixels. */
void ds_upscale_mmpx_2x(const uint32_t *src, uint32_t *dst, int width, int height);

/* xBR 2x edge-directed perceptual pixel-art upscaler.
 * dst must hold (width * 2) * (height * 2) uint32_t pixels. */
void ds_upscale_xbr_2x(const uint32_t *src, uint32_t *dst, int width, int height);

/* Dispatch helper: upscales src (width x height) into dst according to mode.
 * Returns true on success and writes output dimensions to out_w / out_h. */
bool ds_upscale_apply(DsUpscalerMode mode,
                      const uint32_t *src, int width, int height,
                      uint32_t *dst, int *out_w, int *out_h);

/* 2x2 box-filter downsample for mipmap generation (alpha-aware).
 * dst must hold max(1, width/2) * max(1, height/2) uint32_t pixels. */
void ds_downsample_2x_box(const uint32_t *src, int width, int height, uint32_t *dst);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_GFX_UPSCALER_H */
