#include "nds_rom.h"
#include "nitro.h"
#include "platform_app.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        if (!(cond)) {                                                                   \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond);             \
            return 1;                                                                    \
        }                                                                                \
    } while (0)

static int g_vblank_count = 0;

static void test_vblank_handler(void) {
    g_vblank_count++;
    OS_SetIrqCheckFlag(OS_IE_V_BLANK);
}

static int test_os(void) {
    OS_Init();
    OS_InitTick();
    OS_InitThread();

    void *lo = OS_GetMainArenaLo();
    void *hi = OS_GetMainArenaHi();
    CHECK(lo != NULL && hi != NULL && (uintptr_t)hi > (uintptr_t)lo);

    OS_SetIrqFunction(OS_IE_V_BLANK, test_vblank_handler);
    OS_EnableIrqMask(OS_IE_V_BLANK);
    OS_EnableIrq();

    g_vblank_count = 0;
    OS_WaitVBlankIntr();
    OS_WaitVBlankIntr();
    CHECK(g_vblank_count == 2);

    OSMutex mtx;
    OS_InitMutex(&mtx);
    OS_LockMutex(&mtx);
    CHECK(mtx.lock_count == 1);
    OS_UnlockMutex(&mtx);
    CHECK(mtx.lock_count == 0);

    void *blk = OS_AllocFromHeap(OS_ARENA_MAIN, 0, 256);
    CHECK(blk != NULL);
    OS_FreeToHeap(OS_ARENA_MAIN, 0, blk);

    OSThread th;
    OS_CreateThread(&th, NULL, NULL, NULL, 0, 10);
    CHECK(OS_GetThreadPriority(&th) == 10);
    CHECK(OS_SetThreadPriority(&th, 20));
    CHECK(OS_GetThreadPriority(&th) == 20);

    CHECK(OS_TicksToMilliSeconds(OS_MilliSecondsToTicks(1000)) >= 999);
    return 0;
}

static int test_mi(void) {
    u32 buf[16];
    MI_CpuFill32(buf, 0x12345678u, sizeof(buf));
    CHECK(buf[0] == 0x12345678u && buf[15] == 0x12345678u);

    u32 dst[16];
    MI_DmaCopy32(3, buf, dst, sizeof(buf));
    CHECK(memcmp(buf, dst, sizeof(buf)) == 0);
    CHECK(!MI_IsDmaBusy(3));

    MI_CpuClear32(dst, sizeof(dst));
    CHECK(dst[0] == 0 && dst[15] == 0);

    uint8_t rle_src[] = {0x30, 0x05, 0x00, 0x00, 0x82, 'Z'};
    uint8_t out[8] = {0};
    CHECK(MI_GetUncompressedSize(rle_src) == 5);
    MI_UncompressRL8(rle_src, out);
    CHECK(memcmp(out, "ZZZZZ", 5) == 0);
    return 0;
}

static int test_fx_math(void) {
    FX_Init();
    CHECK(FX_Mul(FX32_CONST(2.5), FX32_CONST(4.0)) == FX32_CONST(10.0));
    CHECK(FX_Div(FX32_CONST(9.0), FX32_CONST(3.0)) == FX32_CONST(3.0));
    CHECK(FX_Sqrt(FX32_CONST(16.0)) == FX32_CONST(4.0));

    CHECK(FX_SinIdx(0) == 0);
    CHECK(FX_CosIdx(0) == FX16_ONE);
    CHECK(FX_SinIdx(0x4000) == FX16_ONE);

    VecFx32 v = {FX32_CONST(3.0), FX32_CONST(4.0), 0};
    CHECK(VEC_Mag(&v) == FX32_CONST(5.0));

    VecFx32 vn;
    VEC_Normalize(&v, &vn);
    CHECK(abs(vn.x - FX32_CONST(0.6)) <= 2);
    CHECK(abs(vn.y - FX32_CONST(0.8)) <= 2);

    MtxFx43 m;
    MTX_Identity43(&m);
    MTX_TransApply43(&m, &m, FX32_CONST(1.0), FX32_CONST(2.0), FX32_CONST(3.0));
    VecFx32 p = {FX32_ONE, FX32_ONE, FX32_ONE};
    VecFx32 q;
    MTX_MultVec43(&p, &m, &q);
    CHECK(q.x == FX32_CONST(2.0) && q.y == FX32_CONST(3.0) && q.z == FX32_CONST(4.0));

    CHECK(MATH_CountLeadingZeros(0) == 32);
    CHECK(MATH_CountLeadingZeros(1u << 31) == 0);
    CHECK(MATH_CountLeadingZeros(1u) == 31);
    return 0;
}

static int test_card_and_rtc(void) {
    const char *tmp_save = "test_card_tmp.sav";
    remove(tmp_save);

    CARD_Init();
    CARD_HostSetSavePath(tmp_save);
    CHECK(CARD_IdentifyBackup(CARD_BACKUP_TYPE_FLASH_2MBITS));
    CHECK(CARD_GetBackupTotalSize() == 256u * 1024u);

    const char *msg = "NINTENDOGS_SAVE_V1";
    CARD_LockBackup(1);
    CHECK(CARD_WriteAndVerifyBackup(0x100, msg, 18));
    CARD_UnlockBackup(1);

    /* Force reload from disk by re-setting path */
    CARD_HostSetSavePath(tmp_save);
    char readback[32] = {0};
    CHECK(CARD_ReadBackup(0x100, readback, 18));
    CHECK(memcmp(readback, msg, 18) == 0);
    CHECK(CARD_GetResultCode() == CARD_RESULT_SUCCESS);
    remove(tmp_save);

    RTC_Init();
    RTC_HostSetTimeOffsetSeconds(0);
    RTCDate d0;
    RTCTime t0;
    CHECK(RTC_GetDateTime(&d0, &t0) == RTC_RESULT_SUCCESS);
    CHECK(d0.month >= 1 && d0.month <= 12 && d0.day >= 1 && d0.day <= 31);

    RTC_HostSetTimeOffsetSeconds(3600);
    CHECK(RTC_HostGetTimeOffsetSeconds() == 3600);
    RTCDate d1;
    RTCTime t1;
    CHECK(RTC_GetDateTime(&d1, &t1) == RTC_RESULT_SUCCESS);
    CHECK(((t1.hour + 24 - t0.hour) % 24) <= 2); /* 1 hour ahead (or 2 across minute rollover) */
    RTC_HostSetTimeOffsetSeconds(0);
    return 0;
}

static int test_platform_headless(void) {
    PlatformAppConfig cfg = {0};
    cfg.title = "Headless Test";
    cfg.width = 640;
    cfg.height = 480;
    cfg.headless = true;

    PlatformApp *app = platform_app_create(&cfg);
    CHECK(app != NULL);
    CHECK(platform_app_poll(app));

    PlatformInputState in = {0};
    in.keys_held = PLATFORM_KEY_A | PLATFORM_KEY_START;
    in.touch_down = true;
    in.touch_x = 128;
    in.touch_y = 96;
    platform_app_set_input(app, &in);

    PlatformInputState out = {0};
    platform_app_get_input(app, &out);
    CHECK(out.keys_held == (PLATFORM_KEY_A | PLATFORM_KEY_START));
    CHECK(out.touch_down && out.touch_x == 128 && out.touch_y == 96);

    platform_app_destroy(app);
    return 0;
}

int main(void) {
    if (test_os() != 0) return 1;
    if (test_mi() != 0) return 1;
    if (test_fx_math() != 0) return 1;
    if (test_card_and_rtc() != 0) return 1;
    if (test_platform_headless() != 0) return 1;
    printf("All M1.3/M1.4 Nitro SDK & Platform tests passed!\n");
    return 0;
}
