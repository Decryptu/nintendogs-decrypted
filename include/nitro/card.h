#ifndef NINTENDOGS_NITRO_CARD_H
#define NINTENDOGS_NITRO_CARD_H

#include "nitro/types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum CARDResult {
    CARD_RESULT_SUCCESS = 0,
    CARD_RESULT_BUSY = 1,
    CARD_RESULT_TIMEOUT = 2,
    CARD_RESULT_CANCELED = 3,
    CARD_RESULT_FAILURE = 4,
    CARD_RESULT_UNSUPPORTED = 5
} CARDResult;

typedef enum CARDBackupType {
    CARD_BACKUP_TYPE_NOT_USE = 0,
    CARD_BACKUP_TYPE_EEPROM_4KBITS = 1,
    CARD_BACKUP_TYPE_EEPROM_64KBITS = 2,
    CARD_BACKUP_TYPE_EEPROM_512KBITS = 3,
    CARD_BACKUP_TYPE_FLASH_2MBITS = 4,
    CARD_BACKUP_TYPE_FLASH_4MBITS = 5
} CARDBackupType;

/* Host-side configuration: set save file path (default: "saves/nintendogs.sav"). */
void CARD_HostSetSavePath(const char *path);
void CARD_HostSetRollingBackups(int count);

/* NitroSDK CARD Backup API */
void CARD_Init(void);
BOOL CARD_IdentifyBackup(CARDBackupType type);
u32 CARD_GetBackupTotalSize(void);
void CARD_LockBackup(u16 lock_id);
void CARD_UnlockBackup(u16 lock_id);
BOOL CARD_ReadBackup(u32 src, void *dst, u32 len);
BOOL CARD_WriteBackup(u32 dst, const void *src, u32 len);
BOOL CARD_WriteAndVerifyBackup(u32 dst, const void *src, u32 len);
CARDResult CARD_GetResultCode(void);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_NITRO_CARD_H */
