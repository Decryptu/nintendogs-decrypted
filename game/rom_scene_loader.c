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
        memcmp(data, "NSCR", 4) == 0 || memcmp(data, "NCER", 4) == 0 ||
        memcmp(data, "JNCD", 4) == 0 || memcmp(data, "JNCL", 4) == 0) {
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

static uint16_t rd_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Decode Nintendogs retail JNCD + JNCL button sprites directly into DS 2D OAM hardware registers. */
static bool load_jncd_jncl_to_oam(Ds2dEngine *eng, const uint8_t *jncd, size_t jncd_sz,
                                  const uint8_t *jncl, size_t jncl_sz) {
    if (!eng || !jncd || !jncl || jncd_sz < 28u || jncl_sz < 8u) return false;
    if (memcmp(jncd, "JNCD", 4) != 0 || memcmp(jncl, "JNCL", 4) != 0) return false;

    uint16_t ncells  = rd_u16_le(jncd + 6u);
    uint32_t o_ci    = rd_u32_le(jncd + 8u);
    uint32_t o_oam   = rd_u32_le(jncd + 12u);
    uint32_t o_tiles = rd_u32_le(jncd + 16u);
    uint32_t sz_tile = rd_u32_le(jncd + 20u);
    if ((size_t)o_tiles > jncd_sz || (size_t)sz_tile > jncd_sz - (size_t)o_tiles ||
        (size_t)o_ci > jncd_sz || (size_t)ncells * 6u > jncd_sz - (size_t)o_ci ||
        (size_t)o_oam > jncd_sz) return false;

    size_t copy_sz = (sz_tile < DS2D_VRAM_OBJ_SIZE) ? (size_t)sz_tile : (size_t)DS2D_VRAM_OBJ_SIZE;
    memcpy(eng->vram_obj, jncd + o_tiles, copy_sz);

    uint16_t layout_cnt = rd_u16_le(jncl + 6u);
    /* Large JNCL tables (> 16 entries) are multi-state scroll/UI pools that require
     * per-scene visibility masks; skip dumping all states on top of each other. */
    if (layout_cnt == 0u || layout_cnt > 16u) return false;
    int oam_slot = 0;
    for (uint16_t li = 0; li < layout_cnt && oam_slot < DS_OAM_COUNT; ++li) {
        size_t loff = 8u + (size_t)li * 8u;
        if (loff + 8u > jncl_sz) break;
        uint16_t raw_x = rd_u16_le(jncl + loff + 0u);
        uint16_t raw_y = rd_u16_le(jncl + loff + 2u);
        uint32_t cell_id = rd_u32_le(jncl + loff + 4u);
        if (cell_id >= ncells) continue;

        /* JNCL coordinates use bit 12 (0x1000) as screen-space origin flag; lower bits are signed offset */
        int base_x = (int)(raw_x & 0x01FFu);
        int base_y = (int)(raw_y & 0x00FFu);
        if (base_x >= 256) base_x -= 512;
        if (base_y >= 192) base_y -= 256;

        size_t cioff = (size_t)o_ci + (size_t)cell_id * 6u;
        uint8_t cell_w     = jncd[cioff + 0u];
        uint8_t cell_h     = jncd[cioff + 1u];
        uint16_t first_oam = rd_u16_le(jncd + cioff + 2u);
        uint16_t num_oam   = rd_u16_le(jncd + cioff + 4u);

        for (uint16_t oi = 0; oi < num_oam && oam_slot < DS_OAM_COUNT; ++oi) {
            size_t eoff = (size_t)o_oam + (size_t)(first_oam + oi) * 12u;
            if (eoff + 12u > jncd_sz) break;
            uint16_t a0 = rd_u16_le(jncd + eoff + 0u);
            uint16_t a1 = rd_u16_le(jncd + eoff + 2u);
            uint16_t a2 = rd_u16_le(jncd + eoff + 4u);
            uint16_t tile_start = rd_u16_le(jncd + eoff + 8u);

            int rel_y = (int)(int8_t)(a0 & 0xFFu);
            int rel_x = (int)(a1 & 0x1FFu);
            if (rel_x >= 256) rel_x -= 512;

            /* JNCL (base_x, base_y) is the center anchor of the cell */
            int sx = base_x - (int)(cell_w / 2u) + rel_x;
            int sy = base_y - (int)(cell_h / 2u) + rel_y;
            if (sx < -64 || sx >= 256 || sy < -64 || sy >= 192) continue;

            uint16_t final_a0 = (a0 & 0xFF00u) | (uint16_t)(sy & 0xFF);
            uint16_t final_a1 = (a1 & 0xFE00u) | (uint16_t)(sx & 0x1FF);
            /* tile_start is in 128-byte boundary units -> 4 * 32-byte tiles */
            uint16_t final_a2 = (a2 & 0xFC00u) | (uint16_t)((tile_start * 4u) & 0x03FFu);

            eng->oam[oam_slot].attr0 = final_a0;
            eng->oam[oam_slot].attr1 = final_a1;
            eng->oam[oam_slot].attr2 = final_a2;
            oam_slot++;
        }
    }
    return oam_slot > 0;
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

    /* Reset target engine BG + OBJ VRAM/OAM so previous scene tiles never bleed through. */
    Ds2dEngine *eng = ds2d_get_engine(engine_id);
    memset(eng->vram_bg, 0, sizeof(eng->vram_bg));
    memset(eng->bg_pltt, 0, sizeof(eng->bg_pltt));
    memset(eng->vram_obj, 0, sizeof(eng->vram_obj));
    memset(eng->obj_pltt, 0, sizeof(eng->obj_pltt));
    for (int oi = 0; oi < DS_OAM_COUNT; ++oi) {
        eng->oam[oi].attr0 = (2u << 8); /* Disabled/hidden */
        eng->oam[oi].attr1 = 0u;
        eng->oam[oi].attr2 = 0u;
    }

    bool have_char = false;
    bool is_8bpp = false;
    bool have_oam = false;
    int scr_count = 0;
    uint32_t colors_loaded = 0;
    int bg_pltt_idx = -1;
    int obj_pltt_idx = -1;
    int first_pltt_idx = -1;
    int second_pltt_idx = -1;
    int char_idx = -1;
    int jncd_idx = -1;
    int jncl_idx = -1;

    /* Pass 1: locate RGCN, BG/OBJ palettes, and JNCD/JNCL retail button sprite sheets. */
    for (uint32_t i = 0; i < narc.file_count; ++i) {
        NarcFileView fv;
        if (!narc_get_file_by_id(&narc, i, &fv) || !fv.data || fv.size < 8u) continue;
        size_t eff_sz = 0;
        bool owned = false;
        uint8_t *eff = maybe_decompress(fv.data, fv.size, &eff_sz, &owned);

        DsNclrInfo nclr;
        DsNcgrInfo ncgr;
        if (char_idx < 0 && eff_sz >= 16u && ds_parse_ncgr(eff, eff_sz, &ncgr)) {
            char_idx = (int)i;
        } else if (eff_sz >= 16u && ds_parse_nclr(eff, eff_sz, &nclr)) {
            if (first_pltt_idx < 0) first_pltt_idx = (int)i;
            else if (second_pltt_idx < 0) second_pltt_idx = (int)i;
            if (char_idx >= 0 && bg_pltt_idx < 0) bg_pltt_idx = (int)i;
        } else if (jncd_idx < 0 && eff_sz >= 28u && memcmp(eff, "JNCD", 4) == 0) {
            jncd_idx = (int)i;
        } else if (jncl_idx < 0 && eff_sz >= 8u && memcmp(eff, "JNCL", 4) == 0) {
            jncl_idx = (int)i;
        }
        if (owned) free(eff);
    }
    if (bg_pltt_idx < 0) bg_pltt_idx = first_pltt_idx;
    if (second_pltt_idx >= 0) {
        obj_pltt_idx = (bg_pltt_idx == first_pltt_idx) ? second_pltt_idx : first_pltt_idx;
    } else {
        obj_pltt_idx = bg_pltt_idx;
    }

    /* Pass 2: load chosen BG & OBJ palettes, character tiles, and up to 3 NSCR layers onto BG1..BG3. */
    for (uint32_t i = 0; i < narc.file_count; ++i) {
        NarcFileView fv;
        if (!narc_get_file_by_id(&narc, i, &fv) || !fv.data || fv.size < 16u) continue;
        size_t eff_sz = 0;
        bool owned = false;
        uint8_t *eff = maybe_decompress(fv.data, fv.size, &eff_sz, &owned);

        DsNclrInfo nclr;
        DsNcgrInfo ncgr;
        DsNscrInfo nscr;

        if (((int)i == bg_pltt_idx || (int)i == obj_pltt_idx) && ds_parse_nclr(eff, eff_sz, &nclr)) {
            u32 bytes = nclr.color_count * 2u;
            if ((int)i == bg_pltt_idx) {
                if (engine_id == 0) GX_LoadBGPltt(nclr.colors, 0, bytes);
                else                GXS_LoadBGPltt(nclr.colors, 0, bytes);
                colors_loaded = nclr.color_count;
            }
            if ((int)i == obj_pltt_idx) {
                if (engine_id == 0) GX_LoadOBJPltt(nclr.colors, 0, bytes);
                else                GXS_LoadOBJPltt(nclr.colors, 0, bytes);
            }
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

    /* Pass 3: load JNCD + JNCL retail button sprites onto hardware OAM layer.
     * Skip on title_00.narc where animated logo tiles are positioned dynamically. */
    if (jncd_idx >= 0 && jncl_idx >= 0 && strstr(nitrofs_path, "title_") == NULL) {
        NarcFileView fv_cd, fv_cl;
        if (narc_get_file_by_id(&narc, (uint32_t)jncd_idx, &fv_cd) &&
            narc_get_file_by_id(&narc, (uint32_t)jncl_idx, &fv_cl) &&
            fv_cd.data && fv_cl.data) {
            size_t cd_sz = 0, cl_sz = 0;
            bool cd_owned = false, cl_owned = false;
            uint8_t *cd_buf = maybe_decompress(fv_cd.data, fv_cd.size, &cd_sz, &cd_owned);
            uint8_t *cl_buf = maybe_decompress(fv_cl.data, fv_cl.size, &cl_sz, &cl_owned);
            if (cd_buf && cl_buf) {
                have_oam = load_jncd_jncl_to_oam(eng, cd_buf, cd_sz, cl_buf, cl_sz);
            }
            if (cd_owned) free(cd_buf);
            if (cl_owned) free(cl_buf);
        }
    }

    /* Ensure all loaded BG slots share the final detected color mode. */
    GXBGColorMode final_cm = is_8bpp ? GX_BG_COLORMODE_256 : GX_BG_COLORMODE_16;
    int planes = (engine_id == 0 && eng->bg0_as_3d) ? GX_PLANEMASK_BG0 : 0;
    for (int s = 0; s < scr_count; ++s) {
        eng->bg[1 + s].color_mode = (int)final_cm;
        planes |= (1 << (1 + s));
    }
    if (have_oam) {
        planes |= GX_PLANEMASK_OBJ;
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

static uint8_t *g_cached_sdat = NULL;
static size_t g_cached_sdat_sz = 0;

static const uint8_t *get_cached_sdat(size_t *out_sz) {
    if (!g_cached_sdat) {
        g_cached_sdat = read_nitrofs_file_alloc("/Audio/sound_data.sdat", &g_cached_sdat_sz);
    }
    if (out_sz) *out_sz = g_cached_sdat_sz;
    return g_cached_sdat;
}

bool rom_load_sdat_swav(uint32_t swar_idx, uint32_t sample_idx,
                        int16_t **out_pcm, uint32_t *out_sample_count, uint32_t *out_rate) {
    size_t sdat_sz = 0;
    const uint8_t *sdat = get_cached_sdat(&sdat_sz);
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
    return ok;
}

bool rom_load_sdat_sseq(uint32_t seq_idx, SseqPlayer *out_player) {
    if (!out_player) return false;
    size_t sdat_sz = 0;
    const uint8_t *sdat = get_cached_sdat(&sdat_sz);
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
