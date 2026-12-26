#include "nitro/fx.h"
#include "nds_rom.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

void FX_Init(void) {
}

fx32 FX_Mul(fx32 v1, fx32 v2) {
    s64 prod = (s64)v1 * (s64)v2;
    return (fx32)((prod + (1LL << (FX32_SHIFT - 1))) >> FX32_SHIFT);
}

fx32 FX_Div(fx32 numer, fx32 denom) {
    if (denom == 0) {
        return (numer >= 0) ? 0x7FFFFFFF : (fx32)0x80000000;
    }
    s64 num = ((s64)numer) << FX32_SHIFT;
    return (fx32)(num / (s64)denom);
}

fx32 FX_Inv(fx32 denom) {
    return FX_Div(FX32_ONE, denom);
}

fx32 FX_Sqrt(fx32 x) {
    if (x <= 0) {
        return 0;
    }
    double val = (double)x / 4096.0;
    return (fx32)llround(sqrt(val) * 4096.0);
}

fx16 FX_SinIdx(int idx) {
    double rad = ((double)(idx & 0xFFFF) * (2.0 * M_PI)) / 65536.0;
    long v = lround(sin(rad) * 4096.0);
    if (v > 4096) v = 4096;
    if (v < -4096) v = -4096;
    return (fx16)v;
}

fx16 FX_CosIdx(int idx) {
    double rad = ((double)(idx & 0xFFFF) * (2.0 * M_PI)) / 65536.0;
    long v = lround(cos(rad) * 4096.0);
    if (v > 4096) v = 4096;
    if (v < -4096) v = -4096;
    return (fx16)v;
}

u16 FX_AtanIdx(fx32 x) {
    double rad = atan((double)x / 4096.0);
    double idx = (rad * 65536.0) / (2.0 * M_PI);
    return (u16)((s32)llround(idx) & 0xFFFF);
}

u16 FX_Atan2Idx(fx32 y, fx32 x) {
    double rad = atan2((double)y, (double)x);
    double idx = (rad * 65536.0) / (2.0 * M_PI);
    return (u16)((s32)llround(idx) & 0xFFFF);
}

void VEC_Add(const VecFx32 *a, const VecFx32 *b, VecFx32 *ab) {
    ab->x = a->x + b->x;
    ab->y = a->y + b->y;
    ab->z = a->z + b->z;
}

void VEC_Subtract(const VecFx32 *a, const VecFx32 *b, VecFx32 *ab) {
    ab->x = a->x - b->x;
    ab->y = a->y - b->y;
    ab->z = a->z - b->z;
}

fx32 VEC_DotProduct(const VecFx32 *a, const VecFx32 *b) {
    s64 sum = (s64)a->x * b->x + (s64)a->y * b->y + (s64)a->z * b->z;
    return (fx32)((sum + (1LL << (FX32_SHIFT - 1))) >> FX32_SHIFT);
}

void VEC_CrossProduct(const VecFx32 *a, const VecFx32 *b, VecFx32 *axb) {
    VecFx32 r;
    r.x = (fx32)((((s64)a->y * b->z - (s64)a->z * b->y) + FX32_HALF) >> FX32_SHIFT);
    r.y = (fx32)((((s64)a->z * b->x - (s64)a->x * b->z) + FX32_HALF) >> FX32_SHIFT);
    r.z = (fx32)((((s64)a->x * b->y - (s64)a->y * b->x) + FX32_HALF) >> FX32_SHIFT);
    *axb = r;
}

fx32 VEC_Mag(const VecFx32 *v) {
    double dx = (double)v->x;
    double dy = (double)v->y;
    double dz = (double)v->z;
    return (fx32)llround(sqrt(dx * dx + dy * dy + dz * dz));
}

void VEC_Normalize(const VecFx32 *pSrc, VecFx32 *pDst) {
    fx32 mag = VEC_Mag(pSrc);
    if (mag == 0) {
        pDst->x = pDst->y = pDst->z = 0;
        return;
    }
    pDst->x = FX_Div(pSrc->x, mag);
    pDst->y = FX_Div(pSrc->y, mag);
    pDst->z = FX_Div(pSrc->z, mag);
}

fx32 VEC_Distance(const VecFx32 *v1, const VecFx32 *v2) {
    VecFx32 d;
    VEC_Subtract(v1, v2, &d);
    return VEC_Mag(&d);
}

void MTX_Identity22(MtxFx22 *pDst) {
    memset(pDst, 0, sizeof(*pDst));
    pDst->m[0][0] = FX32_ONE;
    pDst->m[1][1] = FX32_ONE;
}

void MTX_Identity33(MtxFx33 *pDst) {
    memset(pDst, 0, sizeof(*pDst));
    pDst->m[0][0] = FX32_ONE;
    pDst->m[1][1] = FX32_ONE;
    pDst->m[2][2] = FX32_ONE;
}

void MTX_Identity43(MtxFx43 *pDst) {
    memset(pDst, 0, sizeof(*pDst));
    pDst->m[0][0] = FX32_ONE;
    pDst->m[1][1] = FX32_ONE;
    pDst->m[2][2] = FX32_ONE;
}

void MTX_Identity44(MtxFx44 *pDst) {
    memset(pDst, 0, sizeof(*pDst));
    pDst->m[0][0] = FX32_ONE;
    pDst->m[1][1] = FX32_ONE;
    pDst->m[2][2] = FX32_ONE;
    pDst->m[3][3] = FX32_ONE;
}

void MTX_Concat22(const MtxFx22 *a, const MtxFx22 *b, MtxFx22 *ab) {
    MtxFx22 r;
    for (int i = 0; i < 2; ++i) {
        for (int j = 0; j < 2; ++j) {
            s64 sum = (s64)a->m[i][0] * b->m[0][j] + (s64)a->m[i][1] * b->m[1][j];
            r.m[i][j] = (fx32)((sum + FX32_HALF) >> FX32_SHIFT);
        }
    }
    *ab = r;
}

void MTX_Concat33(const MtxFx33 *a, const MtxFx33 *b, MtxFx33 *ab) {
    MtxFx33 r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            s64 sum = (s64)a->m[i][0] * b->m[0][j]
                    + (s64)a->m[i][1] * b->m[1][j]
                    + (s64)a->m[i][2] * b->m[2][j];
            r.m[i][j] = (fx32)((sum + FX32_HALF) >> FX32_SHIFT);
        }
    }
    *ab = r;
}

void MTX_Concat43(const MtxFx43 *a, const MtxFx43 *b, MtxFx43 *ab) {
    MtxFx43 r;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            s64 sum = (s64)a->m[i][0] * b->m[0][j]
                    + (s64)a->m[i][1] * b->m[1][j]
                    + (s64)a->m[i][2] * b->m[2][j];
            r.m[i][j] = (fx32)((sum + FX32_HALF) >> FX32_SHIFT);
        }
    }
    for (int j = 0; j < 3; ++j) {
        s64 sum = (s64)a->m[3][0] * b->m[0][j]
                + (s64)a->m[3][1] * b->m[1][j]
                + (s64)a->m[3][2] * b->m[2][j];
        r.m[3][j] = (fx32)((sum + FX32_HALF) >> FX32_SHIFT) + b->m[3][j];
    }
    *ab = r;
}

void MTX_Concat44(const MtxFx44 *a, const MtxFx44 *b, MtxFx44 *ab) {
    MtxFx44 r;
    for (int i = 0; i < 4; ++i) {
        for (int j = 0; j < 4; ++j) {
            s64 sum = (s64)a->m[i][0] * b->m[0][j]
                    + (s64)a->m[i][1] * b->m[1][j]
                    + (s64)a->m[i][2] * b->m[2][j]
                    + (s64)a->m[i][3] * b->m[3][j];
            r.m[i][j] = (fx32)((sum + FX32_HALF) >> FX32_SHIFT);
        }
    }
    *ab = r;
}

void MTX_TransApply43(const MtxFx43 *pSrc, MtxFx43 *pDst, fx32 x, fx32 y, fx32 z) {
    MtxFx43 r = *pSrc;
    for (int j = 0; j < 3; ++j) {
        s64 delta = (s64)x * pSrc->m[0][j] + (s64)y * pSrc->m[1][j] + (s64)z * pSrc->m[2][j];
        r.m[3][j] = pSrc->m[3][j] + (fx32)((delta + FX32_HALF) >> FX32_SHIFT);
    }
    *pDst = r;
}

void MTX_ScaleApply43(const MtxFx43 *pSrc, MtxFx43 *pDst, fx32 x, fx32 y, fx32 z) {
    MtxFx43 r = *pSrc;
    for (int j = 0; j < 3; ++j) {
        r.m[0][j] = FX_Mul(pSrc->m[0][j], x);
        r.m[1][j] = FX_Mul(pSrc->m[1][j], y);
        r.m[2][j] = FX_Mul(pSrc->m[2][j], z);
    }
    *pDst = r;
}

void MTX_MultVec43(const VecFx32 *vec, const MtxFx43 *m, VecFx32 *dst) {
    VecFx32 r;
    r.x = (fx32)((((s64)vec->x * m->m[0][0] + (s64)vec->y * m->m[1][0] + (s64)vec->z * m->m[2][0]) + FX32_HALF) >> FX32_SHIFT) + m->m[3][0];
    r.y = (fx32)((((s64)vec->x * m->m[0][1] + (s64)vec->y * m->m[1][1] + (s64)vec->z * m->m[2][1]) + FX32_HALF) >> FX32_SHIFT) + m->m[3][1];
    r.z = (fx32)((((s64)vec->x * m->m[0][2] + (s64)vec->y * m->m[1][2] + (s64)vec->z * m->m[2][2]) + FX32_HALF) >> FX32_SHIFT) + m->m[3][2];
    *dst = r;
}

u32 MATH_CountLeadingZeros(u32 x) {
    if (x == 0) {
        return 32;
    }
    u32 n = 0;
    while ((x & 0x80000000u) == 0) {
        n++;
        x <<= 1;
    }
    return n;
}

u16 MATH_CalcCRC16(const void *data, u32 dataLength) {
    return nds_crc16((const uint8_t *)data, dataLength);
}
