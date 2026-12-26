#ifndef NINTENDOGS_GAME_DS_SAVE_COMPAT_H
#define NINTENDOGS_GAME_DS_SAVE_COMPAT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct GameState;

#define DS_FLASH_2MBIT_SIZE (256u * 1024u)

typedef enum DsSaveFormat {
    DS_SAVE_UNKNOWN = 0,
    DS_SAVE_NATIVE_NNDG,     /* Native PC port CRC32 envelope */
    DS_SAVE_RAW_2MBIT_FLASH, /* Standard 256 KiB DS Flash (.sav) */
    DS_SAVE_DESMUME_DSV      /* 256 KiB Flash + DeSmuME footer (.dsv) */
} DsSaveFormat;

typedef struct DsSaveProbe {
    DsSaveFormat format;
    size_t raw_flash_size;
    uint16_t header_crc16;
    bool has_desmume_footer;
} DsSaveProbe;

typedef struct DsRetailSaveSummary {
    DsSaveFormat format;
    char trainer_name[16];
    char dog_names[3][16];
    uint8_t dogs_imported;
    uint32_t cash_imported;
    uint32_t tp_imported;
} DsRetailSaveSummary;

bool ds_save_probe_buffer(const uint8_t *data, size_t size, DsSaveProbe *out);

/* Import either a native NNDG save or a retail 2Mbit DS Flash (.sav / DeSmuME .dsv)
 * into a live GameState, extracting UTF-16LE trainer/dog names, cash, TP, and breeds. */
bool ds_save_import_to_gamestate(const uint8_t *data, size_t size,
                                 struct GameState *out_gs,
                                 DsRetailSaveSummary *out_summary);

bool ds_save_import_file(const char *path, struct GameState *out_gs,
                         DsRetailSaveSummary *out_summary);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_GAME_DS_SAVE_COMPAT_H */
