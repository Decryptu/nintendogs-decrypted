#ifndef NINTENDOGS_PLATFORM_FS_NARC_H
#define NINTENDOGS_PLATFORM_FS_NARC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NarcArchive {
    const uint8_t *data;
    size_t size;
    const uint8_t *fatb_entries; /* array of {u32 start, u32 end} */
    uint32_t file_count;
    const uint8_t *fntb_data;
    uint32_t fntb_size;
    const uint8_t *fimg_data;
    uint32_t fimg_size;
} NarcArchive;

typedef struct NarcFileView {
    uint32_t file_id;
    const uint8_t *data;
    uint32_t size;
} NarcFileView;

/* Parse an in-memory NARC buffer (does not take ownership of data). */
bool narc_open(NarcArchive *out, const uint8_t *data, size_t size);

/* Lookup a subfile by 0-based index. */
bool narc_get_file_by_id(const NarcArchive *narc, uint32_t file_id, NarcFileView *out);

/* Lookup a subfile by path when the NARC includes an FNTB table (case-insensitive). */
bool narc_find_file(const NarcArchive *narc, const char *path, NarcFileView *out);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_FS_NARC_H */
