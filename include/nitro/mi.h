#ifndef NINTENDOGS_NITRO_MI_H
#define NINTENDOGS_NITRO_MI_H

#include "nitro/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* CPU memory clear/fill/copy */
void MI_CpuClear8(void *dest, u32 size);
void MI_CpuClear16(void *dest, u32 size);
void MI_CpuClear32(void *dest, u32 size);
void MI_CpuClearFast(void *dest, u32 size);

void MI_CpuFill8(void *dest, u8 data, u32 size);
void MI_CpuFill16(void *dest, u16 data, u32 size);
void MI_CpuFill32(void *dest, u32 data, u32 size);
void MI_CpuFillFast(void *dest, u32 data, u32 size);

void MI_CpuCopy8(const void *src, void *dest, u32 size);
void MI_CpuCopy16(const void *src, void *dest, u32 size);
void MI_CpuCopy32(const void *src, void *dest, u32 size);
void MI_CpuCopyFast(const void *src, void *dest, u32 size);

/* DMA wrappers (synchronous on PC host) */
void MI_DmaClear32(u32 dmaNo, void *dest, u32 size);
void MI_DmaFill32(u32 dmaNo, void *dest, u32 data, u32 size);
void MI_DmaCopy16(u32 dmaNo, const void *src, void *dest, u32 size);
void MI_DmaCopy32(u32 dmaNo, const void *src, void *dest, u32 size);
void MI_WaitDma(u32 dmaNo);
BOOL MI_IsDmaBusy(u32 dmaNo);

/* Decompression (LZ77, RLE, Huffman) */
u32 MI_GetUncompressedSize(const void *srcp);
void MI_UncompressLZ8(const void *srcp, void *destp);
void MI_UncompressLZ16(const void *srcp, void *destp);
void MI_UncompressRL8(const void *srcp, void *destp);
void MI_UncompressRL16(const void *srcp, void *destp);
void MI_UncompressHuffman(const void *srcp, void *destp);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_NITRO_MI_H */
