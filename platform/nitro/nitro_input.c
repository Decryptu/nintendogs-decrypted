#include "nitro/input.h"
#include "platform_app.h"

#include <string.h>

static PlatformApp *g_bound_app = NULL;

void NITRO_HostBindPlatformApp(struct PlatformApp *app) {
    g_bound_app = app;
}

u16 PAD_Read(void) {
    if (!g_bound_app) {
        return 0;
    }
    PlatformInputState st;
    platform_app_get_input(g_bound_app, &st);
    return st.keys_held;
}

BOOL PAD_DetectFold(void) {
    if (!g_bound_app) {
        return FALSE;
    }
    PlatformInputState st;
    platform_app_get_input(g_bound_app, &st);
    return st.lid_closed ? TRUE : FALSE;
}

void TP_Init(void) {
}

void TP_GetCalibratedPoint(TPData *disp, const TPData *raw) {
    if (disp && raw) {
        *disp = *raw;
    }
}

u32 TP_RequestRawSampling(TPData *result) {
    if (!result) {
        return 1;
    }
    memset(result, 0, sizeof(*result));
    if (g_bound_app) {
        PlatformInputState st;
        platform_app_get_input(g_bound_app, &st);
        result->x = st.touch_x;
        result->y = st.touch_y;
        result->touch = st.touch_down ? 1u : 0u;
        result->validity = 0;
    }
    return 0;
}

u32 TP_RequestCalibratedSampling(TPData *result) {
    return TP_RequestRawSampling(result);
}

void PM_Init(void) {
}

void PM_GoSleepMode(u32 trigger, u32 logic, u32 keyPattern) {
    (void)trigger;
    (void)logic;
    (void)keyPattern;
}

s32 WM_Init(void *wmSysBuf, u16 dmaNo) {
    (void)wmSysBuf;
    (void)dmaNo;
    return 0;
}

s32 WM_Finish(void) {
    return 0;
}
