#ifndef NINTENDOGS_NITRO_GX_H
#define NINTENDOGS_NITRO_GX_H

#include "nitro/types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum GXDispMode {
    GX_DISPMODE_OFF = 0,
    GX_DISPMODE_GRAPHICS = 1,
    GX_DISPMODE_VRAM_A = 2,
    GX_DISPMODE_MMEM = 3
} GXDispMode;

typedef enum GXBGMode {
    GX_BGMODE_0 = 0,
    GX_BGMODE_1 = 1,
    GX_BGMODE_2 = 2,
    GX_BGMODE_3 = 3,
    GX_BGMODE_4 = 4,
    GX_BGMODE_5 = 5,
    GX_BGMODE_6 = 6
} GXBGMode;

typedef enum GXBG0As {
    GX_BG0_AS_2D = 0,
    GX_BG0_AS_3D = 1
} GXBG0As;

typedef enum GXSortMode {
    GX_SORTMODE_AUTO = 0,
    GX_SORTMODE_MANUAL = 1
} GXSortMode;

typedef enum GXBufferMode {
    GX_BUFFERMODE_Z = 0,
    GX_BUFFERMODE_W = 1
} GXBufferMode;

typedef enum GXDispSelect {
    GX_DISP_SELECT_MAIN_SUB = 0,
    GX_DISP_SELECT_SUB_MAIN = 1
} GXDispSelect;

typedef struct GxHostState {
    BOOL main_disp_on;
    BOOL sub_disp_on;
    BOOL vblank_intr_enabled;
    BOOL hblank_intr_enabled;
    GXDispSelect disp_select;
    GXDispMode main_disp_mode;
    GXBGMode main_bg_mode;
    GXBG0As main_bg0_as;
    s32 main_master_bright;
    s32 sub_master_bright;
    u32 swap_buffers_count;
    GXSortMode last_sort_mode;
    GXBufferMode last_buffer_mode;
    u32 vcount;
} GxHostState;

const GxHostState *GX_HostGetState(void);

/* Main / Sub Display Control */
void GX_Init(void);
void GX_DispOn(void);
void GX_DispOff(void);
void GXS_DispOn(void);
void GXS_DispOff(void);
void GX_SetDispSelect(GXDispSelect sel);
GXDispSelect GX_GetDispSelect(void);
void GX_SetGraphicsMode(GXDispMode dispMode, GXBGMode bgMode, GXBG0As bg0_2d3d);
void GX_VBlankIntr(BOOL enable);
void GX_HBlankIntr(BOOL enable);
void GX_SetMasterBrightness(int brightness);
void GXS_SetMasterBrightness(int brightness);
u32 GX_GetVCount(void);

/* 3D Geometry Engine (G3X / G3) */
void G3X_Init(void);
void G3X_InitMtxStack(void);
void G3X_Reset(void);
void G3X_ResetMtxStack(void);
void G3_SwapBuffers(GXSortMode am, GXBufferMode zw);
void G3_ViewPort(int x1, int y1, int x2, int y2);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_NITRO_GX_H */
