#include "ds_save_compat.h"
#include "gameplay.h"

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

int main(void) {
    /* 1. Native NNDG save probe */
    uint8_t native_buf[64] = {0};
    uint32_t magic = GAME_SAVE_MAGIC;
    memcpy(native_buf + 4, &magic, 4);
    DsSaveProbe p;
    CHECK(ds_save_probe_buffer(native_buf, sizeof(native_buf), &p));
    CHECK(p.format == DS_SAVE_NATIVE_NNDG);

    /* 2. Raw 256 KiB DS Flash (.sav) probe + full retail import */
    uint8_t *raw = (uint8_t *)calloc(DS_FLASH_2MBIT_SIZE, 1);
    CHECK(raw != NULL);
    raw[0] = 0x4E; raw[1] = 0x44;
    /* UTF-16LE Trainer name "Alex" at 0x10, Cash=2500 at 0x30, TP=850 at 0x34 */
    const char *tname = "Alex";
    for (int i = 0; tname[i]; ++i) raw[0x10 + i * 2] = (uint8_t)tname[i];
    uint32_t cash = 2500u, tp = 850u;
    memcpy(raw + 0x30, &cash, 4);
    memcpy(raw + 0x34, &tp, 4);
    /* UTF-16LE Dog 0 "Biscuit" at 0x100, breed 0 */
    const char *dname = "Biscuit";
    for (int i = 0; dname[i]; ++i) raw[0x100 + i * 2] = (uint8_t)dname[i];
    raw[0x114] = 0u;

    CHECK(ds_save_probe_buffer(raw, DS_FLASH_2MBIT_SIZE, &p));
    CHECK(p.format == DS_SAVE_RAW_2MBIT_FLASH && !p.has_desmume_footer);

    GameState gs;
    DsRetailSaveSummary sum;
    CHECK(ds_save_import_to_gamestate(raw, DS_FLASH_2MBIT_SIZE, &gs, &sum));
    CHECK(strcmp(sum.trainer_name, "Alex") == 0);
    CHECK(sum.dogs_imported == 1u && strcmp(sum.dog_names[0], "Biscuit") == 0);
    CHECK(gs.cash == 2500u && gs.trainer_points == 850u);
    free(raw);

    /* 3. DeSmuME .dsv probe */
    size_t dsv_sz = DS_FLASH_2MBIT_SIZE + 122u;
    uint8_t *dsv = (uint8_t *)calloc(dsv_sz, 1);
    CHECK(dsv != NULL);
    memcpy(dsv + DS_FLASH_2MBIT_SIZE + 16u, "DeSmuME savedata footer", 23u);
    CHECK(ds_save_probe_buffer(dsv, dsv_sz, &p));
    CHECK(p.format == DS_SAVE_DESMUME_DSV && p.has_desmume_footer);
    free(dsv);

    printf("test_save_compat: all checks passed\n");
    return 0;
}
