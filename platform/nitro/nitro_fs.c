#include "nitro/fs.h"
#include "nds_rom.h"

#include <string.h>

static NdsRom *g_mounted_rom = NULL;
static u32 g_default_dma = FS_DMA_NOT_USE;
static u32 g_active_overlay = (u32)-1;

void FS_HostMountRom(struct NdsRom *rom) {
    g_mounted_rom = rom;
}

struct NdsRom *FS_HostGetMountedRom(void) {
    return g_mounted_rom;
}

void FS_Init(u32 default_dma_no) {
    g_default_dma = default_dma_no;
}

u32 FS_SetDefaultDMA(u32 dma_no) {
    u32 prev = g_default_dma;
    g_default_dma = dma_no;
    return prev;
}

void FS_InitFile(FSFile *p_file) {
    if (p_file) {
        memset(p_file, 0, sizeof(*p_file));
    }
}

BOOL FS_ConvertPathToFileID(FSFileID *p_file_id, const char *path) {
    if (!g_mounted_rom || !p_file_id || !path) {
        return FALSE;
    }
    NdsFileInfo info;
    if (!nds_rom_find_file(g_mounted_rom, path, &info)) {
        return FALSE;
    }
    p_file_id->arc = g_mounted_rom;
    p_file_id->file_id = info.file_id;
    return TRUE;
}

BOOL FS_OpenFileFast(FSFile *p_file, FSFileID file_id) {
    if (!g_mounted_rom || !p_file) {
        return FALSE;
    }
    NdsFileInfo info;
    if (!nds_rom_get_file_by_id(g_mounted_rom, file_id.file_id, &info)) {
        return FALSE;
    }
    p_file->is_open = TRUE;
    p_file->file_id = info.file_id;
    p_file->rom_offset = info.rom_offset;
    p_file->size = info.size;
    p_file->pos = 0;
    return TRUE;
}

BOOL FS_OpenFile(FSFile *p_file, const char *path) {
    FSFileID id;
    if (!FS_ConvertPathToFileID(&id, path)) {
        return FALSE;
    }
    return FS_OpenFileFast(p_file, id);
}

BOOL FS_CloseFile(FSFile *p_file) {
    if (!p_file || !p_file->is_open) {
        return FALSE;
    }
    p_file->is_open = FALSE;
    return TRUE;
}

s32 FS_ReadFile(FSFile *p_file, void *dst, s32 len) {
    if (!g_mounted_rom || !p_file || !p_file->is_open || !dst || len < 0) {
        return -1;
    }
    if (len == 0) {
        return 0;
    }
    size_t n = nds_rom_read_file_range(g_mounted_rom, p_file->file_id, p_file->pos, dst, (size_t)len);
    p_file->pos += (u32)n;
    return (s32)n;
}

BOOL FS_SeekFile(FSFile *p_file, s32 offset, FSSeekFileMode origin) {
    if (!p_file || !p_file->is_open) {
        return FALSE;
    }
    s64 target = 0;
    switch (origin) {
        case FS_SEEK_SET: target = (s64)offset; break;
        case FS_SEEK_CUR: target = (s64)p_file->pos + (s64)offset; break;
        case FS_SEEK_END: target = (s64)p_file->size + (s64)offset; break;
        default: return FALSE;
    }
    if (target < 0 || target > (s64)p_file->size) {
        return FALSE;
    }
    p_file->pos = (u32)target;
    return TRUE;
}

u32 FS_GetLength(const FSFile *p_file) {
    return (p_file && p_file->is_open) ? p_file->size : 0;
}

u32 FS_GetPosition(const FSFile *p_file) {
    return (p_file && p_file->is_open) ? p_file->pos : 0;
}

BOOL FS_LoadOverlay(MIProcessor target, u32 id) {
    (void)target;
    g_active_overlay = id;
    return TRUE;
}

BOOL FS_UnloadOverlay(MIProcessor target, u32 id) {
    (void)target;
    if (g_active_overlay == id) {
        g_active_overlay = (u32)-1;
    }
    return TRUE;
}
