#include "nds_rom.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct NdsRom {
    FILE *fp;
    uint8_t *mem_buf;
    bool owns_mem_buf;
    size_t rom_size;

    NdsRomHeader header;
    uint8_t raw_header_for_crc[0x15E];

    uint8_t *fnt_data;
    uint32_t fnt_size;

    NdsFatEntry *fat_entries;
    uint32_t fat_count;

    NdsOverlayEntry *arm9_overlays;
    uint32_t arm9_overlay_count;
};

static uint16_t read_u16_le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool ascii_ieq(const char *a, size_t a_len, const char *b, size_t b_len) {
    if (a_len != b_len) {
        return false;
    }
    for (size_t i = 0; i < a_len; ++i) {
        if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i])) {
            return false;
        }
    }
    return true;
}

uint16_t nds_crc16(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= (uint16_t)data[i];
        for (int bit = 0; bit < 8; ++bit) {
            if (crc & 1u) {
                crc = (uint16_t)((crc >> 1) ^ 0xA001u);
            } else {
                crc >>= 1;
            }
        }
    }
    return crc;
}

size_t nds_rom_read_raw(const NdsRom *rom, uint32_t rom_offset, void *dst, size_t len) {
    if (!rom || !dst || len == 0 || rom_offset >= rom->rom_size) {
        return 0;
    }
    size_t avail = rom->rom_size - (size_t)rom_offset;
    if (len > avail) {
        len = avail;
    }
    if (rom->mem_buf) {
        memcpy(dst, rom->mem_buf + rom_offset, len);
        return len;
    }
    if (!rom->fp) {
        return 0;
    }
    if (fseek(rom->fp, (long)rom_offset, SEEK_SET) != 0) {
        return 0;
    }
    return fread(dst, 1, len, rom->fp);
}

static bool nds_rom_parse(NdsRom *rom) {
    if (rom->rom_size < 0x200) {
        return false;
    }

    uint8_t hdr[0x200];
    if (nds_rom_read_raw(rom, 0, hdr, sizeof(hdr)) != sizeof(hdr)) {
        return false;
    }

    memcpy(rom->raw_header_for_crc, hdr, sizeof(rom->raw_header_for_crc));

    NdsRomHeader *h = &rom->header;
    memcpy(h->game_title, hdr + 0x000, 12);
    h->game_title[12] = '\0';
    memcpy(h->game_code, hdr + 0x00C, 4);
    h->game_code[4] = '\0';
    memcpy(h->maker_code, hdr + 0x010, 2);
    h->maker_code[2] = '\0';

    h->unit_code = hdr[0x012];
    h->device_capacity = hdr[0x014];
    h->rom_version = hdr[0x01E];

    h->arm9_rom_offset = read_u32_le(hdr + 0x020);
    h->arm9_entry_addr = read_u32_le(hdr + 0x024);
    h->arm9_ram_addr = read_u32_le(hdr + 0x028);
    h->arm9_size = read_u32_le(hdr + 0x02C);

    h->arm7_rom_offset = read_u32_le(hdr + 0x030);
    h->arm7_entry_addr = read_u32_le(hdr + 0x034);
    h->arm7_ram_addr = read_u32_le(hdr + 0x038);
    h->arm7_size = read_u32_le(hdr + 0x03C);

    h->fnt_offset = read_u32_le(hdr + 0x040);
    h->fnt_size = read_u32_le(hdr + 0x044);
    h->fat_offset = read_u32_le(hdr + 0x048);
    h->fat_size = read_u32_le(hdr + 0x04C);

    h->arm9_overlay_offset = read_u32_le(hdr + 0x050);
    h->arm9_overlay_size = read_u32_le(hdr + 0x054);
    h->arm7_overlay_offset = read_u32_le(hdr + 0x058);
    h->arm7_overlay_size = read_u32_le(hdr + 0x05C);

    h->icon_banner_offset = read_u32_le(hdr + 0x068);
    h->total_used_rom_size = read_u32_le(hdr + 0x080);
    h->header_size = read_u32_le(hdr + 0x084);
    h->header_crc16 = read_u16_le(hdr + 0x15E);

    /* Load FNT if present */
    if (h->fnt_size > 0) {
        if ((uint64_t)h->fnt_offset + h->fnt_size > rom->rom_size) {
            return false;
        }
        rom->fnt_data = (uint8_t *)malloc(h->fnt_size);
        if (!rom->fnt_data) {
            return false;
        }
        if (nds_rom_read_raw(rom, h->fnt_offset, rom->fnt_data, h->fnt_size) != h->fnt_size) {
            return false;
        }
        rom->fnt_size = h->fnt_size;
    }

    /* Load FAT if present */
    if (h->fat_size >= 8) {
        if ((uint64_t)h->fat_offset + h->fat_size > rom->rom_size) {
            return false;
        }
        uint32_t count = h->fat_size / 8u;
        uint8_t *raw_fat = (uint8_t *)malloc(h->fat_size);
        if (!raw_fat) {
            return false;
        }
        if (nds_rom_read_raw(rom, h->fat_offset, raw_fat, h->fat_size) != h->fat_size) {
            free(raw_fat);
            return false;
        }
        rom->fat_entries = (NdsFatEntry *)calloc(count, sizeof(NdsFatEntry));
        if (!rom->fat_entries) {
            free(raw_fat);
            return false;
        }
        for (uint32_t i = 0; i < count; ++i) {
            rom->fat_entries[i].start = read_u32_le(raw_fat + i * 8u);
            rom->fat_entries[i].end = read_u32_le(raw_fat + i * 8u + 4u);
        }
        rom->fat_count = count;
        free(raw_fat);
    }

    /* Load ARM9 Overlay Table if present */
    if (h->arm9_overlay_size >= 32) {
        if ((uint64_t)h->arm9_overlay_offset + h->arm9_overlay_size > rom->rom_size) {
            return false;
        }
        uint32_t count = h->arm9_overlay_size / 32u;
        uint8_t *raw_ov = (uint8_t *)malloc(h->arm9_overlay_size);
        if (!raw_ov) {
            return false;
        }
        if (nds_rom_read_raw(rom, h->arm9_overlay_offset, raw_ov, h->arm9_overlay_size) != h->arm9_overlay_size) {
            free(raw_ov);
            return false;
        }
        rom->arm9_overlays = (NdsOverlayEntry *)calloc(count, sizeof(NdsOverlayEntry));
        if (!rom->arm9_overlays) {
            free(raw_ov);
            return false;
        }
        for (uint32_t i = 0; i < count; ++i) {
            const uint8_t *e = raw_ov + i * 32u;
            rom->arm9_overlays[i].overlay_id = read_u32_le(e + 0);
            rom->arm9_overlays[i].ram_addr = read_u32_le(e + 4);
            rom->arm9_overlays[i].ram_size = read_u32_le(e + 8);
            rom->arm9_overlays[i].bss_size = read_u32_le(e + 12);
            rom->arm9_overlays[i].static_init_start = read_u32_le(e + 16);
            rom->arm9_overlays[i].static_init_end = read_u32_le(e + 20);
            rom->arm9_overlays[i].file_id = read_u32_le(e + 24);
            rom->arm9_overlays[i].reserved = read_u32_le(e + 28);
        }
        rom->arm9_overlay_count = count;
        free(raw_ov);
    }

    return true;
}

NdsRom *nds_rom_open_file(const char *path) {
    if (!path) {
        return NULL;
    }
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long sz = ftell(fp);
    if (sz < 0x200) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);

    NdsRom *rom = (NdsRom *)calloc(1, sizeof(NdsRom));
    if (!rom) {
        fclose(fp);
        return NULL;
    }
    rom->fp = fp;
    rom->rom_size = (size_t)sz;
    if (!nds_rom_parse(rom)) {
        nds_rom_close(rom);
        return NULL;
    }
    return rom;
}

NdsRom *nds_rom_open_memory(const uint8_t *data, size_t size, bool copy) {
    if (!data || size < 0x200) {
        return NULL;
    }
    NdsRom *rom = (NdsRom *)calloc(1, sizeof(NdsRom));
    if (!rom) {
        return NULL;
    }
    if (copy) {
        rom->mem_buf = (uint8_t *)malloc(size);
        if (!rom->mem_buf) {
            free(rom);
            return NULL;
        }
        memcpy(rom->mem_buf, data, size);
        rom->owns_mem_buf = true;
    } else {
        rom->mem_buf = (uint8_t *)data;
        rom->owns_mem_buf = false;
    }
    rom->rom_size = size;
    if (!nds_rom_parse(rom)) {
        nds_rom_close(rom);
        return NULL;
    }
    return rom;
}

void nds_rom_close(NdsRom *rom) {
    if (!rom) {
        return;
    }
    if (rom->fp) {
        fclose(rom->fp);
    }
    if (rom->owns_mem_buf && rom->mem_buf) {
        free(rom->mem_buf);
    }
    free(rom->fnt_data);
    free(rom->fat_entries);
    free(rom->arm9_overlays);
    free(rom);
}

const NdsRomHeader *nds_rom_header(const NdsRom *rom) {
    return rom ? &rom->header : NULL;
}

bool nds_rom_verify_header_crc(const NdsRom *rom) {
    if (!rom) {
        return false;
    }
    return nds_crc16(rom->raw_header_for_crc, sizeof(rom->raw_header_for_crc)) == rom->header.header_crc16;
}

uint32_t nds_rom_file_count(const NdsRom *rom) {
    return rom ? rom->fat_count : 0;
}

uint32_t nds_rom_arm9_overlay_count(const NdsRom *rom) {
    return rom ? rom->arm9_overlay_count : 0;
}

bool nds_rom_get_arm9_overlay(const NdsRom *rom, uint32_t index, NdsOverlayEntry *out) {
    if (!rom || !out || index >= rom->arm9_overlay_count) {
        return false;
    }
    *out = rom->arm9_overlays[index];
    return true;
}

bool nds_rom_get_file_by_id(const NdsRom *rom, uint32_t file_id, NdsFileInfo *out) {
    if (!rom || !out || file_id >= rom->fat_count) {
        return false;
    }
    const NdsFatEntry *e = &rom->fat_entries[file_id];
    if (e->end < e->start || e->end > rom->rom_size) {
        return false;
    }
    out->file_id = file_id;
    out->rom_offset = e->start;
    out->size = e->end - e->start;
    return true;
}

static bool fnt_get_dir_info(const NdsRom *rom, uint16_t dir_id, uint32_t *sub_off, uint16_t *first_file_id) {
    if (!rom || !rom->fnt_data || rom->fnt_size < 8 || dir_id < 0xF000u) {
        return false;
    }
    uint32_t dir_idx = (uint32_t)(dir_id - 0xF000u);
    uint16_t total_dirs = read_u16_le(rom->fnt_data + 6);
    if (dir_idx >= total_dirs || (dir_idx + 1u) * 8u > rom->fnt_size) {
        return false;
    }
    const uint8_t *entry = rom->fnt_data + dir_idx * 8u;
    *sub_off = read_u32_le(entry + 0);
    *first_file_id = read_u16_le(entry + 4);
    return *sub_off < rom->fnt_size;
}

size_t nds_rom_list_dir(const NdsRom *rom, uint16_t dir_id, NdsDirEntry *out_entries, size_t max_entries) {
    uint32_t pos = 0;
    uint16_t file_id = 0;
    if (!fnt_get_dir_info(rom, dir_id, &pos, &file_id)) {
        return 0;
    }

    size_t count = 0;
    while (pos < rom->fnt_size) {
        uint8_t type_len = rom->fnt_data[pos++];
        if (type_len == 0) {
            break;
        }
        bool is_dir = (type_len & 0x80u) != 0;
        uint8_t name_len = (uint8_t)(type_len & 0x7Fu);
        if (pos + name_len + (is_dir ? 2u : 0u) > rom->fnt_size) {
            break;
        }
        const char *name_ptr = (const char *)(rom->fnt_data + pos);
        pos += name_len;
        uint32_t entry_id = 0;
        if (is_dir) {
            entry_id = read_u16_le(rom->fnt_data + pos);
            pos += 2;
        } else {
            entry_id = file_id++;
        }

        if (out_entries && count < max_entries) {
            size_t copy_len = name_len < sizeof(out_entries[count].name) - 1
                                  ? name_len
                                  : sizeof(out_entries[count].name) - 1;
            memcpy(out_entries[count].name, name_ptr, copy_len);
            out_entries[count].name[copy_len] = '\0';
            out_entries[count].is_directory = is_dir;
            out_entries[count].id = entry_id;
        }
        count++;
    }
    return count;
}

static bool fnt_find_in_dir(const NdsRom *rom, uint16_t dir_id, const char *seg, size_t seg_len, bool want_dir, uint32_t *out_id) {
    uint32_t pos = 0;
    uint16_t file_id = 0;
    if (!fnt_get_dir_info(rom, dir_id, &pos, &file_id)) {
        return false;
    }

    while (pos < rom->fnt_size) {
        uint8_t type_len = rom->fnt_data[pos++];
        if (type_len == 0) {
            break;
        }
        bool is_dir = (type_len & 0x80u) != 0;
        uint8_t name_len = (uint8_t)(type_len & 0x7Fu);
        if (pos + name_len + (is_dir ? 2u : 0u) > rom->fnt_size) {
            break;
        }
        const char *name_ptr = (const char *)(rom->fnt_data + pos);
        pos += name_len;
        uint32_t entry_id = 0;
        if (is_dir) {
            entry_id = read_u16_le(rom->fnt_data + pos);
            pos += 2;
        } else {
            entry_id = file_id++;
        }

        if (is_dir == want_dir && ascii_ieq(name_ptr, name_len, seg, seg_len)) {
            *out_id = entry_id;
            return true;
        }
    }
    return false;
}

uint16_t nds_rom_find_dir(const NdsRom *rom, const char *path) {
    if (!rom || !rom->fnt_data || !path) {
        return 0;
    }
    uint16_t cur_dir = 0xF000u;
    const char *p = path;
    while (*p == '/' || *p == '\\') {
        p++;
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
        if (seg_len == 0 || (seg_len == 1 && start[0] == '.')) {
            continue;
        }
        uint32_t next_id = 0;
        if (!fnt_find_in_dir(rom, cur_dir, start, seg_len, true, &next_id)) {
            return 0;
        }
        cur_dir = (uint16_t)next_id;
    }
    return cur_dir;
}

bool nds_rom_find_file(const NdsRom *rom, const char *path, NdsFileInfo *out) {
    if (!rom || !rom->fnt_data || !path || !out) {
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
            uint32_t file_id = 0;
            if (!fnt_find_in_dir(rom, cur_dir, start, seg_len, false, &file_id)) {
                return false;
            }
            return nds_rom_get_file_by_id(rom, file_id, out);
        } else {
            if (seg_len == 1 && start[0] == '.') {
                continue;
            }
            uint32_t next_dir = 0;
            if (!fnt_find_in_dir(rom, cur_dir, start, seg_len, true, &next_dir)) {
                return false;
            }
            cur_dir = (uint16_t)next_dir;
        }
    }
    return false;
}

size_t nds_rom_read_file_range(const NdsRom *rom, uint32_t file_id, uint32_t offset, void *dst, size_t len) {
    NdsFileInfo info;
    if (!nds_rom_get_file_by_id(rom, file_id, &info)) {
        return 0;
    }
    if (offset >= info.size) {
        return 0;
    }
    size_t avail = (size_t)(info.size - offset);
    if (len > avail) {
        len = avail;
    }
    return nds_rom_read_raw(rom, info.rom_offset + offset, dst, len);
}

size_t nds_rom_read_file(const NdsRom *rom, uint32_t file_id, void *dst, size_t dst_capacity) {
    NdsFileInfo info;
    if (!nds_rom_get_file_by_id(rom, file_id, &info)) {
        return 0;
    }
    if (dst_capacity < info.size) {
        return 0;
    }
    return nds_rom_read_raw(rom, info.rom_offset, dst, info.size);
}
