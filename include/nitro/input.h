#ifndef NINTENDOGS_NITRO_INPUT_H
#define NINTENDOGS_NITRO_INPUT_H

#include "nitro/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* PAD (Buttons) */
u16 PAD_Read(void);
BOOL PAD_DetectFold(void);

/* TP (Touch Panel) */
typedef struct TPData {
    u16 x;
    u16 y;
    u16 touch;    /* 0 = released, 1 = touched */
    u16 validity; /* 0 = valid */
} TPData;

void TP_Init(void);
void TP_GetCalibratedPoint(TPData *disp, const TPData *raw);
u32 TP_RequestRawSampling(TPData *result);
u32 TP_RequestCalibratedSampling(TPData *result);

/* PM (Power Management) */
void PM_Init(void);
void PM_GoSleepMode(u32 trigger, u32 logic, u32 keyPattern);

/* WM (Wireless Manager — stubbed on PC; Archipelago replaces Bark Mode) */
s32 WM_Init(void *wmSysBuf, u16 dmaNo);
s32 WM_Finish(void);

/* Host input binding */
struct PlatformApp;
void NITRO_HostBindPlatformApp(struct PlatformApp *app);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_NITRO_INPUT_H */
