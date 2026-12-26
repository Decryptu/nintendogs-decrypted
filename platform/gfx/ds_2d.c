#include "ds_2d.h"

#include <string.h>

static Ds2dEngine g_ds2d_engines[2];
static bool g_ds2d_initialized = false;

static uint16_t read_u16_le(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t read_u32_le(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint8_t clamp_u8(int v) {
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (uint8_t)v;
}

uint32_t ds2d_rgb555_to_rgba8888(uint16_t rgb555, uint8_t alpha) {
    uint32_t r5 = (uint32_t)(rgb555 & 0x1Fu);
    uint32_t g5 = (uint32_t)((rgb555 >> 5) & 0x1Fu);
    uint32_t b5 = (uint32_t)((rgb555 >> 10) & 0x1Fu);
    uint32_t r8 = (r5 << 3) | (r5 >> 2);
    uint32_t g8 = (g5 << 3) | (g5 >> 2);
    uint32_t b8 = (b5 << 3) | (b5 >> 2);
    return r8 | (g8 << 8) | (b8 << 16) | ((uint32_t)alpha << 24);
}

void ds2d_engine_init(Ds2dEngine *eng) {
    if (!eng) return;
    memset(eng, 0, sizeof(*eng));
    for (int i = 0; i < 4; ++i) {
        eng->bg[i].priority = i;
        eng->bg[i].pa = 256;
        eng->bg[i].pd = 256;
    }
}

Ds2dEngine *ds2d_get_engine(int engine_id) {
    if (!g_ds2d_initialized) {
        ds2d_engine_init(&g_ds2d_engines[0]);
        ds2d_engine_init(&g_ds2d_engines[1]);
        g_ds2d_initialized = true;
    }
    return &g_ds2d_engines[(engine_id == 1) ? 1 : 0];
}

static uint32_t sample_bg_text(const Ds2dEngine *eng, const Ds2dBgLayer *bg, int sx, int sy) {
    int map_w = (bg->screen_size == GX_BG_SCRSIZE_TEXT_512x256 ||
                 bg->screen_size == GX_BG_SCRSIZE_TEXT_512x512) ? 512 : 256;
    int map_h = (bg->screen_size == GX_BG_SCRSIZE_TEXT_256x512 ||
                 bg->screen_size == GX_BG_SCRSIZE_TEXT_512x512) ? 512 : 256;

    int x = (sx + bg->scroll_x) & (map_w - 1);
    int y = (sy + bg->scroll_y) & (map_h - 1);

    int tx = x >> 3;
    int ty = y >> 3;
    int block = 0;
    if (tx >= 32) {
        block += 1;
        tx -= 32;
    }
    if (ty >= 32) {
        block += (map_w == 512) ? 2 : 1;
        ty -= 32;
    }

    uint32_t map_addr = bg->scr_base + (uint32_t)((block * 1024 + ty * 32 + tx) * 2);
    if (map_addr + 2u > DS2D_VRAM_BG_SIZE) return 0u;

    uint16_t entry = read_u16_le(eng->vram_bg + map_addr);
    uint32_t tile_idx = entry & 0x03FFu;
    bool hflip = (entry & 0x0400u) != 0;
    bool vflip = (entry & 0x0800u) != 0;
    uint32_t pal_bank = (entry >> 12) & 0x0Fu;

    int px = x & 7;
    int py = y & 7;
    if (hflip) px = 7 - px;
    if (vflip) py = 7 - py;

    if (bg->color_mode == GX_BG_COLORMODE_256) {
        uint32_t addr = bg->char_base + tile_idx * 64u + (uint32_t)(py * 8 + px);
        if (addr >= DS2D_VRAM_BG_SIZE) return 0u;
        uint8_t idx = eng->vram_bg[addr];
        if (idx == 0) return 0u;
        return ds2d_rgb555_to_rgba8888(eng->bg_pltt[idx], 255u);
    } else {
        uint32_t addr = bg->char_base + tile_idx * 32u + (uint32_t)(py * 4 + (px >> 1));
        if (addr >= DS2D_VRAM_BG_SIZE) return 0u;
        uint8_t byte = eng->vram_bg[addr];
        uint8_t nibble = (px & 1) ? (byte >> 4) : (byte & 0x0Fu);
        if (nibble == 0) return 0u;
        uint32_t color_idx = pal_bank * 16u + nibble;
        return ds2d_rgb555_to_rgba8888(eng->bg_pltt[color_idx & 0xFFu], 255u);
    }
}

static uint32_t sample_bg_affine(const Ds2dEngine *eng, const Ds2dBgLayer *bg, int sx, int sy) {
    int dim = 128 << (bg->screen_size & 3);
    int32_t fx = bg->ref_x + bg->pa * sx + bg->pb * sy;
    int32_t fy = bg->ref_y + bg->pc * sx + bg->pd * sy;
    int x = fx >> 8;
    int y = fy >> 8;

    if (bg->wrap) {
        x &= (dim - 1);
        y &= (dim - 1);
    } else {
        if (x < 0 || y < 0 || x >= dim || y >= dim) return 0u;
    }

    int tiles_per_row = dim >> 3;
    uint32_t map_addr = bg->scr_base + (uint32_t)((y >> 3) * tiles_per_row + (x >> 3));
    if (map_addr >= DS2D_VRAM_BG_SIZE) return 0u;
    uint8_t tile_idx = eng->vram_bg[map_addr];

    uint32_t char_addr = bg->char_base + (uint32_t)tile_idx * 64u + (uint32_t)((y & 7) * 8 + (x & 7));
    if (char_addr >= DS2D_VRAM_BG_SIZE) return 0u;
    uint8_t cidx = eng->vram_bg[char_addr];
    if (cidx == 0) return 0u;
    return ds2d_rgb555_to_rgba8888(eng->bg_pltt[cidx], 255u);
}

static uint32_t sample_bg_dcbmp(const Ds2dEngine *eng, const Ds2dBgLayer *bg, int sx, int sy) {
    int x = (sx + bg->scroll_x) & 255;
    int y = (sy + bg->scroll_y) & 255;
    if (y >= DS_SCREEN_HEIGHT) return 0u;
    uint32_t addr = bg->scr_base + (uint32_t)((y * DS_SCREEN_WIDTH + x) * 2);
    if (addr + 2u > DS2D_VRAM_BG_SIZE) return 0u;
    uint16_t px = read_u16_le(eng->vram_bg + addr);
    if ((px & 0x8000u) == 0u) return 0u; /* Bit 15 = opaque flag on DS DCBMP */
    return ds2d_rgb555_to_rgba8888(px, 255u);
}

static void obj_dimensions(uint16_t attr0, uint16_t attr1, int *out_w, int *out_h) {
    static const uint8_t kSizes[3][4][2] = {
        /* Square */     {{8, 8},  {16, 16}, {32, 32}, {64, 64}},
        /* Horizontal */ {{16, 8}, {32, 8},  {32, 16}, {64, 32}},
        /* Vertical */   {{8, 16}, {8, 32},  {16, 32}, {32, 64}},
    };
    int shape = (attr0 >> 14) & 3;
    int size = (attr1 >> 14) & 3;
    if (shape > 2) {
        *out_w = 0;
        *out_h = 0;
        return;
    }
    *out_w = kSizes[shape][size][0];
    *out_h = kSizes[shape][size][1];
}

static void rasterize_oam_layer(const Ds2dEngine *eng, uint32_t *obj_rgba, uint8_t *obj_prio) {
    memset(obj_rgba, 0, sizeof(uint32_t) * DS_SCREEN_WIDTH * DS_SCREEN_HEIGHT);
    memset(obj_prio, 4, sizeof(uint8_t) * DS_SCREEN_WIDTH * DS_SCREEN_HEIGHT);

    if ((eng->visible_planes & GX_PLANEMASK_OBJ) == 0) return;

    for (int i = 0; i < DS_OAM_COUNT; ++i) {
        const GXOamAttr *o = &eng->oam[i];
        int obj_mode = (o->attr0 >> 8) & 3;
        if (obj_mode == 2) continue; /* OBJ disabled */

        int w = 0, h = 0;
        obj_dimensions(o->attr0, o->attr1, &w, &h);
        if (w == 0 || h == 0) continue;

        int oy = (int)(o->attr0 & 0xFFu);
        if (oy >= 192) oy -= 256;
        int ox = (int)(o->attr1 & 0x1FFu);
        if (ox >= 256) ox -= 512;

        bool is_8bpp = (o->attr0 & (1u << 13)) != 0;
        bool hflip = (obj_mode == 0) && ((o->attr1 & (1u << 12)) != 0);
        bool vflip = (obj_mode == 0) && ((o->attr1 & (1u << 13)) != 0);
        uint32_t tile_base = o->attr2 & 0x03FFu;
        uint8_t prio = (uint8_t)((o->attr2 >> 10) & 3u);
        uint32_t pal_bank = (o->attr2 >> 12) & 0x0Fu;
        int tiles_w = w >> 3;

        for (int py = 0; py < h; ++py) {
            int sy = oy + py;
            if (sy < 0 || sy >= DS_SCREEN_HEIGHT) continue;
            int ty = vflip ? (h - 1 - py) : py;
            for (int px = 0; px < w; ++px) {
                int sx = ox + px;
                if (sx < 0 || sx >= DS_SCREEN_WIDTH) continue;

                int idx_fb = sy * DS_SCREEN_WIDTH + sx;
                if (obj_prio[idx_fb] <= prio) continue; /* Lower OAM index / lower prio wins */

                int tx = hflip ? (w - 1 - px) : px;
                int tile_local = (ty >> 3) * tiles_w + (tx >> 3);

                uint32_t color = 0u;
                if (is_8bpp) {
                    uint32_t addr = (tile_base * 32u) + (uint32_t)tile_local * 64u +
                                    (uint32_t)((ty & 7) * 8 + (tx & 7));
                    if (addr < DS2D_VRAM_OBJ_SIZE) {
                        uint8_t ci = eng->vram_obj[addr];
                        if (ci != 0) color = ds2d_rgb555_to_rgba8888(eng->obj_pltt[ci], 255u);
                    }
                } else {
                    uint32_t addr = (tile_base * 32u) + (uint32_t)tile_local * 32u +
                                    (uint32_t)((ty & 7) * 4 + ((tx & 7) >> 1));
                    if (addr < DS2D_VRAM_OBJ_SIZE) {
                        uint8_t b = eng->vram_obj[addr];
                        uint8_t nib = (tx & 1) ? (b >> 4) : (b & 0x0Fu);
                        if (nib != 0) {
                            color = ds2d_rgb555_to_rgba8888(eng->obj_pltt[(pal_bank * 16u + nib) & 0xFFu], 255u);
                        }
                    }
                }

                if (color != 0u) {
                    obj_rgba[idx_fb] = color;
                    obj_prio[idx_fb] = prio;
                }
            }
        }
    }
}

static uint32_t apply_blend(uint32_t top, int top_plane, uint32_t bot, int bot_plane, const Ds2dEngine *eng) {
    int r1 = (int)(top & 0xFFu);
    int g1 = (int)((top >> 8) & 0xFFu);
    int b1 = (int)((top >> 16) & 0xFFu);

    if (eng->blend_mode == DS2D_BLEND_ALPHA &&
        (eng->blend_plane1 & top_plane) != 0 &&
        (eng->blend_plane2 & bot_plane) != 0) {
        int r2 = (int)(bot & 0xFFu);
        int g2 = (int)((bot >> 8) & 0xFFu);
        int b2 = (int)((bot >> 16) & 0xFFu);
        int r = (r1 * eng->blend_ev1 + r2 * eng->blend_ev2) >> 4;
        int g = (g1 * eng->blend_ev1 + g2 * eng->blend_ev2) >> 4;
        int b = (b1 * eng->blend_ev1 + b2 * eng->blend_ev2) >> 4;
        return (uint32_t)clamp_u8(r) | ((uint32_t)clamp_u8(g) << 8) |
               ((uint32_t)clamp_u8(b) << 16) | 0xFF000000u;
    }

    if ((eng->blend_plane1 & top_plane) != 0) {
        if (eng->blend_mode == DS2D_BLEND_BRIGHT_INC) {
            int r = r1 + (((255 - r1) * eng->blend_evy) >> 4);
            int g = g1 + (((255 - g1) * eng->blend_evy) >> 4);
            int b = b1 + (((255 - b1) * eng->blend_evy) >> 4);
            return (uint32_t)clamp_u8(r) | ((uint32_t)clamp_u8(g) << 8) |
                   ((uint32_t)clamp_u8(b) << 16) | 0xFF000000u;
        }
        if (eng->blend_mode == DS2D_BLEND_BRIGHT_DEC) {
            int r = r1 - ((r1 * eng->blend_evy) >> 4);
            int g = g1 - ((g1 * eng->blend_evy) >> 4);
            int b = b1 - ((b1 * eng->blend_evy) >> 4);
            return (uint32_t)clamp_u8(r) | ((uint32_t)clamp_u8(g) << 8) |
                   ((uint32_t)clamp_u8(b) << 16) | 0xFF000000u;
        }
    }

    return top;
}

static uint32_t apply_master_brightness(uint32_t rgba, int mb) {
    if (mb == 0) return rgba;
    int r = (int)(rgba & 0xFFu);
    int g = (int)((rgba >> 8) & 0xFFu);
    int b = (int)((rgba >> 16) & 0xFFu);
    if (mb > 0) {
        if (mb > 16) mb = 16;
        r += ((255 - r) * mb) >> 4;
        g += ((255 - g) * mb) >> 4;
        b += ((255 - b) * mb) >> 4;
    } else {
        int dec = -mb;
        if (dec > 16) dec = 16;
        r -= (r * dec) >> 4;
        g -= (g * dec) >> 4;
        b -= (b * dec) >> 4;
    }
    return (uint32_t)clamp_u8(r) | ((uint32_t)clamp_u8(g) << 8) |
           ((uint32_t)clamp_u8(b) << 16) | 0xFF000000u;
}

void ds2d_engine_render(Ds2dEngine *eng) {
    if (!eng) return;

    static uint32_t obj_rgba[DS_SCREEN_WIDTH * DS_SCREEN_HEIGHT];
    static uint8_t  obj_prio[DS_SCREEN_WIDTH * DS_SCREEN_HEIGHT];
    rasterize_oam_layer(eng, obj_rgba, obj_prio);

    uint32_t backdrop = ds2d_rgb555_to_rgba8888(eng->bg_pltt[0], 255u);
    bool do_blend = (eng->blend_mode != DS2D_BLEND_NONE);
    int brightness = eng->master_brightness;

    for (int sy = 0; sy < DS_SCREEN_HEIGHT; ++sy) {
        for (int sx = 0; sx < DS_SCREEN_WIDTH; ++sx) {
            int idx = sy * DS_SCREEN_WIDTH + sx;
            uint32_t top_col = backdrop;
            int top_plane = GX_BLEND_PLANEMASK_BD;
            uint32_t bot_col = backdrop;
            int bot_plane = GX_BLEND_PLANEMASK_BD;
            bool have_top = false;
            bool have_bot = false;

            /* Traverse priorities 0 (front) -> 3 (back); OBJ beats BG at equal priority. */
            for (int pr = 0; pr < 4 && !have_bot; ++pr) {
                if (obj_prio[idx] == (uint8_t)pr && obj_rgba[idx] != 0u) {
                    if (!have_top) {
                        top_col = obj_rgba[idx];
                        top_plane = GX_BLEND_PLANEMASK_OBJ;
                        have_top = true;
                        if (!do_blend) break;
                    } else {
                        bot_col = obj_rgba[idx];
                        bot_plane = GX_BLEND_PLANEMASK_OBJ;
                        have_bot = true;
                        break;
                    }
                }

                for (int b = 0; b < 4 && !have_bot; ++b) {
                    if ((eng->visible_planes & (1 << b)) == 0) continue;
                    if (eng->bg[b].priority != pr) continue;

                    uint32_t px = 0u;
                    if (b == 0 && eng->bg0_as_3d && eng->bg0_3d_rgba) {
                        uint32_t c3d = eng->bg0_3d_rgba[idx];
                        if ((c3d >> 24) != 0u) px = c3d;
                    } else if (eng->bg[b].type == GX_BG_TYPE_TEXT) {
                        px = sample_bg_text(eng, &eng->bg[b], sx, sy);
                    } else if (eng->bg[b].type == GX_BG_TYPE_AFFINE) {
                        px = sample_bg_affine(eng, &eng->bg[b], sx, sy);
                    } else if (eng->bg[b].type == GX_BG_TYPE_DCBMP) {
                        px = sample_bg_dcbmp(eng, &eng->bg[b], sx, sy);
                    }

                    if (px != 0u) {
                        if (!have_top) {
                            top_col = px;
                            top_plane = (1 << b);
                            have_top = true;
                            if (!do_blend) { have_bot = true; break; }
                        } else {
                            bot_col = px;
                            bot_plane = (1 << b);
                            have_bot = true;
                        }
                    }
                }
            }

            uint32_t final_px = do_blend ? apply_blend(top_col, top_plane, bot_col, bot_plane, eng) : top_col;
            if (brightness != 0) {
                final_px = apply_master_brightness(final_px, brightness);
            }
            eng->framebuffer[idx] = final_px;
        }
    }
}

/* --- Clean-room Nitro 2D asset parsers (NCLR, NCGR, NSCR, NCER) --- */

static bool find_nitro_section(const uint8_t *buf, size_t size, const char magic[4],
                               const uint8_t **out_sec, uint32_t *out_sec_size) {
    if (!buf || size < 16u) return false;
    uint16_t header_size = read_u16_le(buf + 12);
    uint16_t num_blocks = read_u16_le(buf + 14);
    size_t off = header_size;
    for (uint16_t i = 0; i < num_blocks && off + 8u <= size; ++i) {
        uint32_t sec_size = read_u32_le(buf + off + 4);
        if (sec_size < 8u || (size_t)sec_size > size - off) return false;
        if (memcmp(buf + off, magic, 4) == 0) {
            *out_sec = buf + off;
            *out_sec_size = sec_size;
            return true;
        }
        off += sec_size;
    }
    return false;
}

bool ds_parse_nclr(const uint8_t *buf, size_t size, DsNclrInfo *out) {
    if (!buf || !out || size < 16u) return false;
    if (memcmp(buf, "RLCN", 4) != 0 && memcmp(buf, "NCLR", 4) != 0) return false;
    const uint8_t *sec = NULL;
    uint32_t sec_size = 0;
    if (!find_nitro_section(buf, size, "TTLP", &sec, &sec_size) || sec_size < 24u) return false;
    uint32_t fmt = read_u32_le(sec + 8);
    uint32_t pal_size = read_u32_le(sec + 16);
    uint32_t pal_off = read_u32_le(sec + 20);
    if ((uint64_t)8u + (uint64_t)pal_off + (uint64_t)pal_size > (uint64_t)sec_size) return false;
    out->colors = (const uint16_t *)(sec + 8u + pal_off);
    out->color_count = pal_size / 2u;
    out->is_8bpp = (fmt == 4u);
    return true;
}

bool ds_parse_ncgr(const uint8_t *buf, size_t size, DsNcgrInfo *out) {
    if (!buf || !out || size < 16u) return false;
    if (memcmp(buf, "RGCN", 4) != 0 && memcmp(buf, "NCGR", 4) != 0) return false;
    const uint8_t *sec = NULL;
    uint32_t sec_size = 0;
    if (!find_nitro_section(buf, size, "RAHC", &sec, &sec_size) || sec_size < 32u) return false;
    out->tiles_y = read_u16_le(sec + 8);
    out->tiles_x = read_u16_le(sec + 10);
    uint32_t fmt = read_u32_le(sec + 12);
    uint32_t data_size = read_u32_le(sec + 24);
    uint32_t data_off = read_u32_le(sec + 28);
    if ((uint64_t)8u + (uint64_t)data_off + (uint64_t)data_size > (uint64_t)sec_size) return false;
    out->tiles = sec + 8u + data_off;
    out->data_size = data_size;
    out->is_8bpp = (fmt == 4u);
    return true;
}

bool ds_parse_nscr(const uint8_t *buf, size_t size, DsNscrInfo *out) {
    if (!buf || !out || size < 16u) return false;
    if (memcmp(buf, "RCSN", 4) != 0 && memcmp(buf, "NSCR", 4) != 0) return false;
    const uint8_t *sec = NULL;
    uint32_t sec_size = 0;
    if (!find_nitro_section(buf, size, "NRCS", &sec, &sec_size) || sec_size < 20u) return false;
    out->width_px = read_u16_le(sec + 8);
    out->height_px = read_u16_le(sec + 10);
    uint32_t data_size = read_u32_le(sec + 16);
    if ((uint64_t)20u + (uint64_t)data_size > (uint64_t)sec_size) return false;
    out->entries = (const uint16_t *)(sec + 20u);
    out->entry_count = data_size / 2u;
    return true;
}

bool ds_parse_ncer(const uint8_t *buf, size_t size, DsNcerInfo *out) {
    if (!buf || !out || size < 16u) return false;
    if (memcmp(buf, "RECN", 4) != 0 && memcmp(buf, "NCER", 4) != 0) return false;
    const uint8_t *sec = NULL;
    uint32_t sec_size = 0;
    if (!find_nitro_section(buf, size, "KBEC", &sec, &sec_size) || sec_size < 16u) return false;
    out->cell_count = read_u16_le(sec + 8);
    out->bank_attributes = read_u16_le(sec + 10);
    out->cebk_data = sec + 8u;
    out->cebk_size = sec_size - 8u;
    return true;
}
