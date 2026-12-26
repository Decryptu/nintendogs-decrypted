#include "sseq_player.h"
#include "ds_audio.h"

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

static void wr_u32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

int main(void) {
    /* Synthetic SSEQ: Tempo 120, Note C5 (72) vel 100 dur 24, Wait 24, Note G5 (79), End */
    uint8_t sseq[48];
    memset(sseq, 0, sizeof(sseq));
    memcpy(sseq, "SSEQ", 4);
    wr_u32(sseq + 8, sizeof(sseq));
    memcpy(sseq + 16, "DATA", 4);
    wr_u32(sseq + 24, 28u);

    uint8_t *d = sseq + 28;
    d[0] = 0xE1; d[1] = 120; d[2] = 0; /* Tempo 120 BPM */
    d[3] = 72;   d[4] = 100; d[5] = 24; /* Note C5 */
    d[6] = 0x80; d[7] = 12; /* Wait 12 ticks */
    d[8] = 79;   d[9] = 100; d[10] = 24; /* Note G5 */
    d[11] = 0xFF; /* Loop */

    SseqPlayer p;
    sseq_player_init(&p, 32728u);
    CHECK(sseq_player_load(&p, sseq, sizeof(sseq)));

    int16_t buf[512 * 2];
    memset(buf, 0, sizeof(buf));
    sseq_player_mix_additive(&p, buf, 512u);
    CHECK(p.notes_played >= 1u);

    int nonzero = 0;
    for (int i = 0; i < 512 * 2; ++i) {
        if (buf[i] != 0) nonzero++;
    }
    CHECK(nonzero > 100);

    sseq_player_set_muted(&p, true);
    memset(buf, 0, sizeof(buf));
    sseq_player_mix_additive(&p, buf, 128u);
    CHECK(buf[0] == 0 && buf[100] == 0);

    sseq_player_shutdown(&p);
    printf("test_sseq: all checks passed\n");
    return 0;
}
