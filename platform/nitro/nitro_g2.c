#include "nitro/g2.h"
#include "ds_2d.h"

#include <string.h>

static void set_bg_control(int eng_id, int bg_idx, int bg_type, int screen_size,
                           GXBGColorMode color_mode, u32 screen_base, u32 char_base) {
    Ds2dEngine *e = ds2d_get_engine(eng_id);
    Ds2dBgLayer *bg = &e->bg[bg_idx & 3];
    bg->type = bg_type;
    bg->screen_size = screen_size;
    bg->color_mode = (int)color_mode;
    bg->scr_base = screen_base;
    bg->char_base = char_base;
}

static void set_bg_priority(int eng_id, int bg_idx, int priority) {
    Ds2dEngine *e = ds2d_get_engine(eng_id);
    e->bg[bg_idx & 3].priority = priority & 3;
}

static void set_bg_offset(int eng_id, int bg_idx, int hOffset, int vOffset) {
    Ds2dEngine *e = ds2d_get_engine(eng_id);
    e->bg[bg_idx & 3].scroll_x = hOffset;
    e->bg[bg_idx & 3].scroll_y = vOffset;
}

static void set_bg_affine(int eng_id, int bg_idx, const MtxFx22 *mtx,
                          int centerX, int centerY, int x1, int y1) {
    Ds2dEngine *e = ds2d_get_engine(eng_id);
    Ds2dBgLayer *bg = &e->bg[bg_idx & 3];
    /* Convert FX32 (20.12) to DS affine 8.8 fixed-point. */
    bg->pa = mtx ? (mtx->m[0][0] >> 4) : 256;
    bg->pb = mtx ? (mtx->m[0][1] >> 4) : 0;
    bg->pc = mtx ? (mtx->m[1][0] >> 4) : 0;
    bg->pd = mtx ? (mtx->m[1][1] >> 4) : 256;
    /* ref = (center - M*(center - offset)) in 24.8 */
    int32_t dx = x1 - centerX;
    int32_t dy = y1 - centerY;
    bg->ref_x = (centerX << 8) + bg->pa * dx + bg->pb * dy;
    bg->ref_y = (centerY << 8) + bg->pc * dx + bg->pd * dy;
}

static void load_pltt(uint16_t *dst, const void *pSrc, u32 destSlotAddr, u32 szByte) {
    if (!pSrc || destSlotAddr >= DS2D_PLTT_COLORS * 2u) return;
    u32 max_bytes = DS2D_PLTT_COLORS * 2u - destSlotAddr;
    if (szByte > max_bytes) szByte = max_bytes;
    memcpy((uint8_t *)dst + destSlotAddr, pSrc, szByte);
}

static void load_vram(uint8_t *dst, u32 dst_cap, const void *pSrc, u32 offset, u32 szByte) {
    if (!pSrc || offset >= dst_cap) return;
    u32 max_bytes = dst_cap - offset;
    if (szByte > max_bytes) szByte = max_bytes;
    memcpy(dst + offset, pSrc, szByte);
}

static void load_oam(Ds2dEngine *e, const void *pSrc, u32 offset, u32 szByte) {
    if (!pSrc || offset >= sizeof(e->oam)) return;
    u32 max_bytes = (u32)sizeof(e->oam) - offset;
    if (szByte > max_bytes) szByte = max_bytes;
    memcpy((uint8_t *)e->oam + offset, pSrc, szByte);
}

/* Main Engine A */
void GX_SetVisiblePlane(int plane) { ds2d_get_engine(0)->visible_planes = plane; }
int  GX_GetVisiblePlane(void)      { return ds2d_get_engine(0)->visible_planes; }

void G2_SetBG0Control(int t, int s, GXBGColorMode c, u32 sb, u32 cb) { set_bg_control(0, 0, t, s, c, sb, cb); }
void G2_SetBG1Control(int t, int s, GXBGColorMode c, u32 sb, u32 cb) { set_bg_control(0, 1, t, s, c, sb, cb); }
void G2_SetBG2Control(int t, int s, GXBGColorMode c, u32 sb, u32 cb) { set_bg_control(0, 2, t, s, c, sb, cb); }
void G2_SetBG3Control(int t, int s, GXBGColorMode c, u32 sb, u32 cb) { set_bg_control(0, 3, t, s, c, sb, cb); }

void G2_SetBG0Priority(int p) { set_bg_priority(0, 0, p); }
void G2_SetBG1Priority(int p) { set_bg_priority(0, 1, p); }
void G2_SetBG2Priority(int p) { set_bg_priority(0, 2, p); }
void G2_SetBG3Priority(int p) { set_bg_priority(0, 3, p); }

void G2_SetBG0Offset(int h, int v) { set_bg_offset(0, 0, h, v); }
void G2_SetBG1Offset(int h, int v) { set_bg_offset(0, 1, h, v); }
void G2_SetBG2Offset(int h, int v) { set_bg_offset(0, 2, h, v); }
void G2_SetBG3Offset(int h, int v) { set_bg_offset(0, 3, h, v); }

void G2_SetBG2Affine(const MtxFx22 *m, int cx, int cy, int x1, int y1) { set_bg_affine(0, 2, m, cx, cy, x1, y1); }
void G2_SetBG3Affine(const MtxFx22 *m, int cx, int cy, int x1, int y1) { set_bg_affine(0, 3, m, cx, cy, x1, y1); }

void G2_SetBlendAlpha(int plane1, int plane2, int ev1, int ev2) {
    Ds2dEngine *e = ds2d_get_engine(0);
    e->blend_mode = DS2D_BLEND_ALPHA;
    e->blend_plane1 = plane1;
    e->blend_plane2 = plane2;
    e->blend_ev1 = ev1;
    e->blend_ev2 = ev2;
}

void G2_SetBlendBrightness(int plane, int brightness) {
    Ds2dEngine *e = ds2d_get_engine(0);
    e->blend_plane1 = plane;
    if (brightness >= 0) {
        e->blend_mode = DS2D_BLEND_BRIGHT_INC;
        e->blend_evy = brightness;
    } else {
        e->blend_mode = DS2D_BLEND_BRIGHT_DEC;
        e->blend_evy = -brightness;
    }
}

void G2_BlendNone(void) {
    ds2d_get_engine(0)->blend_mode = DS2D_BLEND_NONE;
}

void GX_LoadBGPltt(const void *pSrc, u32 destSlotAddr, u32 szByte) {
    load_pltt(ds2d_get_engine(0)->bg_pltt, pSrc, destSlotAddr, szByte);
}
void GX_LoadOBJPltt(const void *pSrc, u32 destSlotAddr, u32 szByte) {
    load_pltt(ds2d_get_engine(0)->obj_pltt, pSrc, destSlotAddr, szByte);
}
void GX_LoadBGChar(int bg, const void *pSrc, u32 offset, u32 szByte) {
    Ds2dEngine *e = ds2d_get_engine(0);
    load_vram(e->vram_bg, DS2D_VRAM_BG_SIZE, pSrc, e->bg[bg & 3].char_base + offset, szByte);
}
void GX_LoadBGScr(int bg, const void *pSrc, u32 offset, u32 szByte) {
    Ds2dEngine *e = ds2d_get_engine(0);
    load_vram(e->vram_bg, DS2D_VRAM_BG_SIZE, pSrc, e->bg[bg & 3].scr_base + offset, szByte);
}
void GX_LoadOBJ(const void *pSrc, u32 offset, u32 szByte) {
    load_vram(ds2d_get_engine(0)->vram_obj, DS2D_VRAM_OBJ_SIZE, pSrc, offset, szByte);
}
void GX_LoadOAM(const void *pSrc, u32 offset, u32 szByte) {
    load_oam(ds2d_get_engine(0), pSrc, offset, szByte);
}

/* Sub Engine B */
void GXS_SetVisiblePlane(int plane) { ds2d_get_engine(1)->visible_planes = plane; }
int  GXS_GetVisiblePlane(void)      { return ds2d_get_engine(1)->visible_planes; }

void G2S_SetBG0Control(int t, int s, GXBGColorMode c, u32 sb, u32 cb) { set_bg_control(1, 0, t, s, c, sb, cb); }
void G2S_SetBG1Control(int t, int s, GXBGColorMode c, u32 sb, u32 cb) { set_bg_control(1, 1, t, s, c, sb, cb); }
void G2S_SetBG2Control(int t, int s, GXBGColorMode c, u32 sb, u32 cb) { set_bg_control(1, 2, t, s, c, sb, cb); }
void G2S_SetBG3Control(int t, int s, GXBGColorMode c, u32 sb, u32 cb) { set_bg_control(1, 3, t, s, c, sb, cb); }

void G2S_SetBG0Priority(int p) { set_bg_priority(1, 0, p); }
void G2S_SetBG1Priority(int p) { set_bg_priority(1, 1, p); }
void G2S_SetBG2Priority(int p) { set_bg_priority(1, 2, p); }
void G2S_SetBG3Priority(int p) { set_bg_priority(1, 3, p); }

void G2S_SetBG0Offset(int h, int v) { set_bg_offset(1, 0, h, v); }
void G2S_SetBG1Offset(int h, int v) { set_bg_offset(1, 1, h, v); }
void G2S_SetBG2Offset(int h, int v) { set_bg_offset(1, 2, h, v); }
void G2S_SetBG3Offset(int h, int v) { set_bg_offset(1, 3, h, v); }

void G2S_SetBG2Affine(const MtxFx22 *m, int cx, int cy, int x1, int y1) { set_bg_affine(1, 2, m, cx, cy, x1, y1); }
void G2S_SetBG3Affine(const MtxFx22 *m, int cx, int cy, int x1, int y1) { set_bg_affine(1, 3, m, cx, cy, x1, y1); }

void G2S_SetBlendAlpha(int plane1, int plane2, int ev1, int ev2) {
    Ds2dEngine *e = ds2d_get_engine(1);
    e->blend_mode = DS2D_BLEND_ALPHA;
    e->blend_plane1 = plane1;
    e->blend_plane2 = plane2;
    e->blend_ev1 = ev1;
    e->blend_ev2 = ev2;
}

void G2S_SetBlendBrightness(int plane, int brightness) {
    Ds2dEngine *e = ds2d_get_engine(1);
    e->blend_plane1 = plane;
    if (brightness >= 0) {
        e->blend_mode = DS2D_BLEND_BRIGHT_INC;
        e->blend_evy = brightness;
    } else {
        e->blend_mode = DS2D_BLEND_BRIGHT_DEC;
        e->blend_evy = -brightness;
    }
}

void G2S_BlendNone(void) {
    ds2d_get_engine(1)->blend_mode = DS2D_BLEND_NONE;
}

void GXS_LoadBGPltt(const void *pSrc, u32 destSlotAddr, u32 szByte) {
    load_pltt(ds2d_get_engine(1)->bg_pltt, pSrc, destSlotAddr, szByte);
}
void GXS_LoadOBJPltt(const void *pSrc, u32 destSlotAddr, u32 szByte) {
    load_pltt(ds2d_get_engine(1)->obj_pltt, pSrc, destSlotAddr, szByte);
}
void GXS_LoadBGChar(int bg, const void *pSrc, u32 offset, u32 szByte) {
    Ds2dEngine *e = ds2d_get_engine(1);
    load_vram(e->vram_bg, DS2D_VRAM_BG_SIZE, pSrc, e->bg[bg & 3].char_base + offset, szByte);
}
void GXS_LoadBGScr(int bg, const void *pSrc, u32 offset, u32 szByte) {
    Ds2dEngine *e = ds2d_get_engine(1);
    load_vram(e->vram_bg, DS2D_VRAM_BG_SIZE, pSrc, e->bg[bg & 3].scr_base + offset, szByte);
}
void GXS_LoadOBJ(const void *pSrc, u32 offset, u32 szByte) {
    load_vram(ds2d_get_engine(1)->vram_obj, DS2D_VRAM_OBJ_SIZE, pSrc, offset, szByte);
}
void GXS_LoadOAM(const void *pSrc, u32 offset, u32 szByte) {
    load_oam(ds2d_get_engine(1), pSrc, offset, szByte);
}
