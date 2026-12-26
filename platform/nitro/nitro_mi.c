#include "nitro/mi.h"
#include "nitro_compress.h"

#include <string.h>

void MI_CpuClear8(void *dest, u32 size) {
    if (dest && size > 0) {
        memset(dest, 0, size);
    }
}

void MI_CpuClear16(void *dest, u32 size) {
    MI_CpuClear8(dest, size);
}

void MI_CpuClear32(void *dest, u32 size) {
    MI_CpuClear8(dest, size);
}

void MI_CpuClearFast(void *dest, u32 size) {
    MI_CpuClear8(dest, size);
}

void MI_CpuFill8(void *dest, u8 data, u32 size) {
    if (dest && size > 0) {
        memset(dest, data, size);
    }
}

void MI_CpuFill16(void *dest, u16 data, u32 size) {
    if (!dest) {
        return;
    }
    u16 *p = (u16 *)dest;
    u32 count = size / 2u;
    for (u32 i = 0; i < count; ++i) {
        p[i] = data;
    }
}

void MI_CpuFill32(void *dest, u32 data, u32 size) {
    if (!dest) {
        return;
    }
    u32 *p = (u32 *)dest;
    u32 count = size / 4u;
    for (u32 i = 0; i < count; ++i) {
        p[i] = data;
    }
}

void MI_CpuFillFast(void *dest, u32 data, u32 size) {
    MI_CpuFill32(dest, data, size);
}

void MI_CpuCopy8(const void *src, void *dest, u32 size) {
    if (src && dest && size > 0) {
        memcpy(dest, src, size);
    }
}

void MI_CpuCopy16(const void *src, void *dest, u32 size) {
    MI_CpuCopy8(src, dest, size);
}

void MI_CpuCopy32(const void *src, void *dest, u32 size) {
    MI_CpuCopy8(src, dest, size);
}

void MI_CpuCopyFast(const void *src, void *dest, u32 size) {
    MI_CpuCopy8(src, dest, size);
}

void MI_DmaClear32(u32 dmaNo, void *dest, u32 size) {
    (void)dmaNo;
    MI_CpuClear32(dest, size);
}

void MI_DmaFill32(u32 dmaNo, void *dest, u32 data, u32 size) {
    (void)dmaNo;
    MI_CpuFill32(dest, data, size);
}

void MI_DmaCopy16(u32 dmaNo, const void *src, void *dest, u32 size) {
    (void)dmaNo;
    MI_CpuCopy16(src, dest, size);
}

void MI_DmaCopy32(u32 dmaNo, const void *src, void *dest, u32 size) {
    (void)dmaNo;
    MI_CpuCopy32(src, dest, size);
}

void MI_WaitDma(u32 dmaNo) {
    (void)dmaNo;
}

BOOL MI_IsDmaBusy(u32 dmaNo) {
    (void)dmaNo;
    return FALSE;
}

u32 MI_GetUncompressedSize(const void *srcp) {
    return nitro_uncomp_get_size((const uint8_t *)srcp, 4);
}

void MI_UncompressLZ8(const void *srcp, void *destp) {
    if (!srcp || !destp) {
        return;
    }
    uint32_t out_sz = nitro_uncomp_get_size((const uint8_t *)srcp, 4);
    /* Caller guarantees valid DS stream buffer; pass generous upper bound */
    nitro_uncomp_lz77((const uint8_t *)srcp, (size_t)out_sz * 2u + 64u, (uint8_t *)destp, out_sz);
}

void MI_UncompressLZ16(const void *srcp, void *destp) {
    MI_UncompressLZ8(srcp, destp);
}

void MI_UncompressRL8(const void *srcp, void *destp) {
    if (!srcp || !destp) {
        return;
    }
    uint32_t out_sz = nitro_uncomp_get_size((const uint8_t *)srcp, 4);
    nitro_uncomp_rle((const uint8_t *)srcp, (size_t)out_sz * 2u + 64u, (uint8_t *)destp, out_sz);
}

void MI_UncompressRL16(const void *srcp, void *destp) {
    MI_UncompressRL8(srcp, destp);
}

void MI_UncompressHuffman(const void *srcp, void *destp) {
    if (!srcp || !destp) {
        return;
    }
    uint32_t out_sz = nitro_uncomp_get_size((const uint8_t *)srcp, 4);
    nitro_uncomp_huff((const uint8_t *)srcp, (size_t)out_sz * 4u + 1024u, (uint8_t *)destp, out_sz);
}
