#ifndef NINTENDOGS_PLATFORM_GFX_NSBCA_H
#define NINTENDOGS_PLATFORM_GFX_NSBCA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NsbcaAnim {
    char name[17];
    uint16_t num_frames;
    uint16_t num_nodes;
    /* Root bone vertical bounce sample per frame (extracted from node 0/1 Y translation track) */
    float *root_y_track;
    float *root_z_track;
} NsbcaAnim;

/* Parse a Nitro NSBCA (BCA0 / JNT0) skeletal animation buffer. */
bool nsbca_load_from_memory(const uint8_t *buf, size_t size, NsbcaAnim *out);
void nsbca_free(NsbcaAnim *anim);

/* Sample smooth interpolated root motion (60 FPS interpolation over 30 Hz frames). */
void nsbca_sample_root(const NsbcaAnim *anim, float frame_f, float *out_y, float *out_z);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_GFX_NSBCA_H */
