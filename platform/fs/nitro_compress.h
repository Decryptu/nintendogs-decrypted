#ifndef NINTENDOGS_PLATFORM_FS_NITRO_COMPRESS_H
#define NINTENDOGS_PLATFORM_FS_NITRO_COMPRESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* DS BIOS / NitroSDK compression header types (low byte of 32-bit header). */
#define NITRO_COMP_TYPE_LZ77   0x10u
#define NITRO_COMP_TYPE_HUFF4  0x24u
#define NITRO_COMP_TYPE_HUFF8  0x28u
#define NITRO_COMP_TYPE_RLE    0x30u

/* Returns uncompressed size from the 4-byte DS compression header, or 0 if invalid. */
uint32_t nitro_uncomp_get_size(const uint8_t *src, size_t src_len);

/* Decompress DS LZ77 (type 0x10). Returns decompressed bytes written, or 0 on failure. */
size_t nitro_uncomp_lz77(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap);

/* Decompress DS RLE (type 0x30). Returns decompressed bytes written, or 0 on failure. */
size_t nitro_uncomp_rle(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap);

/* Decompress DS Huffman (type 0x24 = 4-bit, 0x28 = 8-bit). Returns decompressed bytes written, or 0 on failure. */
size_t nitro_uncomp_huff(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap);

/* Auto-dispatch based on header byte. */
size_t nitro_uncomp_auto(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_FS_NITRO_COMPRESS_H */
