#ifndef NINTENDOGS_NITRO_FX_H
#define NINTENDOGS_NITRO_FX_H

#include "nitro/types.h"

#ifdef __cplusplus
extern "C" {
#endif

void FX_Init(void);

fx32 FX_Mul(fx32 v1, fx32 v2);
fx32 FX_Div(fx32 numer, fx32 denom);
fx32 FX_Inv(fx32 denom);
fx32 FX_Sqrt(fx32 x);

/* Angle index: 0..65535 maps to 0..2*pi radians. */
fx16 FX_SinIdx(int idx);
fx16 FX_CosIdx(int idx);
u16 FX_AtanIdx(fx32 x);
u16 FX_Atan2Idx(fx32 y, fx32 x);

/* Vector math */
void VEC_Add(const VecFx32 *a, const VecFx32 *b, VecFx32 *ab);
void VEC_Subtract(const VecFx32 *a, const VecFx32 *b, VecFx32 *ab);
fx32 VEC_DotProduct(const VecFx32 *a, const VecFx32 *b);
void VEC_CrossProduct(const VecFx32 *a, const VecFx32 *b, VecFx32 *axb);
fx32 VEC_Mag(const VecFx32 *v);
void VEC_Normalize(const VecFx32 *pSrc, VecFx32 *pDst);
fx32 VEC_Distance(const VecFx32 *v1, const VecFx32 *v2);

/* Matrix math */
void MTX_Identity22(MtxFx22 *pDst);
void MTX_Identity33(MtxFx33 *pDst);
void MTX_Identity43(MtxFx43 *pDst);
void MTX_Identity44(MtxFx44 *pDst);

void MTX_Concat22(const MtxFx22 *a, const MtxFx22 *b, MtxFx22 *ab);
void MTX_Concat33(const MtxFx33 *a, const MtxFx33 *b, MtxFx33 *ab);
void MTX_Concat43(const MtxFx43 *a, const MtxFx43 *b, MtxFx43 *ab);
void MTX_Concat44(const MtxFx44 *a, const MtxFx44 *b, MtxFx44 *ab);

void MTX_TransApply43(const MtxFx43 *pSrc, MtxFx43 *pDst, fx32 x, fx32 y, fx32 z);
void MTX_ScaleApply43(const MtxFx43 *pSrc, MtxFx43 *pDst, fx32 x, fx32 y, fx32 z);
void MTX_MultVec43(const VecFx32 *vec, const MtxFx43 *m, VecFx32 *dst);

/* MATH utilities */
u32 MATH_CountLeadingZeros(u32 x);
u16 MATH_CalcCRC16(const void *data, u32 dataLength);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_NITRO_FX_H */
