#include "nitro/card.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif

static char g_save_path[512] = "saves/nintendogs.sav";
static bool g_memory_only = false;
static int g_rolling_backups = 3;
static CARDBackupType g_backup_type = CARD_BACKUP_TYPE_FLASH_2MBITS;
static u32 g_backup_size = 256u * 1024u; /* Nintendogs uses 2 Mbit (256 KiB) Flash */
static CARDResult g_last_result = CARD_RESULT_SUCCESS;
static uint8_t *g_save_mem = NULL;

static u32 backup_type_to_size(CARDBackupType type) {
    switch (type) {
        case CARD_BACKUP_TYPE_EEPROM_4KBITS:   return 512u;
        case CARD_BACKUP_TYPE_EEPROM_64KBITS:  return 8u * 1024u;
        case CARD_BACKUP_TYPE_EEPROM_512KBITS: return 64u * 1024u;
        case CARD_BACKUP_TYPE_FLASH_2MBITS:    return 256u * 1024u;
        case CARD_BACKUP_TYPE_FLASH_4MBITS:    return 512u * 1024u;
        default:                               return 0u;
    }
}

static void card_ensure_loaded(void) {
    if (g_save_mem || g_backup_size == 0) {
        return;
    }
    g_save_mem = (uint8_t *)malloc(g_backup_size);
    if (!g_save_mem) {
        return;
    }
    memset(g_save_mem, 0xFF, g_backup_size); /* Erased DS Flash/EEPROM is 0xFF */
    if (!g_memory_only && g_save_path[0] != '\0') {
        FILE *fp = fopen(g_save_path, "rb");
        if (fp) {
            size_t n = fread(g_save_mem, 1, g_backup_size, fp);
            (void)n;
            fclose(fp);
        }
    }
}

static void card_rotate_backups(void) {
    if (g_memory_only || g_save_path[0] == '\0' || g_rolling_backups <= 0) {
        return;
    }
    /* Check if current save file exists before rotating */
    FILE *probe = fopen(g_save_path, "rb");
    if (!probe) return;
    fclose(probe);

    char src_buf[540];
    char dst_buf[540];
    for (int i = g_rolling_backups; i >= 1; --i) {
        if (i == 1) {
            snprintf(src_buf, sizeof(src_buf), "%s", g_save_path);
        } else {
            snprintf(src_buf, sizeof(src_buf), "%s.bak%d", g_save_path, i - 1);
        }
        snprintf(dst_buf, sizeof(dst_buf), "%s.bak%d", g_save_path, i);
        remove(dst_buf);
        rename(src_buf, dst_buf);
    }
}

static void card_ensure_parent_dir(const char *path) {
    char dir[512];
    strncpy(dir, path, sizeof(dir) - 1);
    dir[sizeof(dir) - 1] = '\0';
    for (char *p = dir; *p; ++p) {
        if (*p == '/' || *p == '\\') {
            if (p == dir || (p == dir + 2 && dir[1] == ':')) continue;
            char saved = *p;
            *p = '\0';
#ifdef _WIN32
            _mkdir(dir);
#else
            mkdir(dir, 0755);
#endif
            *p = saved;
        }
    }
}

static BOOL card_flush_to_disk(void) {
    if (!g_save_mem || g_backup_size == 0) {
        return FALSE;
    }
    if (g_memory_only || g_save_path[0] == '\0') {
        return TRUE;
    }
    card_ensure_parent_dir(g_save_path);

    char tmp_path[540];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", g_save_path);
    FILE *fp = fopen(tmp_path, "wb");
    if (!fp) {
        return FALSE;
    }
    size_t written = fwrite(g_save_mem, 1, g_backup_size, fp);
    int flush_ok = (fflush(fp) == 0);
    fclose(fp);
    if (written != g_backup_size || !flush_ok) {
        remove(tmp_path);
        return FALSE;
    }

    card_rotate_backups();
    remove(g_save_path);
    if (rename(tmp_path, g_save_path) != 0) {
        remove(tmp_path);
        return FALSE;
    }
    return TRUE;
}

void CARD_HostSetSavePath(const char *path) {
    free(g_save_mem);
    g_save_mem = NULL;
    if (!path || path[0] == '\0') {
        g_memory_only = true;
        g_save_path[0] = '\0';
        return;
    }
    g_memory_only = false;
    strncpy(g_save_path, path, sizeof(g_save_path) - 1);
    g_save_path[sizeof(g_save_path) - 1] = '\0';
}

void CARD_HostSetRollingBackups(int count) {
    g_rolling_backups = (count < 0) ? 0 : (count > 10 ? 10 : count);
}

void CARD_Init(void) {
    g_last_result = CARD_RESULT_SUCCESS;
}

BOOL CARD_IdentifyBackup(CARDBackupType type) {
    u32 sz = backup_type_to_size(type);
    if (sz == 0) {
        g_last_result = CARD_RESULT_UNSUPPORTED;
        return FALSE;
    }
    if (sz != g_backup_size) {
        free(g_save_mem);
        g_save_mem = NULL;
        g_backup_size = sz;
    }
    g_backup_type = type;
    g_last_result = CARD_RESULT_SUCCESS;
    return TRUE;
}

u32 CARD_GetBackupTotalSize(void) {
    return g_backup_size;
}

void CARD_LockBackup(u16 lock_id) {
    (void)lock_id;
}

void CARD_UnlockBackup(u16 lock_id) {
    (void)lock_id;
}

BOOL CARD_ReadBackup(u32 src, void *dst, u32 len) {
    if (!dst || (u64)src + len > g_backup_size) {
        g_last_result = CARD_RESULT_FAILURE;
        return FALSE;
    }
    card_ensure_loaded();
    if (!g_save_mem) {
        g_last_result = CARD_RESULT_FAILURE;
        return FALSE;
    }
    memcpy(dst, g_save_mem + src, len);
    g_last_result = CARD_RESULT_SUCCESS;
    return TRUE;
}

BOOL CARD_WriteBackup(u32 dst, const void *src, u32 len) {
    if (!src || (u64)dst + len > g_backup_size) {
        g_last_result = CARD_RESULT_FAILURE;
        return FALSE;
    }
    card_ensure_loaded();
    if (!g_save_mem) {
        g_last_result = CARD_RESULT_FAILURE;
        return FALSE;
    }
    memcpy(g_save_mem + dst, src, len);
    if (!card_flush_to_disk()) {
        g_last_result = CARD_RESULT_FAILURE;
        return FALSE;
    }
    g_last_result = CARD_RESULT_SUCCESS;
    return TRUE;
}

BOOL CARD_WriteAndVerifyBackup(u32 dst, const void *src, u32 len) {
    return CARD_WriteBackup(dst, src, len);
}

CARDResult CARD_GetResultCode(void) {
    return g_last_result;
}
