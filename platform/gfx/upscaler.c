#include "upscaler.h"

#include <stdlib.h>
#include <string.h>

const char *ds_upscaler_name(DsUpscalerMode mode) {
    switch (mode) {
    case DS_UPSCALE_MMPX_2X:       return "MMPX 2X";
    case DS_UPSCALE_XBR_2X:        return "XBR 2X";
    case DS_UPSCALE_GDAPT_MMPX_2X: return "ANTI-DITHER + MMPX 2X";
    case DS_UPSCALE_NONE:
    default:                       return "NATIVE 1X";
    }
}

int ds_upscaler_factor(DsUpscalerMode mode) {
    return (mode == DS_UPSCALE_NONE) ? 1 : 2;
}

uint64_t ds_upscale_hash_rgba(const uint32_t *rgba, int width, int height) {
    if (!rgba || width <= 0 || height <= 0) return 0ULL;
    size_t count = (size_t)width * (size_t)height;
    uint64_t h = 14695981039346656037ULL;
    /* Process 2 pixels (64-bit) per step when possible for speed. */
    size_t i = 0;
    for (; i + 1u < count; i += 2u) {
        uint64_t pair = (uint64_t)rgba[i] | ((uint64_t)rgba[i + 1u] << 32);
        h ^= pair;
        h *= 1099511628211ULL;
    }
    if (i < count) {
        h ^= (uint64_t)rgba[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static inline uint32_t sample_clamped(const uint32_t *src, int w, int h, int x, int y) {
    if (x < 0) x = 0;
    else if (x >= w) x = w - 1;
    if (y < 0) y = 0;
    else if (y >= h) y = h - 1;
    return src[y * w + x];
}

/* Perceptual luma (0..255 * 256) for RGBA8888 (0xAABBGGRR).
 * Transparent pixels get a high luma sentinel so opaque edges dominate. */
static inline uint32_t pixel_luma(uint32_t c) {
    uint32_t a = (c >> 24) & 0xFFu;
    if (a == 0u) return 0x10000u;
    uint32_t r = c & 0xFFu;
    uint32_t g = (c >> 8) & 0xFFu;
    uint32_t b = (c >> 16) & 0xFFu;
    return r * 77u + g * 150u + b * 29u;
}

/* Weighted RGB+A blend: (a * wa + b * wb) / (wa + wb). */
static inline uint32_t blend_rgba(uint32_t c0, uint32_t c1, uint32_t w0, uint32_t w1) {
    if (c0 == c1) return c0;
    uint32_t sum = w0 + w1;
    uint32_t half = sum >> 1;
    uint32_t r = (((c0 & 0xFFu) * w0 + (c1 & 0xFFu) * w1) + half) / sum;
    uint32_t g = ((((c0 >> 8) & 0xFFu) * w0 + ((c1 >> 8) & 0xFFu) * w1) + half) / sum;
    uint32_t b = ((((c0 >> 16) & 0xFFu) * w0 + ((c1 >> 16) & 0xFFu) * w1) + half) / sum;
    uint32_t a = ((((c0 >> 24) & 0xFFu) * w0 + ((c1 >> 24) & 0xFFu) * w1) + half) / sum;
    return r | (g << 8) | (b << 16) | (a << 24);
}

static inline uint32_t blend_half(uint32_t c0, uint32_t c1) {
    /* Fast bit-exact 50/50 blend across all 4 bytes without overflow. */
    return ((c0 & 0xFEFEFEFEu) >> 1) + ((c1 & 0xFEFEFEFEu) >> 1) + (c0 & c1 & 0x01010101u);
}

static inline bool all_eq2(uint32_t b, uint32_t a0, uint32_t a1) {
    return (b == a0) && (b == a1);
}

static inline bool all_eq3(uint32_t b, uint32_t a0, uint32_t a1, uint32_t a2) {
    return (b == a0) && (b == a1) && (b == a2);
}

static inline bool all_eq4(uint32_t b, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    return (b == a0) && (b == a1) && (b == a2) && (b == a3);
}

static inline bool any_eq3(uint32_t b, uint32_t a0, uint32_t a1, uint32_t a2) {
    return (b == a0) || (b == a1) || (b == a2);
}

static inline bool none_eq2(uint32_t b, uint32_t a0, uint32_t a1) {
    return (b != a0) && (b != a1);
}

static inline bool none_eq4(uint32_t b, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    return (b != a0) && (b != a1) && (b != a2) && (b != a3);
}

/* Perceptual YCbCr distance metric used by xBR (fast integer arithmetic). */
static inline uint32_t ycbcr_dist(uint32_t c0, uint32_t c1) {
    if (c0 == c1) return 0u;
    int r0 = (int)(c0 & 0xFFu),         r1 = (int)(c1 & 0xFFu);
    int g0 = (int)((c0 >> 8) & 0xFFu),  g1 = (int)((c1 >> 8) & 0xFFu);
    int b0 = (int)((c0 >> 16) & 0xFFu), b1 = (int)((c1 >> 16) & 0xFFu);
    int a0 = (int)((c0 >> 24) & 0xFFu), a1 = (int)((c1 >> 24) & 0xFFu);

    int dr = r0 - r1;
    int dg = g0 - g1;
    int db = b0 - b1;
    int da = a0 - a1;

    int dy  = ( 299 * dr + 587 * dg + 114 * db) / 1000;
    int du  = (-169 * dr - 331 * dg + 500 * db) / 1000;
    int dv  = ( 500 * dr - 419 * dg -  81 * db) / 1000;

    uint32_t ay = (uint32_t)(dy < 0 ? -dy : dy);
    uint32_t au = (uint32_t)(du < 0 ? -du : du);
    uint32_t av = (uint32_t)(dv < 0 ? -dv : dv);
    uint32_t aa = (uint32_t)(da < 0 ? -da : da);

    return ay * 48u + au * 7u + av * 6u + aa * 48u;
}

/* Selective checkerboard anti-dither (GDAPT-style):
 * Detects 2x2 / 3x3 alternating checkerboard patterns (common on DS 2D art & gradients)
 * and blends only those pixels with their cardinal neighbors, leaving text and lines crisp. */
void ds_upscale_gdapt(const uint32_t *src, uint32_t *dst, int width, int height) {
    if (!src || !dst || width <= 0 || height <= 0) return;

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            uint32_t c = src[y * width + x];
            if (x == 0 || y == 0 || x == width - 1 || y == height - 1) {
                dst[y * width + x] = c;
                continue;
            }
            uint32_t u  = src[(y - 1) * width + x];
            uint32_t d  = src[(y + 1) * width + x];
            uint32_t l  = src[y * width + (x - 1)];
            uint32_t r  = src[y * width + (x + 1)];
            uint32_t ul = src[(y - 1) * width + (x - 1)];
            uint32_t ur = src[(y - 1) * width + (x + 1)];
            uint32_t dl = src[(y + 1) * width + (x - 1)];
            uint32_t dr = src[(y + 1) * width + (x + 1)];

            /* Check for classic 2-color checkerboard:
             * center matches diagonals, and differs from matching cardinals. */
            bool is_checker = false;
            uint32_t mate = c;

            if (c != u && u == d && l == r && u == l &&
                (c == ul || c == ur || c == dl || c == dr)) {
                is_checker = true;
                mate = u;
            } else if (c != l && l == r && c == ul && c == dl && l == u) {
                is_checker = true;
                mate = l;
            } else if (c != u && u == d && c == ul && c == ur && u == l) {
                is_checker = true;
                mate = u;
            }

            if (is_checker && ycbcr_dist(c, mate) < 6000u) {
                dst[y * width + x] = blend_half(c, mate);
            } else {
                dst[y * width + x] = c;
            }
        }
    }
}

/* Style-preserving 2x pixel-art magnification (MMPX rules by McGuire & Gagiu, 2021).
 * Evaluates 3x3 + 4-diamond neighborhood to reconstruct 1:1 diagonals, 2:1 slopes,
 * intersections, and sharp corners without blobby artifacts. */
void ds_upscale_mmpx_2x(const uint32_t *src, uint32_t *dst, int width, int height) {
    if (!src || !dst || width <= 0 || height <= 0) return;
    int dst_w = width * 2;

    for (int y = 0; y < height; ++y) {
        uint32_t *row0 = dst + (size_t)(y * 2) * (size_t)dst_w;
        uint32_t *row1 = row0 + dst_w;

        for (int x = 0; x < width; ++x) {
            uint32_t E = src[y * width + x];
            uint32_t A = sample_clamped(src, width, height, x - 1, y - 1);
            uint32_t B = sample_clamped(src, width, height, x,     y - 1);
            uint32_t C = sample_clamped(src, width, height, x + 1, y - 1);
            uint32_t D = sample_clamped(src, width, height, x - 1, y);
            uint32_t F = sample_clamped(src, width, height, x + 1, y);
            uint32_t G = sample_clamped(src, width, height, x - 1, y + 1);
            uint32_t H = sample_clamped(src, width, height, x,     y + 1);
            uint32_t I = sample_clamped(src, width, height, x + 1, y + 1);

            uint32_t J = E, K = E, L = E, M = E;

            if ((A ^ E) | (B ^ E) | (C ^ E) | (D ^ E) | (F ^ E) | (G ^ E) | (H ^ E) | (I ^ E)) {
                uint32_t P = sample_clamped(src, width, height, x,     y - 2);
                uint32_t S = sample_clamped(src, width, height, x,     y + 2);
                uint32_t Q = sample_clamped(src, width, height, x - 2, y);
                uint32_t R = sample_clamped(src, width, height, x + 2, y);

                uint32_t Bl = pixel_luma(B);
                uint32_t Dl = pixel_luma(D);
                uint32_t El = pixel_luma(E);
                uint32_t Fl = pixel_luma(F);
                uint32_t Hl = pixel_luma(H);

                /* 1:1 slope rules */
                if ((D == B && D != H && D != F) && (El >= Dl || E == A) && any_eq3(E, A, C, G) && ((El < Dl) || A != D || E != P || E != Q)) J = D;
                if ((B == F && B != D && B != H) && (El >= Bl || E == C) && any_eq3(E, A, C, I) && ((El < Bl) || C != B || E != P || E != R)) K = B;
                if ((H == D && H != F && H != B) && (El >= Hl || E == G) && any_eq3(E, A, G, I) && ((El < Hl) || G != H || E != S || E != Q)) L = H;
                if ((F == H && F != B && F != D) && (El >= Fl || E == I) && any_eq3(E, C, G, I) && ((El < Fl) || I != H || E != R || E != S)) M = F;

                /* Intersection rules */
                if ((E != F && all_eq4(E, C, I, D, Q) && all_eq2(F, B, H)) && (F != sample_clamped(src, width, height, x + 3, y))) {
                    K = M = F;
                }
                if ((E != D && all_eq4(E, A, G, F, R) && all_eq2(D, B, H)) && (D != sample_clamped(src, width, height, x - 3, y))) {
                    J = L = D;
                }
                if ((E != H && all_eq4(E, G, I, B, P) && all_eq2(H, D, F)) && (H != sample_clamped(src, width, height, x, y + 3))) {
                    L = M = H;
                }
                if ((E != B && all_eq4(E, A, C, H, S) && all_eq2(B, D, F)) && (B != sample_clamped(src, width, height, x, y - 3))) {
                    J = K = B;
                }
                if (Bl < El && all_eq4(E, G, H, I, S) && none_eq4(E, A, D, C, F)) {
                    J = K = B;
                }
                if (Hl < El && all_eq4(E, A, B, C, P) && none_eq4(E, D, G, I, F)) {
                    L = M = H;
                }
                if (Fl < El && all_eq4(E, A, D, G, Q) && none_eq4(E, B, C, I, H)) {
                    K = M = F;
                }
                if (Dl < El && all_eq4(E, C, F, I, R) && none_eq4(E, B, A, G, H)) {
                    J = L = D;
                }

                /* 2:1 slope rules */
                if (H != B) {
                    if (H != A && H != E && H != C) {
                        if (all_eq3(H, G, F, R) && none_eq2(H, D, sample_clamped(src, width, height, x + 2, y - 1))) L = M;
                        if (all_eq3(H, I, D, Q) && none_eq2(H, F, sample_clamped(src, width, height, x - 2, y - 1))) M = L;
                    }
                    if (B != I && B != G && B != E) {
                        if (all_eq3(B, A, F, R) && none_eq2(B, D, sample_clamped(src, width, height, x + 2, y + 1))) J = K;
                        if (all_eq3(B, C, D, Q) && none_eq2(B, F, sample_clamped(src, width, height, x - 2, y + 1))) K = J;
                    }
                }
                if (F != D) {
                    if (D != I && D != E && D != C) {
                        if (all_eq3(D, A, H, S) && none_eq2(D, B, sample_clamped(src, width, height, x + 1, y + 2))) J = L;
                        if (all_eq3(D, G, B, P) && none_eq2(D, H, sample_clamped(src, width, height, x + 1, y - 2))) L = J;
                    }
                    if (F != E && F != A && F != G) {
                        if (all_eq3(F, C, H, S) && none_eq2(F, B, sample_clamped(src, width, height, x - 1, y + 2))) K = M;
                        if (all_eq3(F, I, B, P) && none_eq2(F, H, sample_clamped(src, width, height, x - 1, y - 2))) M = K;
                    }
                }
            }

            int ox = x * 2;
            row0[ox]     = J;
            row0[ox + 1] = K;
            row1[ox]     = L;
            row1[ox + 1] = M;
        }
    }
}

/* xBR 2x corner evaluation helper: blends corner pixel `out` when a diagonal edge
 * passes across the (f, h) corner of center pixel `e`. */
static inline void xbr_corner(uint32_t *out,
                              uint32_t e, uint32_t b, uint32_t d, uint32_t f, uint32_t h,
                              uint32_t a, uint32_t c, uint32_t g, uint32_t i,
                              uint32_t f4, uint32_t h5, uint32_t i4, uint32_t i5) {
    if (e == f || e == h) return;

    uint32_t e_edge = ycbcr_dist(e, c) + ycbcr_dist(e, g) + ycbcr_dist(i, h5) + ycbcr_dist(i, f4) + 4u * ycbcr_dist(h, f);
    uint32_t i_edge = ycbcr_dist(h, d) + ycbcr_dist(h, i5) + ycbcr_dist(f, i4) + ycbcr_dist(f, b) + 4u * ycbcr_dist(e, i);

    if (e_edge < i_edge) {
        uint32_t px = (ycbcr_dist(e, f) <= ycbcr_dist(e, h)) ? f : h;
        uint32_t df = ycbcr_dist(e, g);
        uint32_t dh = ycbcr_dist(e, c);
        bool left_edge  = (df * 2u <= dh) && (e != g) && (d != g);
        bool up_edge    = (dh * 2u <= df) && (e != c) && (b != c);
        if (left_edge || up_edge) {
            *out = blend_rgba(px, *out, 3u, 1u); /* 75% edge color */
        } else {
            *out = blend_half(px, *out);         /* 50% smooth diagonal */
        }
    }
    (void)a;
}

/* xBR 2x edge-directed perceptual pixel-art upscaler (5x5 neighborhood). */
void ds_upscale_xbr_2x(const uint32_t *src, uint32_t *dst, int width, int height) {
    if (!src || !dst || width <= 0 || height <= 0) return;
    int dst_w = width * 2;

    for (int y = 0; y < height; ++y) {
        uint32_t *row0 = dst + (size_t)(y * 2) * (size_t)dst_w;
        uint32_t *row1 = row0 + dst_w;

        for (int x = 0; x < width; ++x) {
            uint32_t e  = src[y * width + x];
            uint32_t a  = sample_clamped(src, width, height, x - 1, y - 1);
            uint32_t b  = sample_clamped(src, width, height, x,     y - 1);
            uint32_t c  = sample_clamped(src, width, height, x + 1, y - 1);
            uint32_t d  = sample_clamped(src, width, height, x - 1, y);
            uint32_t f  = sample_clamped(src, width, height, x + 1, y);
            uint32_t g  = sample_clamped(src, width, height, x - 1, y + 1);
            uint32_t h  = sample_clamped(src, width, height, x,     y + 1);
            uint32_t i  = sample_clamped(src, width, height, x + 1, y + 1);

            uint32_t e0 = e, e1 = e, e2 = e, e3 = e;

            if ((a ^ e) | (b ^ e) | (c ^ e) | (d ^ e) | (f ^ e) | (g ^ e) | (h ^ e) | (i ^ e)) {
                uint32_t a1 = sample_clamped(src, width, height, x - 1, y - 2);
                uint32_t b1 = sample_clamped(src, width, height, x,     y - 2);
                uint32_t c1 = sample_clamped(src, width, height, x + 1, y - 2);
                uint32_t a0 = sample_clamped(src, width, height, x - 2, y - 1);
                uint32_t d0 = sample_clamped(src, width, height, x - 2, y);
                uint32_t g0 = sample_clamped(src, width, height, x - 2, y + 1);
                uint32_t c4 = sample_clamped(src, width, height, x + 2, y - 1);
                uint32_t f4 = sample_clamped(src, width, height, x + 2, y);
                uint32_t i4 = sample_clamped(src, width, height, x + 2, y + 1);
                uint32_t g5 = sample_clamped(src, width, height, x - 1, y + 2);
                uint32_t h5 = sample_clamped(src, width, height, x,     y + 2);
                uint32_t i5 = sample_clamped(src, width, height, x + 1, y + 2);

                /* Bottom-right corner (e3) */
                xbr_corner(&e3, e, b, d, f, h, a, c, g, i, f4, h5, i4, i5);
                /* Top-right corner (e1) — rotated 90 deg CCW */
                xbr_corner(&e1, e, d, h, b, f, g, a, i, c, b1, f4, c1, c4);
                /* Top-left corner (e0) — rotated 180 deg */
                xbr_corner(&e0, e, h, f, d, b, i, g, c, a, d0, b1, a0, a1);
                /* Bottom-left corner (e2) — rotated 90 deg CW */
                xbr_corner(&e2, e, f, b, h, d, c, i, a, g, h5, d0, g5, g0);
            }

            int ox = x * 2;
            row0[ox]     = e0;
            row0[ox + 1] = e1;
            row1[ox]     = e2;
            row1[ox + 1] = e3;
        }
    }
}

bool ds_upscale_apply(DsUpscalerMode mode,
                      const uint32_t *src, int width, int height,
                      uint32_t *dst, int *out_w, int *out_h) {
    if (!src || !dst || width <= 0 || height <= 0) return false;

    switch (mode) {
    case DS_UPSCALE_NONE:
        memcpy(dst, src, (size_t)width * (size_t)height * sizeof(uint32_t));
        if (out_w) *out_w = width;
        if (out_h) *out_h = height;
        return true;

    case DS_UPSCALE_MMPX_2X:
        ds_upscale_mmpx_2x(src, dst, width, height);
        if (out_w) *out_w = width * 2;
        if (out_h) *out_h = height * 2;
        return true;

    case DS_UPSCALE_XBR_2X:
        ds_upscale_xbr_2x(src, dst, width, height);
        if (out_w) *out_w = width * 2;
        if (out_h) *out_h = height * 2;
        return true;

    case DS_UPSCALE_GDAPT_MMPX_2X: {
        uint32_t *tmp = (uint32_t *)malloc((size_t)width * (size_t)height * sizeof(uint32_t));
        if (!tmp) return false;
        ds_upscale_gdapt(src, tmp, width, height);
        ds_upscale_mmpx_2x(tmp, dst, width, height);
        free(tmp);
        if (out_w) *out_w = width * 2;
        if (out_h) *out_h = height * 2;
        return true;
    }

    default:
        return false;
    }
}

void ds_downsample_2x_box(const uint32_t *src, int width, int height, uint32_t *dst) {
    if (!src || !dst || width <= 0 || height <= 0) return;
    int dw = (width > 1) ? (width / 2) : 1;
    int dh = (height > 1) ? (height / 2) : 1;

    for (int y = 0; y < dh; ++y) {
        int sy0 = y * 2;
        int sy1 = (sy0 + 1 < height) ? (sy0 + 1) : sy0;
        for (int x = 0; x < dw; ++x) {
            int sx0 = x * 2;
            int sx1 = (sx0 + 1 < width) ? (sx0 + 1) : sx0;

            uint32_t p[4] = {
                src[sy0 * width + sx0],
                src[sy0 * width + sx1],
                src[sy1 * width + sx0],
                src[sy1 * width + sx1]
            };

            uint32_t r = 0, g = 0, b = 0, a = 0, wsum = 0;
            for (int k = 0; k < 4; ++k) {
                uint32_t pk = p[k];
                uint32_t ak = (pk >> 24) & 0xFFu;
                a += ak;
                if (ak > 0u) {
                    r += (pk & 0xFFu) * ak;
                    g += ((pk >> 8) & 0xFFu) * ak;
                    b += ((pk >> 16) & 0xFFu) * ak;
                    wsum += ak;
                }
            }
            uint32_t oa = (a + 2u) >> 2;
            uint32_t or_ = wsum ? ((r + (wsum >> 1)) / wsum) : 0u;
            uint32_t og  = wsum ? ((g + (wsum >> 1)) / wsum) : 0u;
            uint32_t ob  = wsum ? ((b + (wsum >> 1)) / wsum) : 0u;
            dst[y * dw + x] = or_ | (og << 8) | (ob << 16) | (oa << 24);
        }
    }
}
