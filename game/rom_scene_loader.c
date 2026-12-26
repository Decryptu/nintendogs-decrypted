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

static void set_bg_ctrl(int eng, int bg, int scr_size, GXBGColorMode cm, u32 scr_base, u32 char_base, int prio) {
    if (eng == 0) {
        if (bg == 1) { G2_SetBG1Control(GX_BG_TYPE_TEXT, scr_size, cm, scr_base, char_base); G2_SetBG1Priority(prio); G2_SetBG1Offset(0, 0); }
        else if (bg == 2) { G2_SetBG2Control(GX_BG_TYPE_TEXT, scr_size, cm, scr_base, char_base); G2_SetBG2Priority(prio); G2_SetBG2Offset(0, 0); }
        else if (bg == 3) { G2_SetBG3Control(GX_BG_TYPE_TEXT, scr_size, cm, scr_base, char_base); G2_SetBG3Priority(prio); G2_SetBG3Offset(0, 0); }
    } else {
        if (bg == 1) { G2S_SetBG1Control(GX_BG_TYPE_TEXT, scr_size, cm, scr_base, char_base); G2S_SetBG1Priority(prio); G2S_SetBG1Offset(0, 0); }
        else if (bg == 2) { G2S_SetBG2Control(GX_BG_TYPE_TEXT, scr_size, cm, scr_base, char_base); G2S_SetBG2Priority(prio); G2S_SetBG2Offset(0, 0); }
        else if (bg == 3) { G2S_SetBG3Control(GX_BG_TYPE_TEXT, scr_size, cm, scr_base, char_base); G2S_SetBG3Priority(prio); G2S_SetBG3Offset(0, 0); }
    }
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

    /* Reset target engine VRAM so previous scene tiles never bleed through. */
    Ds2dEngine *eng = ds2d_get_engine(engine_id);
    memset(eng->vram_bg, 0, sizeof(eng->vram_bg));
    memset(eng->bg_pltt, 0, sizeof(eng->bg_pltt));

    bool have_char = false;
    bool is_8bpp = false;
    int scr_count = 0;
    uint32_t colors_loaded = 0;
    int bg_pltt_idx = -1;
    int first_pltt_idx = -1;
    int char_idx = -1;

    /* Pass 1: locate RGCN and pick the BG palette (the RLCN right after RGCN when multiple exist). */
    for (uint32_t i = 0; i < narc.file_count; ++i) {
        NarcFileView fv;
        if (!narc_get_file_by_id(&narc, i, &fv) || !fv.data || fv.size < 16u) continue;
        size_t eff_sz = 0;
        bool owned = false;
        uint8_t *eff = maybe_decompress(fv.data, fv.size, &eff_sz, &owned);

        DsNclrInfo nclr;
        DsNcgrInfo ncgr;
        if (char_idx < 0 && ds_parse_ncgr(eff, eff_sz, &ncgr)) {
            char_idx = (int)i;
        } else if (ds_parse_nclr(eff, eff_sz, &nclr)) {
            if (first_pltt_idx < 0) first_pltt_idx = (int)i;
            if (char_idx >= 0 && bg_pltt_idx < 0) bg_pltt_idx = (int)i;
        }
        if (owned) free(eff);
    }
    if (bg_pltt_idx < 0) bg_pltt_idx = first_pltt_idx;

    /* Pass 2: load chosen BG palette, character tiles, and up to 3 NSCR layers onto BG1..BG3. */
    for (uint32_t i = 0; i < narc.file_count; ++i) {
        NarcFileView fv;
        if (!narc_get_file_by_id(&narc, i, &fv) || !fv.data || fv.size < 16u) continue;
        size_t eff_sz = 0;
        bool owned = false;
        uint8_t *eff = maybe_decompress(fv.data, fv.size, &eff_sz, &owned);

        DsNclrInfo nclr;
        DsNcgrInfo ncgr;
        DsNscrInfo nscr;

        if ((int)i == bg_pltt_idx && ds_parse_nclr(eff, eff_sz, &nclr)) {
            u32 bytes = nclr.color_count * 2u;
            if (engine_id == 0) GX_LoadBGPltt(nclr.colors, 0, bytes);
            else                GXS_LoadBGPltt(nclr.colors, 0, bytes);
            colors_loaded = nclr.color_count;
        } else if ((int)i == char_idx && ds_parse_ncgr(eff, eff_sz, &ncgr)) {
            is_8bpp = ncgr.is_8bpp;
            GXBGColorMode cm = is_8bpp ? GX_BG_COLORMODE_256 : GX_BG_COLORMODE_16;
            set_bg_ctrl(engine_id, 1, GX_BG_SCRSIZE_TEXT_256x256, cm, 0x0000u, 0x4000u, 1);
            if (engine_id == 0) GX_LoadBGChar(1, ncgr.tiles, 0, ncgr.data_size);
            else                GXS_LoadBGChar(1, ncgr.tiles, 0, ncgr.data_size);
            have_char = true;
        } else if (scr_count < 3 && ds_parse_nscr(eff, eff_sz, &nscr)) {
            int bg_slot = 1 + scr_count;
            u32 scr_base = (u32)scr_count * 0x1000u;
            int scr_sz_enum = (nscr.width_px > 256) ? GX_BG_SCRSIZE_TEXT_512x256 : GX_BG_SCRSIZE_TEXT_256x256;
            GXBGColorMode cm = is_8bpp ? GX_BG_COLORMODE_256 : GX_BG_COLORMODE_16;
            set_bg_ctrl(engine_id, bg_slot, scr_sz_enum, cm, scr_base, 0x4000u, bg_slot);
            u32 bytes = nscr.entry_count * 2u;
            if (engine_id == 0) GX_LoadBGScr(bg_slot, nscr.entries, 0, bytes);
            else                GXS_LoadBGScr(bg_slot, nscr.entries, 0, bytes);
            scr_count++;
        }

        if (owned) free(eff);
    }

    /* Ensure all loaded BG slots share the final detected color mode. */
    GXBGColorMode final_cm = is_8bpp ? GX_BG_COLORMODE_256 : GX_BG_COLORMODE_16;
    int planes = (engine_id == 0 && eng->bg0_as_3d) ? GX_PLANEMASK_BG0 : 0;
    for (int s = 0; s < scr_count; ++s) {
        eng->bg[1 + s].color_mode = (int)final_cm;
        planes |= (1 << (1 + s));
    }
    if (engine_id == 0) GX_SetVisiblePlane(planes);
    else                GXS_SetVisiblePlane(planes);

    if (out_color_count) *out_color_count = colors_loaded;
    free(narc_buf);
    return (bg_pltt_idx >= 0) && have_char && (scr_count > 0);
}

bool rom_load_nsbmd_model(const char *nitrofs_path, NsbmdModel *out_model) {
    if (!nitrofs_path || !out_model) return false;
    size_t sz = 0;
    uint8_t *buf = read_nitrofs_file_alloc(nitrofs_path, &sz);
    if (!buf) return false;

    bool ok = false;
    if (sz >= 16u && memcmp(buf, "BMD0", 4) == 0) {
        ok = nsbmd_load_from_memory(buf, sz, out_model);
    } else if (sz >= 16u && memcmp(buf, "NARC", 4) == 0) {
        NarcArchive narc;
        if (narc_open(&narc, buf, sz)) {
            for (uint32_t i = 0; i < narc.file_count; ++i) {
                NarcFileView fv;
                if (!narc_get_file_by_id(&narc, i, &fv) || !fv.data || fv.size < 16u) continue;
                if (memcmp(fv.data, "BMD0", 4) == 0) {
                    ok = nsbmd_load_from_memory(fv.data, fv.size, out_model);
                    if (ok) break;
                }
            }
        }
    }

    free(buf);
    return ok;
}

bool rom_load_nsbca_from_narc(const char *narc_path, uint32_t subfile_idx, NsbcaAnim *out_anim) {
    if (!narc_path || !out_anim) return false;
    size_t sz = 0;
    uint8_t *buf = read_nitrofs_file_alloc(narc_path, &sz);
    if (!buf) return false;

    bool ok = false;
    NarcArchive narc;
    NarcFileView fv;
    if (narc_open(&narc, buf, sz) && narc_get_file_by_id(&narc, subfile_idx, &fv) && fv.data) {
        ok = nsbca_load_from_memory(fv.data, fv.size, out_anim);
    }
    free(buf);
    return ok;
}

bool rom_load_nsbca_file(const char *nitrofs_path, NsbcaAnim *out_anim) {
    if (!nitrofs_path || !out_anim) return false;
    size_t sz = 0;
    uint8_t *buf = read_nitrofs_file_alloc(nitrofs_path, &sz);
    if (!buf) return false;
    bool ok = nsbca_load_from_memory(buf, sz, out_anim);
    free(buf);
    return ok;
}

bool rom_load_sdat_swav(uint32_t swar_idx, uint32_t sample_idx,
                        int16_t **out_pcm, uint32_t *out_sample_count, uint32_t *out_rate) {
    size_t sdat_sz = 0;
    uint8_t *sdat = read_nitrofs_file_alloc("/Audio/sound_data.sdat", &sdat_sz);
    if (!sdat) return false;

    bool ok = false;
    DsSdatInfo info;
    uint32_t fat_id = 0;
    DsSdatFatEntry fe;
    if (ds_parse_sdat(sdat, sdat_sz, &info) &&
        ds_sdat_get_swar_fat_id(sdat, sdat_sz, &info, swar_idx, &fat_id) &&
        ds_sdat_get_fat_entry(sdat, sdat_sz, &info, fat_id, &fe)) {
        ok = ds_swar_decode_sample(sdat + fe.offset, fe.size, sample_idx,
                                   out_pcm, out_sample_count, out_rate);
    }

    free(sdat);
    return ok;
}

bool rom_load_sdat_sseq(uint32_t seq_idx, SseqPlayer *out_player) {
    if (!out_player) return false;
    size_t sdat_sz = 0;
    uint8_t *sdat = read_nitrofs_file_alloc("/Audio/sound_data.sdat", &sdat_sz);
    if (!sdat) return false;

    bool ok = false;
    DsSdatInfo info;
    uint32_t fat_id = 0;
    DsSdatFatEntry fe;
    if (ds_parse_sdat(sdat, sdat_sz, &info) &&
        ds_sdat_get_seq_fat_id(sdat, sdat_sz, &info, seq_idx, &fat_id) &&
        ds_sdat_get_fat_entry(sdat, sdat_sz, &info, fat_id, &fe)) {
        ok = sseq_player_load(out_player, sdat + fe.offset, fe.size);
        if (ok) {
            sseq_player_load_sbnk_from_sdat(out_player, sdat, sdat_sz, seq_idx);
        }
    }

    free(sdat);
    return ok;
}

RomSceneSummary rom_load_title_scene(void) {
    RomSceneSummary sum;
    memset(&sum, 0, sizeof(sum));

    /* Engine 0 = Bottom (primary interactive screen), Engine 1 = Top (info/logo screen). */
    sum.title_main_loaded = rom_load_2d_narc_to_engine("/2D/title_bg_00.narc", 0, &sum.title_main_colors);
    sum.title_sub_loaded  = rom_load_2d_narc_to_engine("/2D/title_00.narc", 1, &sum.title_sub_colors);

    /* Probe /Audio/sound_data.sdat header + FAT */
    FSFile sf;
    FS_InitFile(&sf);
    if (FS_OpenFile(&sf, "/Audio/sound_data.sdat")) {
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
