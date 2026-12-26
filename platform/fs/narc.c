#include "narc.h"

#include <ctype.h>
#include <string.h>

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool ieq(const char *a, size_t alen, const char *b, size_t blen) {
    if (alen != blen) {
        return false;
    }
    for (size_t i = 0; i < alen; ++i) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) {
            return false;
        }
    }
    return true;
}

bool narc_open(NarcArchive *out, const uint8_t *data, size_t size) {
    if (!out || !data || size < 16) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    /* Magic "NARC" (0x4352414E LE) */
    if (memcmp(data, "NARC", 4) != 0) {
        return false;
    }
    uint16_t header_size = rd16(data + 12);
    uint16_t chunk_count = rd16(data + 14);
    if (header_size < 16 || header_size > size) {
        return false;
    }

    out->data = data;
    out->size = size;

    size_t pos = header_size;
    for (uint16_t c = 0; c < chunk_count && pos + 8 <= size; ++c) {
        const uint8_t *chunk = data + pos;
        uint32_t chunk_size = rd32(chunk + 4);
        if (chunk_size < 8 || pos + chunk_size > size) {
            return false;
        }

        if (memcmp(chunk, "BTAF", 4) == 0) {
            if (chunk_size < 12) {
                return false;
            }
            uint32_t count = rd32(chunk + 8);
            if (12u + (uint64_t)count * 8u > chunk_size) {
                return false;
            }
            out->file_count = count;
            out->fatb_entries = chunk + 12;
        } else if (memcmp(chunk, "BTNF", 4) == 0) {
            out->fntb_data = chunk + 8;
            out->fntb_size = chunk_size - 8;
        } else if (memcmp(chunk, "GMIF", 4) == 0) {
            out->fimg_data = chunk + 8;
            out->fimg_size = chunk_size - 8;
        }

        pos += chunk_size;
    }

    return out->fatb_entries != NULL && out->fimg_data != NULL;
}

bool narc_get_file_by_id(const NarcArchive *narc, uint32_t file_id, NarcFileView *out) {
    if (!narc || !out || file_id >= narc->file_count) {
        return false;
    }
    const uint8_t *e = narc->fatb_entries + file_id * 8u;
    uint32_t start = rd32(e + 0);
    uint32_t end = rd32(e + 4);
    if (end < start || end > narc->fimg_size) {
        return false;
    }
    out->file_id = file_id;
    out->data = narc->fimg_data + start;
    out->size = end - start;
    return true;
}

static bool narc_fnt_find(const NarcArchive *narc, uint16_t dir_id, const char *seg, size_t seg_len, bool want_dir, uint32_t *out_id) {
    if (!narc->fntb_data || narc->fntb_size < 8 || dir_id < 0xF000u) {
        return false;
    }
    uint32_t dir_idx = (uint32_t)(dir_id - 0xF000u);
    uint16_t total_dirs = rd16(narc->fntb_data + 6);
    if (dir_idx >= total_dirs || (dir_idx + 1u) * 8u > narc->fntb_size) {
        return false;
    }
    uint32_t pos = rd32(narc->fntb_data + dir_idx * 8u);
    uint16_t file_id = rd16(narc->fntb_data + dir_idx * 8u + 4u);
    if (pos >= narc->fntb_size) {
        return false;
    }

    while (pos < narc->fntb_size) {
        uint8_t type_len = narc->fntb_data[pos++];
        if (type_len == 0) {
            break;
        }
        bool is_dir = (type_len & 0x80u) != 0;
        uint8_t name_len = (uint8_t)(type_len & 0x7Fu);
        if (pos + name_len + (is_dir ? 2u : 0u) > narc->fntb_size) {
            break;
        }
        const char *name_ptr = (const char *)(narc->fntb_data + pos);
        pos += name_len;
        uint32_t id = is_dir ? rd16(narc->fntb_data + pos) : file_id++;
        if (is_dir) {
            pos += 2;
        }
        if (is_dir == want_dir && ieq(name_ptr, name_len, seg, seg_len)) {
            *out_id = id;
            return true;
        }
    }
    return false;
}

bool narc_find_file(const NarcArchive *narc, const char *path, NarcFileView *out) {
    if (!narc || !narc->fntb_data || !path || !out) {
        return false;
    }
    uint16_t cur_dir = 0xF000u;
    const char *p = path;
    while (*p == '/' || *p == '\\') {
        p++;
    }
    if (*p == '\0') {
        return false;
    }

    while (*p != '\0') {
        const char *start = p;
        while (*p != '\0' && *p != '/' && *p != '\\') {
            p++;
        }
        size_t seg_len = (size_t)(p - start);
        while (*p == '/' || *p == '\\') {
            p++;
        }
        bool is_last = (*p == '\0');
        if (is_last) {
            uint32_t fid = 0;
            if (!narc_fnt_find(narc, cur_dir, start, seg_len, false, &fid)) {
                return false;
            }
            return narc_get_file_by_id(narc, fid, out);
        } else {
            uint32_t next_dir = 0;
            if (!narc_fnt_find(narc, cur_dir, start, seg_len, true, &next_dir)) {
                return false;
            }
            cur_dir = (uint16_t)next_dir;
        }
    }
    return false;
}
