#include "ds_save_compat.h"
#include "gameplay.h"
#include "nds_rom.h"

#include <string.h>

static uint32_t rd_u32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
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
