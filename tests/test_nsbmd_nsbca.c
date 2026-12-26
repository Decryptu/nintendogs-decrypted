#include "adge_decomp.h"
#include "ds_audio.h"
#include "nsbca.h"
#include "nsbmd.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL: %s (line %d)\n", #cond, __LINE__);            \
            exit(1);                                                             \
        }                                                                        \
    } while (0)

static void wr_u16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static void test_adge_decomp_helpers(void) {
    const AdgeOverlayMeta *ov3 = adge_get_overlay_meta(ADGE_OV_KENNEL_CORE);
    CHECK(ov3 != NULL && strcmp(ov3->name, "ov003_home") == 0);
    CHECK(adge_get_overlay_meta(999u) == NULL);

    uint32_t s = 12345u;
    uint32_t r1 = adge_rng_next(&s);
    uint32_t r2 = adge_rng_next(&s);
    CHECK(r1 != r2);

    /* Verify ADGE Home Room Dog AI state machine & petting stroke velocity physics */
    AdgeDogAi ai;
    adge_dog_ai_init(&ai, 777u);
    int clip = adge_dog_ai_step(&ai, 0.016f, 80, 120, false, true);
    CHECK(ai.state == ADGE_DOG_AI_HAPPY_JUMP && clip == 1);
    bool burst = false;
    for (uint16_t x = 40; x <= 140; x += 10) {
        if (adge_dog_ai_pet_stroke(&ai, true, x, 96u)) burst = true;
    }
    CHECK(burst);
    adge_dog_ai_pet_stroke(&ai, false, 0, 0);
}

static void test_nsbca_synthetic(void) {
    uint8_t bca[160];
    memset(bca, 0, sizeof(bca));
    memcpy(bca, "BCA0", 4);
    wr_u16(bca + 14, 1); /* 1 block */
    wr_u32(bca + 16, 20); /* JNT0 at 20 */

    uint8_t *jnt = bca + 20;
    memcpy(jnt, "JNT0", 4);
    wr_u32(jnt + 4, 128); /* block size */
    /* Dict at jnt+8 */
    jnt[9] = 1; /* count = 1 */
    wr_u16(jnt + 10, 40); /* dict_size */
    wr_u16(jnt + 14, 12); /* ofs_entry = 12 */
    wr_u16(jnt + 20, 4);  /* entry_size = 4 */
    wr_u32(jnt + 24, 56); /* anim offset rel to jnt = 56 */
    memcpy(jnt + 28, "hop_test", 8);

    uint8_t *ab = jnt + 56;
    memcpy(ab, "J\0AC", 4);
    wr_u16(ab + 4, 30); /* 30 frames */
    wr_u16(ab + 6, 30); /* 30 nodes */

    NsbcaAnim anim;
    CHECK(nsbca_load_from_memory(bca, sizeof(bca), &anim));
    CHECK(anim.num_frames == 30u && anim.num_nodes == 30u);
    CHECK(strcmp(anim.name, "hop_test") == 0);

    float y = 0.0f, z = 0.0f;
    nsbca_sample_root(&anim, 15.0f, &y, &z);
    CHECK(y > 0.05f);

    /* Verify per-bone matrix sampling returns valid identity/rest matrix cleanly */
    float rest[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,2.5f,0,1};
    float out_m[16];
    nsbca_sample_node_matrix(&anim, 0, 10.0f, rest, out_m);
    CHECK(fabsf(out_m[15] - 1.0f) < 1e-4f);
    nsbca_free(&anim);
}

static void test_swar_pcm16_decode(void) {
    uint8_t swar[128];
    memset(swar, 0, sizeof(swar));
    memcpy(swar, "SWAR", 4);
    memcpy(swar + 16, "DATA", 4);
    wr_u32(swar + 56, 1u);   /* 1 sample */
    wr_u32(swar + 60, 80u);  /* sample 0 at offset 80 */

    swar[80] = DS_WAVE_PCM16;
    wr_u16(swar + 82, 16000u);
    /* 4 PCM16 samples at 92..100 */
    wr_u16(swar + 92, 1000);
    wr_u16(swar + 94, 2000);
    wr_u16(swar + 96, 3000);
    wr_u16(swar + 98, 4000);

    int16_t *pcm = NULL;
    uint32_t count = 0, rate = 0;
    CHECK(ds_swar_decode_sample(swar, 100u, 0, &pcm, &count, &rate));
    CHECK(count == 4u && rate == 16000u);
    CHECK(pcm[0] == 1000 && pcm[3] == 4000);
    free(pcm);
}

int main(void) {
    test_adge_decomp_helpers();
    test_nsbca_synthetic();
    test_swar_pcm16_decode();
    printf("test_nsbmd_nsbca: all checks passed\n");
    return 0;
}
