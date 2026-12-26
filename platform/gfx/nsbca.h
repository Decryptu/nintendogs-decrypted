#ifndef NINTENDOGS_PLATFORM_GFX_NSBCA_H
#define NINTENDOGS_PLATFORM_GFX_NSBCA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NSBCA_MAX_NODES 64

typedef struct NsbcaAnim {
    char name[17];
    uint16_t num_frames;
    uint16_t num_nodes;
    /* Root bone vertical bounce sample per frame (extracted from node 0/1 Y translation track) */
    float *root_y_track;
    float *root_z_track;

    /* Raw JNT0 animation block copy for exact per-bone SRT evaluation */
    uint8_t *anim_block;
    size_t anim_block_size;
    uint32_t ofs_rot3;
    uint32_t ofs_rot5;
    uint16_t node_tag_ofs[NSBCA_MAX_NODES];
} NsbcaAnim;

/* Parse a Nitro NSBCA (BCA0 / JNT0) skeletal animation buffer. */
bool nsbca_load_from_memory(const uint8_t *buf, size_t size, NsbcaAnim *out);
void nsbca_free(NsbcaAnim *anim);

/* Sample smooth interpolated root motion (60 FPS interpolation over 30 Hz frames). */
void nsbca_sample_root(const NsbcaAnim *anim, float frame_f, float *out_y, float *out_z);

/* Sample exact per-bone 4x4 column-major local SRT matrix for node_idx at frame_f.
 * Falls back to rest_mat components wherever BASE_T / BASE_R / BASE_S flags are set. */
bool nsbca_sample_node_matrix(const NsbcaAnim *anim, int node_idx, float frame_f,
                              const float rest_mat[16], float out_mat[16]);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_GFX_NSBCA_H */
