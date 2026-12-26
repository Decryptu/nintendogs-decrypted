#ifndef NINTENDOGS_PLATFORM_GFX_NSBMD_H
#define NINTENDOGS_PLATFORM_GFX_NSBMD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NsbmdVertex {
    float x, y, z;
    float nx, ny, nz;
    float u, v;
    float r, g, b;
    uint8_t bone_idx;
} NsbmdVertex;

typedef struct NsbmdSubmesh {
    uint32_t first_vertex;
    uint32_t vertex_count; /* Multiple of 3 (triangle list) */
    int texture_index;     /* -1 if untextured */
    char name[17];
} NsbmdSubmesh;

typedef struct NsbmdTexture {
    char name[17];
    int width;
    int height;
    uint32_t *rgba; /* width * height RGBA8888 */
    uint32_t gl_tex_id;
} NsbmdTexture;

typedef struct NsbmdModel {
    char name[17];
    float pos_scale;
    float bbox_min[3];
    float bbox_max[3];

    NsbmdVertex *vertices;
    uint32_t vertex_count;
    uint32_t vertex_capacity;

    NsbmdSubmesh *submeshes;
    uint32_t submesh_count;

    NsbmdTexture *textures;
    uint32_t texture_count;
} NsbmdModel;

/* Parse a Nitro NSBMD (BMD0) buffer (containing MDL0 + optional TEX0) into a triangle-list mesh. */
bool nsbmd_load_from_memory(const uint8_t *buf, size_t size, NsbmdModel *out);

/* Free all CPU/GPU allocations owned by an NsbmdModel. */
void nsbmd_free(NsbmdModel *model);

/* Render an NsbmdModel into the current OpenGL context with a 3D transform & camera. */
void nsbmd_draw_gl(NsbmdModel *model, int vp_x, int vp_y, int vp_w, int vp_h,
                   float aspect, float yaw_deg, float pitch_deg, float zoom,
                   float offset_y, bool highlight_pet, bool clear_depth);

/* Same as nsbmd_draw_gl, with live per-bone breathing/tail-wag/head-nod phase (anim_time). */
void nsbmd_draw_gl_animated(NsbmdModel *model, int vp_x, int vp_y, int vp_w, int vp_h,
                            float aspect, float yaw_deg, float pitch_deg, float zoom,
                            float offset_y, float anim_time, bool highlight_pet, bool clear_depth);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_GFX_NSBMD_H */
