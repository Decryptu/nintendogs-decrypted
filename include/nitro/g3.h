#ifndef NINTENDOGS_NITRO_G3_H
#define NINTENDOGS_NITRO_G3_H

#include "nitro/types.h"
#include "nitro/fx.h"
#include "nitro/gx.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum GXMtxMode {
    GX_MTXMODE_PROJECTION      = 0,
    GX_MTXMODE_POSITION        = 1,
    GX_MTXMODE_POSITION_VECTOR = 2,
    GX_MTXMODE_TEXTURE         = 3
} GXMtxMode;

typedef enum GXBegin {
    GX_BEGIN_TRIANGLES      = 0,
    GX_BEGIN_QUADS          = 1,
    GX_BEGIN_TRIANGLE_STRIP = 2,
    GX_BEGIN_QUAD_STRIP     = 3
} GXBegin;

typedef enum GXCull {
    GX_CULL_ALL   = 0,
    GX_CULL_FRONT = 1,
    GX_CULL_BACK  = 2,
    GX_CULL_NONE  = 3
} GXCull;

typedef enum GXPolygonMode {
    GX_POLYGONMODE_MODULATE = 0,
    GX_POLYGONMODE_DECAL    = 1,
    GX_POLYGONMODE_TOON     = 2,
    GX_POLYGONMODE_SHADOW   = 3
} GXPolygonMode;

typedef enum GXTexFmt {
    GX_TEXFMT_NONE    = 0,
    GX_TEXFMT_A3I5    = 1,
    GX_TEXFMT_PLTT4   = 2,
    GX_TEXFMT_PLTT16  = 3,
    GX_TEXFMT_PLTT256 = 4,
    GX_TEXFMT_COMP4x4 = 5,
    GX_TEXFMT_A5I3    = 6,
    GX_TEXFMT_DIRECT  = 7
} GXTexFmt;

typedef enum GXLightId {
    GX_LIGHTID_0 = 0,
    GX_LIGHTID_1 = 1,
    GX_LIGHTID_2 = 2,
    GX_LIGHTID_3 = 3
} GXLightId;

/* Matrix stack operations */
void G3_MtxMode(GXMtxMode mode);
void G3_PushMtx(void);
void G3_PopMtx(int num);
void G3_StoreMtx(int num);
void G3_RestoreMtx(int num);
void G3_Identity(void);
void G3_LoadMtx44(const MtxFx44 *m);
void G3_LoadMtx43(const MtxFx43 *m);
void G3_MultMtx44(const MtxFx44 *m);
void G3_MultMtx43(const MtxFx43 *m);
void G3_Scale(fx32 x, fx32 y, fx32 z);
void G3_Translate(fx32 x, fx32 y, fx32 z);

/* Camera & projection helpers */
void G3_PerspectiveW(fx32 fovySin, fx32 fovyCos, fx32 aspect, fx32 n, fx32 f, fx32 scaleW, BOOL draw);
void G3_OrthoW(fx32 t, fx32 b, fx32 l, fx32 r, fx32 n, fx32 f, fx32 scaleW, BOOL draw);
void G3_LookAt(const VecFx32 *camPos, const VecFx32 *camUp, const VecFx32 *target, MtxFx43 *mtx);

/* Geometry submission */
void G3_Begin(GXBegin primitive);
void G3_End(void);
void G3_Vtx(fx16 x, fx16 y, fx16 z);
void G3_Vtx10(fx16 x, fx16 y, fx16 z);
void G3_Normal(fx16 x, fx16 y, fx16 z);
void G3_Color(u16 rgb555);
void G3_TexCoord(fx32 s, fx32 t);

/* Polygon, material, texture & lighting state */
void G3_PolygonAttr(int lightMask, GXPolygonMode polyMode, GXCull cullMode,
                    int polygonID, int alpha, int misc);
void G3_TexImageParam(GXTexFmt texFmt, int repeat, int flip,
                      int width, int height, int pltt0Transparent, u32 texAddr);
void G3_TexPlttBase(u32 addr, GXTexFmt texFmt);
void G3_MaterialColorDiffAmb(u16 diffuse, u16 ambient, BOOL IsSetVtxColor);
void G3_MaterialColorSpecEmi(u16 specular, u16 emission, BOOL IsShininess);
void G3_LightVector(GXLightId lightID, fx16 x, fx16 y, fx16 z);
void G3_LightColor(GXLightId lightID, u16 rgb555);

/* Global 3D engine state */
void G3X_SetClearColor(u16 rgb555, int alpha, int depth, int polygonID, BOOL fog);
void G3X_SetToonTable(const u16 *rgb555_table32);
void G3X_SetEdgeColorTable(const u16 *rgb555_table8);
void G3X_AlphaTest(BOOL enable, int ref);
void G3X_AlphaBlend(BOOL enable);
void G3X_AntiAlias(BOOL enable);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_NITRO_G3_H */
