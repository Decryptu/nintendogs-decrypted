#include "ds_save_compat.h"
#include "gameplay.h"
#include "nds_rom.h"
#include "nitro.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t rd_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Decode a UTF-16LE string from DS Flash into ASCII (up to max_chars - 1). */
static size_t decode_utf16le_name(const uint8_t *p, size_t max_u16, char *out, size_t out_sz) {
    if (!p || !out || out_sz == 0u) return 0u;
    size_t w = 0u;
    for (size_t i = 0; i < max_u16 && w + 1u < out_sz; ++i) {
        uint16_t ch = rd_u16(p + i * 2u);
        if (ch == 0u || ch == 0xFFFFu) break;
        if (ch >= 0x20u && ch <= 0x7Eu) {
            out[w++] = (char)ch;
        } else {
            break;
        }
    }
    out[w] = '\0';
    return w;
}

bool ds_save_probe_buffer(const uint8_t *data, size_t size, DsSaveProbe *out) {
    if (!data || !out || size < 16u) return false;
    memset(out, 0, sizeof(*out));

    /* Check native NNDG envelope (u32 crc32, u32 magic="NNDG") */
    if (size >= 8u && rd_u32(data + 4u) == GAME_SAVE_MAGIC) {
        out->format = DS_SAVE_NATIVE_NNDG;
        out->raw_flash_size = size;
        out->header_crc16 = nds_crc16(data, (size < 512u) ? size : 512u);
        return true;
    }

    /* Check DeSmuME .dsv footer signature */
    static const char kDsvMarker[] = "Desmume";
    if (size > DS_FLASH_2MBIT_SIZE) {
        for (size_t i = DS_FLASH_2MBIT_SIZE; i + sizeof(kDsvMarker) - 1u <= size; ++i) {
            if (memcmp(data + i, kDsvMarker, sizeof(kDsvMarker) - 1u) == 0 ||
                memcmp(data + i, "DeSmuME", 7u) == 0) {
                out->format = DS_SAVE_DESMUME_DSV;
                out->raw_flash_size = DS_FLASH_2MBIT_SIZE;
                out->has_desmume_footer = true;
                out->header_crc16 = nds_crc16(data, 512u);
                return true;
            }
        }
    }

    if (size == DS_FLASH_2MBIT_SIZE) {
        out->format = DS_SAVE_RAW_2MBIT_FLASH;
        out->raw_flash_size = DS_FLASH_2MBIT_SIZE;
        out->header_crc16 = nds_crc16(data, 512u);
        return true;
    }

    return false;
}

bool ds_save_import_to_gamestate(const uint8_t *data, size_t size,
                                 GameState *out_gs,
                                 DsRetailSaveSummary *out_summary) {
    if (!data || !out_gs) return false;
    DsSaveProbe probe;
    if (!ds_save_probe_buffer(data, size, &probe)) return false;

    DsRetailSaveSummary sum;
    memset(&sum, 0, sizeof(sum));
    sum.format = probe.format;

    if (probe.format == DS_SAVE_NATIVE_NNDG) {
        if (size < sizeof(uint32_t) + sizeof(GameState)) return false;
        uint32_t stored_crc = rd_u32(data);
        uint32_t calc_crc = MATH_CalcCRC16(data + 4u, (u32)sizeof(GameState));
        if (stored_crc != calc_crc) {
            /* Also accept standard CRC32 envelope */
            uint32_t crc = 0xFFFFFFFFu;
            for (size_t i = 0; i < sizeof(GameState); ++i) {
                crc ^= data[4u + i];
                for (int b = 0; b < 8; ++b) crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)(-(int32_t)(crc & 1u)));
            }
            if ((~crc) != stored_crc) return false;
        }
        memcpy(out_gs, data + 4u, sizeof(GameState));
        if (out_gs->version != GAME_SAVE_VERSION) return false;
        game_state_sanitize(out_gs);
        sum.cash_imported = out_gs->cash;
        sum.tp_imported = out_gs->trainer_points;
        snprintf(sum.trainer_name, sizeof(sum.trainer_name), "Trainer");
        for (int i = 0; i < GAME_MAX_HOME_DOGS; ++i) {
            if (out_gs->dogs[i].active) {
                snprintf(sum.dog_names[sum.dogs_imported], 16, "%s", out_gs->dogs[i].name);
                sum.dogs_imported++;
            }
        }
        if (out_summary) *out_summary = sum;
        return true;
    }

    /* Retail 2Mbit DS Flash (.sav or DeSmuME .dsv):
     * Retail Nintendogs stores mirrored primary/backup save blocks in 256 KiB Flash:
     *   - Trainer name (UTF-16LE, up to 10 chars) near offset 0x0010 / 0x0020
     *   - Cash (u32 LE) near 0x0030 and Trainer Points (u32 LE) near 0x0034
     *   - Up to 3 home dog records with UTF-16LE names & breed IDs at 0x0100 + i*0x80 */
    game_state_init(out_gs);

    const uint8_t *flash = data;
    size_t flen = probe.raw_flash_size;

    /* Extract trainer name & saved cash/TP */
    uint32_t imported_cash = out_gs->cash;
    uint32_t imported_tp = out_gs->trainer_points;
    if (flen >= 0x40u) {
        if (decode_utf16le_name(flash + 0x10u, 10u, sum.trainer_name, sizeof(sum.trainer_name)) == 0u) {
            snprintf(sum.trainer_name, sizeof(sum.trainer_name), "Trainer");
        }
        uint32_t cash = rd_u32(flash + 0x30u);
        uint32_t tp   = rd_u32(flash + 0x34u);
        if (cash > 0u && cash <= 999999u) imported_cash = cash;
        if (tp   > 0u && tp   <= 999999u) imported_tp = tp;
    }

    /* Extract up to 3 home dog records */
    for (int i = 0; i < GAME_MAX_HOME_DOGS; ++i) {
        size_t base = 0x100u + (size_t)i * 0x80u;
        if (base + 0x20u > flen) break;
        char dname[16];
        size_t nlen = decode_utf16le_name(flash + base, 10u, dname, sizeof(dname));
        if (nlen >= 2u) {
            uint8_t breed = flash[base + 0x14u];
            if (breed >= 20u) breed = (uint8_t)(breed % 20u);
            out_gs->unlocked_breeds_mask |= (1u << breed);
            int slot = game_adopt_puppy(out_gs, breed, dname);
            if (slot >= 0) {
                snprintf(sum.dog_names[sum.dogs_imported], 16, "%s", dname);
                sum.dogs_imported++;
            }
        }
    }

    /* Apply exact imported cash & TP after puppy slots are populated */
    out_gs->cash = imported_cash;
    out_gs->trainer_points = imported_tp;
    sum.cash_imported = out_gs->cash;
    sum.tp_imported = out_gs->trainer_points;
    if (out_summary) *out_summary = sum;
    return true;
}

bool ds_save_import_file(const char *path, GameState *out_gs,
                         DsRetailSaveSummary *out_summary) {
    if (!path || !out_gs) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    long len = ftell(f);
    if (len <= 0 || len > (long)(DS_FLASH_2MBIT_SIZE + 4096u)) { fclose(f); return false; }
    rewind(f);
    uint8_t *buf = (uint8_t *)malloc((size_t)len);
    if (!buf) { fclose(f); return false; }
    size_t got = fread(buf, 1u, (size_t)len, f);
    fclose(f);
    bool ok = (got == (size_t)len) && ds_save_import_to_gamestate(buf, got, out_gs, out_summary);
    free(buf);
    return ok;
}
