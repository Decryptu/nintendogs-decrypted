#ifndef NINTENDOGS_PLATFORM_GFX_DS_2D_H
#define NINTENDOGS_PLATFORM_GFX_DS_2D_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nitro/g2.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DS2D_VRAM_BG_SIZE   (256u * 1024u)
#define DS2D_VRAM_OBJ_SIZE  (128u * 1024u)
#define DS2D_PLTT_COLORS    256u

typedef enum Ds2dBlendMode {
    DS2D_BLEND_NONE = 0,
    DS2D_BLEND_ALPHA = 1,
    DS2D_BLEND_BRIGHT_INC = 2,
    DS2D_BLEND_BRIGHT_DEC = 3
} Ds2dBlendMode;

typedef struct Ds2dBgLayer {
    int type;           /* GXBGType */
    int screen_size;    /* GXBGScrSizeText / GXBGScrSizeAffine */
    int color_mode;     /* GXBGColorMode */
    int priority;       /* 0 (front) .. 3 (back) */
    uint32_t scr_base;  /* Byte offset into vram_bg */
    uint32_t char_base; /* Byte offset into vram_bg */
    int scroll_x;
    int scroll_y;
    /* Affine parameters (8.8 fixed-point matrix, 24.8 reference point) */
    int32_t pa, pb, pc, pd;
    int32_t ref_x, ref_y;
    bool wrap;
} Ds2dBgLayer;

typedef struct Ds2dEngine {
    int visible_planes; /* Bitmask of GXPlaneMask */
    int master_brightness; /* -16 .. +16 */
    Ds2dBgLayer bg[4];

    Ds2dBlendMode blend_mode;
    int blend_plane1;
    int blend_plane2;
    int blend_ev1; /* 0..16 */
    int blend_ev2; /* 0..16 */
    int blend_evy; /* 0..16 */

    uint16_t bg_pltt[DS2D_PLTT_COLORS];
    uint16_t obj_pltt[DS2D_PLTT_COLORS];
    uint8_t  vram_bg[DS2D_VRAM_BG_SIZE];
    uint8_t  vram_obj[DS2D_VRAM_OBJ_SIZE];
    GXOamAttr oam[DS_OAM_COUNT];

    /* Optional 3D RGBA8888 layer composited on BG0 when bg0_as_3d is true. */
    const uint32_t *bg0_3d_rgba;
    bool bg0_as_3d;

    /* Rendered 256x192 RGBA8888 framebuffer (0xAABBGGRR little-endian). */
    uint32_t framebuffer[DS_SCREEN_WIDTH * DS_SCREEN_HEIGHT];
} Ds2dEngine;

/* Convert DS 15-bit RGB555 (0bbbbbgggggrrrrr) to RGBA8888 (0xAABBGGRR). */
uint32_t ds2d_rgb555_to_rgba8888(uint16_t rgb555, uint8_t alpha);

void ds2d_engine_init(Ds2dEngine *eng);
void ds2d_engine_render(Ds2dEngine *eng);

/* Global Main (0) and Sub (1) engine instances used by G2_* / G2S_* shims. */
Ds2dEngine *ds2d_get_engine(int engine_id);

/* Clean-room Nitro 2D binary format parsers (NCLR, NCGR, NSCR, NCER). */
typedef struct DsNclrInfo {
    const uint16_t *colors;
    uint32_t color_count;
    bool is_8bpp;
} DsNclrInfo;

typedef struct DsNcgrInfo {
    const uint8_t *tiles;
    uint32_t data_size;
    uint16_t tiles_x;
    uint16_t tiles_y;
    bool is_8bpp;
} DsNcgrInfo;

typedef struct DsNscrInfo {
    const uint16_t *entries;
    uint32_t entry_count;
    uint16_t width_px;
    uint16_t height_px;
} DsNscrInfo;

typedef struct DsNcerInfo {
    uint16_t cell_count;
    uint16_t bank_attributes;
    const uint8_t *cebk_data;
    uint32_t cebk_size;
} DsNcerInfo;

bool ds_parse_nclr(const uint8_t *buf, size_t size, DsNclrInfo *out);
bool ds_parse_ncgr(const uint8_t *buf, size_t size, DsNcgrInfo *out);
bool ds_parse_nscr(const uint8_t *buf, size_t size, DsNscrInfo *out);
bool ds_parse_ncer(const uint8_t *buf, size_t size, DsNcerInfo *out);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_GFX_DS_2D_H */
