#ifndef NINTENDOGS_PLATFORM_FS_NDS_ROM_H
#define NINTENDOGS_PLATFORM_FS_NDS_ROM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct NdsRomHeader {
    char game_title[13]; /* Null-terminated 12-byte title */
    char game_code[5];   /* Null-terminated 4-byte code (e.g. "ADGE") */
    char maker_code[3];  /* Null-terminated 2-byte maker code */
    uint8_t unit_code;
    uint8_t device_capacity;
    uint8_t rom_version;
    uint32_t arm9_rom_offset;
    uint32_t arm9_entry_addr;
    uint32_t arm9_ram_addr;
    uint32_t arm9_size;
    uint32_t arm7_rom_offset;
    uint32_t arm7_entry_addr;
    uint32_t arm7_ram_addr;
    uint32_t arm7_size;
    uint32_t fnt_offset;
    uint32_t fnt_size;
    uint32_t fat_offset;
    uint32_t fat_size;
    uint32_t arm9_overlay_offset;
    uint32_t arm9_overlay_size;
    uint32_t arm7_overlay_offset;
    uint32_t arm7_overlay_size;
    uint32_t icon_banner_offset;
    uint32_t total_used_rom_size;
    uint32_t header_size;
    uint16_t header_crc16;
} NdsRomHeader;

typedef struct NdsFatEntry {
    uint32_t start;
    uint32_t end;
} NdsFatEntry;

typedef struct NdsOverlayEntry {
    uint32_t overlay_id;
    uint32_t ram_addr;
    uint32_t ram_size;
    uint32_t bss_size;
    uint32_t static_init_start;
    uint32_t static_init_end;
    uint32_t file_id;
    uint32_t reserved;
} NdsOverlayEntry;

typedef struct NdsFileInfo {
    uint32_t file_id;
    uint32_t rom_offset;
    uint32_t size;
} NdsFileInfo;

typedef struct NdsDirEntry {
    char name[128];
    bool is_directory;
    uint32_t id; /* file_id for files, dir_id (0xF000..0xFFFF) for directories */
} NdsDirEntry;

typedef struct NdsRom NdsRom;

/* Standard DS BIOS CRC16 (CRC-16/MODBUS: poly 0xA001, init 0xFFFF). */
uint16_t nds_crc16(const uint8_t *data, size_t len);

/* Open a .nds ROM from disk (keeps file handle open for on-demand reads). */
NdsRom *nds_rom_open_file(const char *path);

/* Open a .nds ROM from an in-memory buffer (copies or borrows; if copy=false, caller must keep buf alive). */
NdsRom *nds_rom_open_memory(const uint8_t *data, size_t size, bool copy);

/* Close and free a NdsRom handle. */
void nds_rom_close(NdsRom *rom);

/* Access parsed header and table counts. */
const NdsRomHeader *nds_rom_header(const NdsRom *rom);
bool nds_rom_verify_header_crc(const NdsRom *rom);
uint32_t nds_rom_file_count(const NdsRom *rom);
uint32_t nds_rom_arm9_overlay_count(const NdsRom *rom);
bool nds_rom_get_arm9_overlay(const NdsRom *rom, uint32_t index, NdsOverlayEntry *out);

/* Lookup file by ID or NitroFS path (case-insensitive, leading '/' optional). */
bool nds_rom_get_file_by_id(const NdsRom *rom, uint32_t file_id, NdsFileInfo *out);
bool nds_rom_find_file(const NdsRom *rom, const char *path, NdsFileInfo *out);

/* Lookup directory ID by path ("/" or "" returns root 0xF000). Returns 0 on failure. */
uint16_t nds_rom_find_dir(const NdsRom *rom, const char *path);

/* List entries in a directory (dir_id >= 0xF000). Returns total entries found; writes up to max_entries. */
size_t nds_rom_list_dir(const NdsRom *rom, uint16_t dir_id, NdsDirEntry *out_entries, size_t max_entries);

/* Read bytes from a NitroFS file (returns bytes read, or 0 on error/EOF). */
size_t nds_rom_read_file_range(const NdsRom *rom, uint32_t file_id, uint32_t offset, void *dst, size_t len);
size_t nds_rom_read_file(const NdsRom *rom, uint32_t file_id, void *dst, size_t dst_capacity);

/* Read raw bytes directly from the ROM container. */
size_t nds_rom_read_raw(const NdsRom *rom, uint32_t rom_offset, void *dst, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_FS_NDS_ROM_H */
