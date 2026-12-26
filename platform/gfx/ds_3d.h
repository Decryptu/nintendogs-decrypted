#ifndef NINTENDOGS_PLATFORM_GFX_DS_3D_H
#define NINTENDOGS_PLATFORM_GFX_DS_3D_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "nitro/g3.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DS3D_MAX_TRIANGLES  16384
#define DS3D_MTX_STACK_SIZE 32
#define DS3D_TEX_VRAM_SIZE  (512u * 1024u)
#define DS3D_PLTT_VRAM_SIZE (96u * 1024u)

typedef struct Ds3dMat4 {
    float m[16]; /* Column-major (OpenGL convention) */
} Ds3dMat4;

typedef struct Ds3dVertex {
    float x, y, z, w; /* Clip-space position */
    float r, g, b, a; /* 0..1 */
    float u, v;       /* Normalized texture coordinates */
} Ds3dVertex;

typedef struct Ds3dTriangle {
    Ds3dVertex v[3];
    GXCull cull_mode;
    GXPolygonMode poly_mode;
    int polygon_id;
    GXTexFmt tex_fmt;
    uint32_t tex_addr;
    uint32_t pltt_addr;
    int tex_w;
    int tex_h;
    bool pltt0_transparent;
} Ds3dTriangle;

typedef struct Ds3dLight {
    float dx, dy, dz;
    float r, g, b;
} Ds3dLight;

typedef struct Ds3dContext {
    GXMtxMode mtx_mode;
    Ds3dMat4 proj_mtx;
    Ds3dMat4 proj_stack[2];
    int proj_sp;

    Ds3dMat4 pos_mtx;
    Ds3dMat4 vec_mtx;
    Ds3dMat4 pos_stack[DS3D_MTX_STACK_SIZE];
    Ds3dMat4 vec_stack[DS3D_MTX_STACK_SIZE];
    int pos_sp;

    Ds3dMat4 tex_mtx;
    Ds3dMat4 mvp_mtx;
    bool mvp_dirty;

    /* Widescreen override: when aspect_override > 0 (e.g. 16.0f/9.0f),
     * horizontal projection scale is widened relative to native DS 4:3. */
    float aspect_override;

    /* Current vertex & material attributes */
    float cur_r, cur_g, cur_b;
    float cur_nx, cur_ny, cur_nz;
    float cur_u, cur_v;

    int light_mask;
    GXPolygonMode poly_mode;
    GXCull cull_mode;
    int polygon_id;
    float poly_alpha;

    float mat_diff[3], mat_amb[3], mat_spec[3], mat_emi[3];
    Ds3dLight lights[4];

    GXTexFmt tex_fmt;
    uint32_t tex_addr;
    uint32_t pltt_addr;
    int tex_w, tex_h;
    bool pltt0_transparent;

    /* Clear & global state */
    uint32_t clear_rgba;
    float clear_depth;
    uint16_t toon_table[32];
    uint16_t edge_table[8];
    bool alpha_test;
    int alpha_ref;
    bool alpha_blend;
    bool anti_alias;

    /* Viewport */
    int vp_x1, vp_y1, vp_x2, vp_y2;

    /* Primitive assembly */
    bool in_begin;
    GXBegin prim_type;
    Ds3dVertex prim_buf[4];
    int prim_count;
    int strip_parity;

    /* Submitted triangles for current frame */
    Ds3dTriangle triangles[DS3D_MAX_TRIANGLES];
    int triangle_count;

    /* Texture & palette VRAM */
    uint8_t tex_vram[DS3D_TEX_VRAM_SIZE];
    uint8_t pltt_vram[DS3D_PLTT_VRAM_SIZE];

    /* Software output buffer (configurable resolution, defaults to 256x192) */
    int fb_width;
    int fb_height;
    uint32_t *color_buf;
    float *depth_buf;
} Ds3dContext;

Ds3dContext *ds3d_get_context(void);
void ds3d_init(Ds3dContext *ctx);
void ds3d_shutdown(Ds3dContext *ctx);
bool ds3d_resize_framebuffer(Ds3dContext *ctx, int width, int height);

/* Configure native widescreen aspect ratio (0.0f = native 4:3 DS). */
void ds3d_set_widescreen_aspect(Ds3dContext *ctx, float aspect);

/* Upload raw DS texture / palette bytes into 3D VRAM. */
void ds3d_load_tex_vram(Ds3dContext *ctx, const void *src, uint32_t offset, uint32_t size);
void ds3d_load_pltt_vram(Ds3dContext *ctx, const void *src, uint32_t offset, uint32_t size);

/* Decode a DS texture into an RGBA8888 buffer (out_rgba must hold width * height u32s). */
bool ds3d_decode_texture(const Ds3dContext *ctx, GXTexFmt fmt,
                         uint32_t tex_addr, uint32_t pltt_addr,
                         int width, int height, bool pltt0_transparent,
                         uint32_t *out_rgba);

/* Rasterize all submitted triangles into ctx->color_buf and reset triangle list. */
void ds3d_flush_software(Ds3dContext *ctx);

/* Unproject a screen-space pixel (sx, sy) in [0..fb_width, 0..fb_height] into a 3D world ray
 * using the current projection + view matrix (essential for widescreen petting/toy raycast). */
bool ds3d_screen_to_ray(const Ds3dContext *ctx, float sx, float sy,
                        float out_origin[3], float out_dir[3]);

/* Clean-room NSBMD (BMD0) & NSBTX (BTX0) container info */
typedef struct DsNsbmdInfo {
    bool has_mdl0;
    bool has_tex0;
    uint32_t mdl0_offset;
    uint32_t tex0_offset;
    uint32_t file_size;
} DsNsbmdInfo;

bool ds_parse_nsbmd(const uint8_t *buf, size_t size, DsNsbmdInfo *out);
bool ds_parse_nsbtx(const uint8_t *buf, size_t size, DsNsbmdInfo *out);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_GFX_DS_3D_H */
