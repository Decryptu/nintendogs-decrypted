#include "nitro/audio.h"

#include <string.h>

static MICAutoParam g_mic_param = {0};
static BOOL g_mic_running = FALSE;

void SND_Init(void) {
}

void SND_FlushCommand(u32 flags) {
    (void)flags;
}

void SND_RecvCommandReply(u32 flags) {
    (void)flags;
}

void MIC_Init(void) {
    memset(&g_mic_param, 0, sizeof(g_mic_param));
    g_mic_running = FALSE;
}

s32 MIC_StartAutoSampling(const MICAutoParam *param) {
    if (!param || !param->buffer || param->size == 0) {
        return -1;
    }
    g_mic_param = *param;
    memset(g_mic_param.buffer, 0, g_mic_param.size);
    g_mic_running = TRUE;
    return 0;
}

s32 MIC_StopAutoSampling(void) {
    g_mic_running = FALSE;
    return 0;
}

void *MIC_GetLastSamplingAddress(void) {
    return g_mic_running ? g_mic_param.buffer : NULL;
}
