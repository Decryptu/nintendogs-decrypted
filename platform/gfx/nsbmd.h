#ifndef NINTENDOGS_PLATFORM_GFX_NSBMD_H
#define NINTENDOGS_PLATFORM_GFX_NSBMD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "upscaler.h"

#ifdef __cplusplus
extern "C" {
#endif

struct NsbcaAnim;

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
    uint32_t tex_upload_gen;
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

    /* Skeletal hierarchy & bind-pose data for live per-bone NSBCA skinning */
    uint8_t node_count;
    float node_rest_local[64][16];
    float inv_bind_pose[32][16];
    uint8_t *sbc_bytes;
    uint32_t sbc_size;
} NsbmdModel;

/* Parse a Nitro NSBMD (BMD0) buffer (containing MDL0 + optional TEX0) into a triangle-list mesh. */
bool nsbmd_load_from_memory(const uint8_t *buf, size_t size, NsbmdModel *out);

/* Free all CPU/GPU allocations owned by an NsbmdModel. */
void nsbmd_free(NsbmdModel *model);

/* Evaluate 32 per-bone skinning delta matrices (anim_world * inv_bind) for a given NSBCA frame. */
void nsbmd_compute_skin_matrices(const NsbmdModel *model, const struct NsbcaAnim *anim,
                                 float frame_f, float out_skin[32][16]);

/* Configure global 3D texture upscaling, mipmap filtering, and MSAA.
 * Changing upscaler or filter automatically triggers live texture re-upload on next draw. */
void nsbmd_set_tex_upscaler(DsUpscalerMode mode);
DsUpscalerMode nsbmd_get_tex_upscaler(void);
void nsbmd_set_tex_filter(bool linear_mipmap);
bool nsbmd_get_tex_filter(void);
void nsbmd_set_msaa_enabled(bool enabled);
bool nsbmd_get_msaa_enabled(void);

/* Render an NsbmdModel into the current OpenGL context with a 3D transform & camera. */
void nsbmd_draw_gl(NsbmdModel *model, int vp_x, int vp_y, int vp_w, int vp_h,
                   float aspect, float yaw_deg, float pitch_deg, float zoom,
                   float offset_y, bool highlight_pet, bool clear_depth);

/* Same as nsbmd_draw_gl, with live per-bone breathing/tail-wag/head-nod phase (anim_time). */
void nsbmd_draw_gl_animated(NsbmdModel *model, int vp_x, int vp_y, int vp_w, int vp_h,
                            float aspect, float yaw_deg, float pitch_deg, float zoom,
                            float offset_y, float anim_time, bool highlight_pet, bool clear_depth);

/* Render an NsbmdModel with full 30-bone NSBCA skeletal keyframe skinning! */
void nsbmd_draw_gl_with_anim(NsbmdModel *model, const struct NsbcaAnim *anim, float frame_f,
                             int vp_x, int vp_y, int vp_w, int vp_h,
                             float aspect, float yaw_deg, float pitch_deg, float zoom,
                             float offset_y, float anim_time, bool highlight_pet, bool clear_depth);

/* Shared world-space 3D camera for rendering environments, dogs, and props at true relative scale. */
typedef struct NsbmdCamera {
    int vp_x, vp_y, vp_w, vp_h;
    float aspect;
    float fovy_deg;
    float znear, zfar;
    float eye[3];
    float target[3];
    float up[3];
} NsbmdCamera;

/* Begin/end a shared 3D world-space pass (single projection + lookAt + shared depth buffer). */
void nsbmd_begin_world_pass(const NsbmdCamera *cam, float clear_r, float clear_g, float clear_b);
void nsbmd_end_world_pass(void);

/* Draw a model in true world coordinates (no per-model radius normalization, no depth clear). */
void nsbmd_draw_gl_world(NsbmdModel *model, const struct NsbcaAnim *anim, float frame_f,
                         float pos_x, float pos_y, float pos_z,
                         float yaw_deg, float pitch_deg, float roll_deg, float scale,
                         float anim_time, bool highlight_pet);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_GFX_NSBMD_H */
