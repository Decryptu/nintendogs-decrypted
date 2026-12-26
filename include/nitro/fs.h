#ifndef NINTENDOGS_NITRO_FS_H
#define NINTENDOGS_NITRO_FS_H

#include "nitro/types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FS_DMA_NOT_USE ((u32)~0u)

typedef enum FSSeekFileMode {
    FS_SEEK_SET = 0,
    FS_SEEK_CUR = 1,
    FS_SEEK_END = 2
} FSSeekFileMode;

typedef enum MIProcessor {
    MI_PROCESSOR_ARM9 = 0,
    MI_PROCESSOR_ARM7 = 1
} MIProcessor;

typedef struct FSFileID {
    void *arc;
    u32 file_id;
} FSFileID;

typedef struct FSFile {
    BOOL is_open;
    u32 file_id;
    u32 rom_offset;
    u32 size;
    u32 pos;
} FSFile;

/* Host-side hook: mount a parsed NdsRom handle before calling FS_OpenFile*. */
struct NdsRom;
void FS_HostMountRom(struct NdsRom *rom);
struct NdsRom *FS_HostGetMountedRom(void);

/* NitroSDK FS API */
void FS_Init(u32 default_dma_no);
u32 FS_SetDefaultDMA(u32 dma_no);
void FS_InitFile(FSFile *p_file);
BOOL FS_ConvertPathToFileID(FSFileID *p_file_id, const char *path);
BOOL FS_OpenFile(FSFile *p_file, const char *path);
BOOL FS_OpenFileFast(FSFile *p_file, FSFileID file_id);
BOOL FS_CloseFile(FSFile *p_file);
s32 FS_ReadFile(FSFile *p_file, void *dst, s32 len);
BOOL FS_SeekFile(FSFile *p_file, s32 offset, FSSeekFileMode origin);
u32 FS_GetLength(const FSFile *p_file);
u32 FS_GetPosition(const FSFile *p_file);

/* Overlays (compiled statically on PC; hooks track active overlay ID) */
BOOL FS_LoadOverlay(MIProcessor target, u32 id);
BOOL FS_UnloadOverlay(MIProcessor target, u32 id);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_NITRO_FS_H */
