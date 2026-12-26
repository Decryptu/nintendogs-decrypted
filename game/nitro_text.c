#include "nitro_text.h"

#include <string.h>

static uint16_t rd_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

bool nitro_parse_nftr(const uint8_t *buf, size_t size, NitroNftrInfo *out) {
    if (!buf || !out || size < 32u) return false;
    if (memcmp(buf, "RTFN", 4) != 0 && memcmp(buf, "NFTR", 4) != 0) return false;
    memset(out, 0, sizeof(*out));
    uint16_t hdr_sz = rd_u16_le(buf + 12u);
    if ((size_t)hdr_sz + 16u > size) return false;
    const uint8_t *finf = buf + hdr_sz;
    if (memcmp(finf, "FNIF", 4) != 0 && memcmp(finf, "FINF", 4) != 0) return false;
    out->height   = finf[10];
    out->width    = finf[12];
    out->bpp      = finf[13];
    out->encoding = finf[15];
    return true;
}

bool nitro_parse_bmg(const uint8_t *buf, size_t size, NitroBmgInfo *out) {
    if (!buf || !out || size < 48u) return false;
    if (memcmp(buf, "MESGbmg1", 8) != 0) return false;
    memset(out, 0, sizeof(*out));

    size_t off = 32u;
    bool have_inf1 = false;
    bool have_dat1 = false;
    while (off + 8u <= size) {
        uint32_t sec_sz = rd_u32_le(buf + off + 4u);
        if (sec_sz < 8u || (size_t)sec_sz > size - off) break;
        if (memcmp(buf + off, "INF1", 4) == 0 && sec_sz >= 16u) {
            out->message_count = rd_u16_le(buf + off + 8u);
            out->entry_size    = rd_u16_le(buf + off + 10u);
            have_inf1 = true;
        } else if (memcmp(buf + off, "DAT1", 4) == 0) {
            out->dat1_offset = (uint32_t)(off + 8u);
            out->dat1_size   = sec_sz - 8u;
            have_dat1 = true;
        }
        off += sec_sz;
    }
    return have_inf1 && have_dat1;
}
