#ifndef NINTENDOGS_GAME_NITRO_TEXT_H
#define NINTENDOGS_GAME_NITRO_TEXT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NitroNftrInfo {
    uint16_t width;
    uint16_t height;
    uint8_t bpp;
    uint8_t encoding; /* 0=UTF-8, 1=UTF-16, 2=Shift-JIS, 3=CP1252 */
} NitroNftrInfo;

typedef struct NitroBmgInfo {
    uint16_t message_count;
    uint16_t entry_size;
    uint32_t dat1_offset;
    uint32_t dat1_size;
} NitroBmgInfo;

/* Clean-room Nitro NFTR (RTFN) font header parser. */
bool nitro_parse_nftr(const uint8_t *buf, size_t size, NitroNftrInfo *out);

/* Clean-room Nintendo MESGbmg1 message table parser. */
bool nitro_parse_bmg(const uint8_t *buf, size_t size, NitroBmgInfo *out);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_GAME_NITRO_TEXT_H */
