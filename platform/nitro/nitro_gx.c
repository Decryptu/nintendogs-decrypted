#include "nitro/gx.h"
#include "ds_2d.h"
#include "ds_3d.h"

#include <string.h>

static GxHostState g_gx = {0};

const GxHostState *GX_HostGetState(void) {
    return &g_gx;
}

void GX_Init(void) {
    memset(&g_gx, 0, sizeof(g_gx));
}

void GX_DispOn(void) {
    g_gx.main_disp_on = TRUE;
}

void GX_DispOff(void) {
    g_gx.main_disp_on = FALSE;
}

void GXS_DispOn(void) {
    g_gx.sub_disp_on = TRUE;
}

void GXS_DispOff(void) {
    g_gx.sub_disp_on = FALSE;
}

void GX_SetDispSelect(GXDispSelect sel) {
    g_gx.disp_select = sel;
}

GXDispSelect GX_GetDispSelect(void) {
    return g_gx.disp_select;
}

void GX_SetGraphicsMode(GXDispMode dispMode, GXBGMode bgMode, GXBG0As bg0_2d3d) {
    g_gx.main_disp_mode = dispMode;
    g_gx.main_bg_mode = bgMode;
    g_gx.main_bg0_as = bg0_2d3d;
    ds2d_get_engine(0)->bg0_as_3d = (bg0_2d3d == GX_BG0_AS_3D);
}

void GX_VBlankIntr(BOOL enable) {
    g_gx.vblank_intr_enabled = enable ? TRUE : FALSE;
}

void GX_HBlankIntr(BOOL enable) {
    g_gx.hblank_intr_enabled = enable ? TRUE : FALSE;
}

void GX_SetMasterBrightness(int brightness) {
    g_gx.main_master_bright = brightness;
    ds2d_get_engine(0)->master_brightness = brightness;
}

void GXS_SetMasterBrightness(int brightness) {
    g_gx.sub_master_bright = brightness;
    ds2d_get_engine(1)->master_brightness = brightness;
}

u32 GX_GetVCount(void) {
    return g_gx.vcount;
}

void G3X_Init(void) {
    ds3d_init(ds3d_get_context());
}

void G3X_InitMtxStack(void) {
    G3_MtxMode(GX_MTXMODE_PROJECTION);
    G3_Identity();
    G3_MtxMode(GX_MTXMODE_POSITION_VECTOR);
    G3_Identity();
}

void G3X_Reset(void) {
    ds3d_get_context()->triangle_count = 0;
}

void G3X_ResetMtxStack(void) {
    Ds3dContext *c = ds3d_get_context();
    c->proj_sp = 0;
    c->pos_sp = 0;
}

void G3_SwapBuffers(GXSortMode am, GXBufferMode zw) {
    g_gx.last_sort_mode = am;
    g_gx.last_buffer_mode = zw;
    g_gx.swap_buffers_count++;

    Ds3dContext *c = ds3d_get_context();
    ds3d_flush_software(c);
    if (c->fb_width == DS_SCREEN_WIDTH && c->fb_height == DS_SCREEN_HEIGHT) {
        ds2d_get_engine(0)->bg0_3d_rgba = c->color_buf;
    } else {
        ds2d_get_engine(0)->bg0_3d_rgba = NULL;
    }
}

void G3_ViewPort(int x1, int y1, int x2, int y2) {
    Ds3dContext *c = ds3d_get_context();
    c->vp_x1 = x1;
    c->vp_y1 = y1;
    c->vp_x2 = x2;
    c->vp_y2 = y2;
}
