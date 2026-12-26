#include "rom_scene_loader.h"

#include "ds_2d.h"
#include "ds_audio.h"
#include "narc.h"
#include "nitro.h"
#include "nitro_compress.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *read_nitrofs_file_alloc(const char *path, size_t *out_size) {
    FSFile f;
    FS_InitFile(&f);
    if (!FS_OpenFile(&f, path)) {
        return NULL;
    }
    u32 len = FS_GetLength(&f);
    if (len == 0u) {
        FS_CloseFile(&f);
        return NULL;
    }
    uint8_t *buf = (uint8_t *)malloc(len);
    if (!buf) {
        FS_CloseFile(&f);
        return NULL;
    }
    s32 got = FS_ReadFile(&f, buf, (s32)len);
    FS_CloseFile(&f);
    if (got != (s32)len) {
        free(buf);
        return NULL;
    }
    *out_size = len;
    return buf;
}

/* Decompress if buffer starts with DS LZ77 (0x10) / RLE (0x30) / Huffman (0x24/0x28)
 * and doesn't already start with a known Nitro magic. */
static uint8_t *maybe_decompress(const uint8_t *data, size_t size, size_t *out_size, bool *out_owned) {
    *out_owned = false;
    if (!data || size < 8u) {
        *out_size = size;
        return (uint8_t *)data;
    }
    if (memcmp(data, "RLCN", 4) == 0 || memcmp(data, "RGCN", 4) == 0 ||
        memcmp(data, "RCSN", 4) == 0 || memcmp(data, "RECN", 4) == 0 ||
        memcmp(data, "NCLR", 4) == 0 || memcmp(data, "NCGR", 4) == 0 ||
        memcmp(data, "NSCR", 4) == 0 || memcmp(data, "NCER", 4) == 0) {
        *out_size = size;
        return (uint8_t *)data;
    }
    uint8_t tag = data[0];
    if (tag == 0x10u || tag == 0x30u || tag == 0x24u || tag == 0x28u) {
        size_t dec_sz = nitro_uncomp_get_size(data, size);
        if (dec_sz > 0u && dec_sz <= 4u * 1024u * 1024u) {
            uint8_t *dec = (uint8_t *)malloc(dec_sz);
            if (dec) {
                size_t got = nitro_uncomp_auto(data, size, dec, dec_sz);
                if (got > 0u) {
                    *out_size = got;
                    *out_owned = true;
                    return dec;
                }
                free(dec);
            }
        }
    }
    *out_size = size;
    return (uint8_t *)data;
}

bool rom_load_2d_narc_to_engine(const char *nitrofs_path, int engine_id, uint32_t *out_color_count) {
    size_t narc_sz = 0;
    uint8_t *narc_buf = read_nitrofs_file_alloc(nitrofs_path, &narc_sz);
    if (!narc_buf) return false;

    NarcArchive narc;
    if (!narc_open(&narc, narc_buf, narc_sz)) {
        free(narc_buf);
        return false;
    }

    bool have_pltt = false;
    bool have_char = false;
    bool have_scr = false;
    bool is_8bpp = false;
    uint32_t colors_loaded = 0;

    /* Configure BG1: screen base 0x0000, char base 0x4000 */
    if (engine_id == 0) {
        G2_SetBG1Control(GX_BG_TYPE_TEXT, GX_BG_SCRSIZE_TEXT_256x256, GX_BG_COLORMODE_256, 0x0000u, 0x4000u);
        G2_SetBG1Priority(1);
        G2_SetBG1Offset(0, 0);
    } else {
        G2S_SetBG1Control(GX_BG_TYPE_TEXT, GX_BG_SCRSIZE_TEXT_256x256, GX_BG_COLORMODE_256, 0x0000u, 0x4000u);
        G2S_SetBG1Priority(1);
        G2S_SetBG1Offset(0, 0);
    }

    for (uint32_t i = 0; i < narc.file_count; ++i) {
        NarcFileView fv;
        if (!narc_get_file_by_id(&narc, i, &fv) || !fv.data || fv.size < 16u) continue;
        const uint8_t *sub = fv.data;
        size_t sub_sz = fv.size;

        size_t eff_sz = 0;
        bool owned = false;
        uint8_t *eff = maybe_decompress(sub, sub_sz, &eff_sz, &owned);

        DsNclrInfo nclr;
        DsNcgrInfo ncgr;
        DsNscrInfo nscr;

        if (!have_pltt && ds_parse_nclr(eff, eff_sz, &nclr)) {
            u32 bytes = nclr.color_count * 2u;
            if (engine_id == 0) GX_LoadBGPltt(nclr.colors, 0, bytes);
            else                GXS_LoadBGPltt(nclr.colors, 0, bytes);
            colors_loaded = nclr.color_count;
            have_pltt = true;
        } else if (!have_char && ds_parse_ncgr(eff, eff_sz, &ncgr)) {
            is_8bpp = ncgr.is_8bpp;
            GXBGColorMode cm = is_8bpp ? GX_BG_COLORMODE_256 : GX_BG_COLORMODE_16;
            if (engine_id == 0) {
                G2_SetBG1Control(GX_BG_TYPE_TEXT, GX_BG_SCRSIZE_TEXT_256x256, cm, 0x0000u, 0x4000u);
                GX_LoadBGChar(1, ncgr.tiles, 0, ncgr.data_size);
            } else {
                G2S_SetBG1Control(GX_BG_TYPE_TEXT, GX_BG_SCRSIZE_TEXT_256x256, cm, 0x0000u, 0x4000u);
                GXS_LoadBGChar(1, ncgr.tiles, 0, ncgr.data_size);
            }
            have_char = true;
        } else if (!have_scr && ds_parse_nscr(eff, eff_sz, &nscr)) {
            u32 bytes = nscr.entry_count * 2u;
            if (engine_id == 0) GX_LoadBGScr(1, nscr.entries, 0, bytes);
            else                GXS_LoadBGScr(1, nscr.entries, 0, bytes);
            have_scr = true;
        }

        if (owned) free(eff);
    }

    if (have_pltt && have_char && have_scr) {
        if (engine_id == 0) GX_SetVisiblePlane(GX_GetVisiblePlane() | GX_PLANEMASK_BG1);
        else                GXS_SetVisiblePlane(GXS_GetVisiblePlane() | GX_PLANEMASK_BG1);
    }

    if (out_color_count) *out_color_count = colors_loaded;
    free(narc_buf);
    return have_pltt && have_char && have_scr;
}

RomSceneSummary rom_load_title_scene(void) {
    RomSceneSummary sum;
    memset(&sum, 0, sizeof(sum));

    /* Load real retail Nintendogs title screen 2D NARCs onto Main & Sub screens */
    sum.title_main_loaded = rom_load_2d_narc_to_engine("/2D/title_00.narc", 0, &sum.title_main_colors);
    sum.title_sub_loaded  = rom_load_2d_narc_to_engine("/2D/title_bg_00.narc", 1, &sum.title_sub_colors);

    /* Probe /Audio/sound_data.sdat header + FAT */
    FSFile sf;
    FS_InitFile(&sf);
    if (FS_OpenFile(&sf, "/Audio/sound_data.sdat")) {
        /* Read first 128 KiB to parse SDAT header & FAT count without loading full 6.5 MB */
        uint8_t header_buf[64];
        if (FS_ReadFile(&sf, header_buf, sizeof(header_buf)) == (s32)sizeof(header_buf)) {
            DsSdatInfo sinfo;
            if (ds_parse_sdat(header_buf, sizeof(header_buf), &sinfo)) {
                sum.sdat_loaded = true;
                if (sinfo.fat_offset > 0 && FS_SeekFile(&sf, (s32)sinfo.fat_offset, FS_SEEK_SET)) {
                    uint8_t fat_hdr[12];
                    if (FS_ReadFile(&sf, fat_hdr, sizeof(fat_hdr)) == 12 &&
                        memcmp(fat_hdr, "FAT ", 4) == 0) {
                        sum.sdat_fat_entries = (uint32_t)fat_hdr[8] |
                                               ((uint32_t)fat_hdr[9] << 8) |
                                               ((uint32_t)fat_hdr[10] << 16) |
                                               ((uint32_t)fat_hdr[11] << 24);
                    }
                }
            }
        }
        FS_CloseFile(&sf);
    }

    return sum;
}
