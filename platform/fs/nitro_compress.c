#include "nitro_compress.h"

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

uint32_t nitro_uncomp_get_size(const uint8_t *src, size_t src_len) {
    if (!src || src_len < 4) {
        return 0;
    }
    return rd32(src) >> 8;
}

size_t nitro_uncomp_lz77(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    if (!src || !dst || src_len < 4 || (src[0] & 0xF0u) != NITRO_COMP_TYPE_LZ77) {
        return 0;
    }
    uint32_t out_size = rd32(src) >> 8;
    if (out_size > dst_cap) {
        return 0;
    }

    size_t sp = 4;
    size_t dp = 0;
    while (dp < out_size) {
        if (sp >= src_len) {
            return 0;
        }
        uint8_t flags = src[sp++];
        for (int bit = 7; bit >= 0 && dp < out_size; --bit) {
            if ((flags & (1u << bit)) == 0) {
                if (sp >= src_len) {
                    return 0;
                }
                dst[dp++] = src[sp++];
            } else {
                if (sp + 1 >= src_len) {
                    return 0;
                }
                uint8_t b0 = src[sp++];
                uint8_t b1 = src[sp++];
                size_t len = (size_t)((b0 >> 4) + 3u);
                size_t disp = (size_t)((((uint32_t)(b0 & 0x0Fu) << 8) | b1) + 1u);
                if (disp > dp) {
                    return 0;
                }
                for (size_t i = 0; i < len && dp < out_size; ++i) {
                    dst[dp] = dst[dp - disp];
                    dp++;
                }
            }
        }
    }
    return dp;
}

size_t nitro_uncomp_rle(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    if (!src || !dst || src_len < 4 || (src[0] & 0xF0u) != NITRO_COMP_TYPE_RLE) {
        return 0;
    }
    uint32_t out_size = rd32(src) >> 8;
    if (out_size > dst_cap) {
        return 0;
    }

    size_t sp = 4;
    size_t dp = 0;
    while (dp < out_size) {
        if (sp >= src_len) {
            return 0;
        }
        uint8_t flag = src[sp++];
        if (flag & 0x80u) {
            size_t run = (size_t)((flag & 0x7Fu) + 3u);
            if (sp >= src_len) {
                return 0;
            }
            uint8_t val = src[sp++];
            for (size_t i = 0; i < run && dp < out_size; ++i) {
                dst[dp++] = val;
            }
        } else {
            size_t run = (size_t)((flag & 0x7Fu) + 1u);
            if (sp + run > src_len) {
                return 0;
            }
            for (size_t i = 0; i < run && dp < out_size; ++i) {
                dst[dp++] = src[sp++];
            }
        }
    }
    return dp;
}

size_t nitro_uncomp_huff(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    if (!src || !dst || src_len < 6) {
        return 0;
    }
    uint8_t data_bits = (uint8_t)(src[0] & 0x0Fu);
    if ((src[0] & 0xF0u) != 0x20u || (data_bits != 4u && data_bits != 8u)) {
        return 0;
    }
    uint32_t out_size = rd32(src) >> 8;
    if (out_size > dst_cap) {
        return 0;
    }

    size_t tree_size = ((size_t)src[4] + 1u) * 2u;
    size_t tree_base = 4;
    size_t data_pos = 4 + tree_size;
    if (data_pos > src_len || tree_size < 2u) {
        return 0;
    }

    size_t dp = 0;
    size_t node_off = 1;
    uint8_t half_byte = 0;
    bool have_low_nibble = false;

    while (dp < out_size) {
        if (data_pos + 4 > src_len) {
            return 0;
        }
        uint32_t bits = rd32(src + data_pos);
        data_pos += 4;

        for (int b = 31; b >= 0 && dp < out_size; --b) {
            uint8_t dir = (uint8_t)((bits >> b) & 1u);
            if (tree_base + node_off >= data_pos) {
                return 0;
            }
            uint8_t node = src[tree_base + node_off];
            bool is_leaf = dir ? ((node & 0x40u) != 0) : ((node & 0x80u) != 0);
            size_t next_off = (node_off & ~(size_t)1u) + ((size_t)(node & 0x3Fu) + 1u) * 2u + dir;
            if (tree_base + next_off >= data_pos) {
                return 0;
            }
            if (is_leaf) {
                uint8_t sym = src[tree_base + next_off];
                if (data_bits == 8u) {
                    dst[dp++] = sym;
                } else {
                    if (!have_low_nibble) {
                        half_byte = (uint8_t)(sym & 0x0Fu);
                        have_low_nibble = true;
                    } else {
                        dst[dp++] = (uint8_t)(half_byte | ((sym & 0x0Fu) << 4));
                        have_low_nibble = false;
                    }
                }
                node_off = 1;
            } else {
                node_off = next_off;
            }
        }
    }
    return dp;
}

size_t nitro_uncomp_auto(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    if (!src || src_len < 4) {
        return 0;
    }
    switch (src[0] & 0xF0u) {
        case NITRO_COMP_TYPE_LZ77:
            return nitro_uncomp_lz77(src, src_len, dst, dst_cap);
        case NITRO_COMP_TYPE_RLE:
            return nitro_uncomp_rle(src, src_len, dst, dst_cap);
        case 0x20u:
            return nitro_uncomp_huff(src, src_len, dst, dst_cap);
        default:
            return 0;
    }
}
