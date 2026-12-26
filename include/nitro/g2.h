#ifndef NINTENDOGS_NITRO_G2_H
#define NINTENDOGS_NITRO_G2_H

#include "nitro/types.h"
#include "nitro/fx.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DS_SCREEN_WIDTH  256
#define DS_SCREEN_HEIGHT 192
#define DS_OAM_COUNT     128

typedef enum GXBGColorMode {
    GX_BG_COLORMODE_16  = 0, /* 4bpp (16 colors x 16 palettes) */
    GX_BG_COLORMODE_256 = 1  /* 8bpp (256 colors) */
} GXBGColorMode;

typedef enum GXBGScrSizeText {
    GX_BG_SCRSIZE_TEXT_256x256 = 0,
    GX_BG_SCRSIZE_TEXT_512x256 = 1,
    GX_BG_SCRSIZE_TEXT_256x512 = 2,
    GX_BG_SCRSIZE_TEXT_512x512 = 3
} GXBGScrSizeText;

typedef enum GXBGScrSizeAffine {
    GX_BG_SCRSIZE_AFFINE_128x128   = 0,
    GX_BG_SCRSIZE_AFFINE_256x256   = 1,
    GX_BG_SCRSIZE_AFFINE_512x512   = 2,
    GX_BG_SCRSIZE_AFFINE_1024x1024 = 3
} GXBGScrSizeAffine;

typedef enum GXBGType {
    GX_BG_TYPE_TEXT = 0,
    GX_BG_TYPE_AFFINE = 1,
    GX_BG_TYPE_DCBMP = 2 /* Direct-color 16-bit bitmap */
} GXBGType;

typedef enum GXBlendPlaneMask {
    GX_BLEND_PLANEMASK_NONE = 0x00,
    GX_BLEND_PLANEMASK_BG0  = 0x01,
    GX_BLEND_PLANEMASK_BG1  = 0x02,
    GX_BLEND_PLANEMASK_BG2  = 0x04,
    GX_BLEND_PLANEMASK_BG3  = 0x08,
    GX_BLEND_PLANEMASK_OBJ  = 0x10,
    GX_BLEND_PLANEMASK_BD   = 0x20
} GXBlendPlaneMask;

typedef enum GXPlaneMask {
    GX_PLANEMASK_NONE = 0x00,
    GX_PLANEMASK_BG0  = 0x01,
    GX_PLANEMASK_BG1  = 0x02,
    GX_PLANEMASK_BG2  = 0x04,
    GX_PLANEMASK_BG3  = 0x08,
    GX_PLANEMASK_OBJ  = 0x10
} GXPlaneMask;

/* Standard DS 6-byte OAM entry (attr0, attr1, attr2). */
typedef struct GXOamAttr {
    u16 attr0;
    u16 attr1;
    u16 attr2;
} GXOamAttr;

/* Main Engine (Engine A) 2D control */
void GX_SetVisiblePlane(int plane);
int  GX_GetVisiblePlane(void);

void G2_SetBG0Control(int bg_type, int screen_size, GXBGColorMode color_mode, u32 screen_base, u32 char_base);
void G2_SetBG1Control(int bg_type, int screen_size, GXBGColorMode color_mode, u32 screen_base, u32 char_base);
void G2_SetBG2Control(int bg_type, int screen_size, GXBGColorMode color_mode, u32 screen_base, u32 char_base);
void G2_SetBG3Control(int bg_type, int screen_size, GXBGColorMode color_mode, u32 screen_base, u32 char_base);

void G2_SetBG0Priority(int priority);
void G2_SetBG1Priority(int priority);
void G2_SetBG2Priority(int priority);
void G2_SetBG3Priority(int priority);

void G2_SetBG0Offset(int hOffset, int vOffset);
void G2_SetBG1Offset(int hOffset, int vOffset);
void G2_SetBG2Offset(int hOffset, int vOffset);
void G2_SetBG3Offset(int hOffset, int vOffset);

void G2_SetBG2Affine(const MtxFx22 *mtx, int centerX, int centerY, int x1, int y1);
void G2_SetBG3Affine(const MtxFx22 *mtx, int centerX, int centerY, int x1, int y1);

void G2_SetBlendAlpha(int plane1, int plane2, int ev1, int ev2);
void G2_SetBlendBrightness(int plane, int brightness);
void G2_BlendNone(void);

void GX_LoadBGPltt(const void *pSrc, u32 destSlotAddr, u32 szByte);
void GX_LoadOBJPltt(const void *pSrc, u32 destSlotAddr, u32 szByte);
void GX_LoadBGChar(int bg, const void *pSrc, u32 offset, u32 szByte);
void GX_LoadBGScr(int bg, const void *pSrc, u32 offset, u32 szByte);
void GX_LoadOBJ(const void *pSrc, u32 offset, u32 szByte);
void GX_LoadOAM(const void *pSrc, u32 offset, u32 szByte);

/* Sub Engine (Engine B) 2D control */
void GXS_SetVisiblePlane(int plane);
int  GXS_GetVisiblePlane(void);

void G2S_SetBG0Control(int bg_type, int screen_size, GXBGColorMode color_mode, u32 screen_base, u32 char_base);
void G2S_SetBG1Control(int bg_type, int screen_size, GXBGColorMode color_mode, u32 screen_base, u32 char_base);
void G2S_SetBG2Control(int bg_type, int screen_size, GXBGColorMode color_mode, u32 screen_base, u32 char_base);
void G2S_SetBG3Control(int bg_type, int screen_size, GXBGColorMode color_mode, u32 screen_base, u32 char_base);

void G2S_SetBG0Priority(int priority);
void G2S_SetBG1Priority(int priority);
void G2S_SetBG2Priority(int priority);
void G2S_SetBG3Priority(int priority);

void G2S_SetBG0Offset(int hOffset, int vOffset);
void G2S_SetBG1Offset(int hOffset, int vOffset);
void G2S_SetBG2Offset(int hOffset, int vOffset);
void G2S_SetBG3Offset(int hOffset, int vOffset);

void G2S_SetBG2Affine(const MtxFx22 *mtx, int centerX, int centerY, int x1, int y1);
void G2S_SetBG3Affine(const MtxFx22 *mtx, int centerX, int centerY, int x1, int y1);

void G2S_SetBlendAlpha(int plane1, int plane2, int ev1, int ev2);
void G2S_SetBlendBrightness(int plane, int brightness);
void G2S_BlendNone(void);

void GXS_LoadBGPltt(const void *pSrc, u32 destSlotAddr, u32 szByte);
void GXS_LoadOBJPltt(const void *pSrc, u32 destSlotAddr, u32 szByte);
void GXS_LoadBGChar(int bg, const void *pSrc, u32 offset, u32 szByte);
void GXS_LoadBGScr(int bg, const void *pSrc, u32 offset, u32 szByte);
void GXS_LoadOBJ(const void *pSrc, u32 offset, u32 szByte);
void GXS_LoadOAM(const void *pSrc, u32 offset, u32 szByte);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_NITRO_G2_H */
