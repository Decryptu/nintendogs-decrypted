#ifndef NINTENDOGS_NITRO_AUDIO_H
#define NINTENDOGS_NITRO_AUDIO_H

#include "nitro/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Low-level SND / MIC shims (expanded in M3.3 with full SDAT mixer & PC mic capture) */
void SND_Init(void);
void SND_FlushCommand(u32 flags);
void SND_RecvCommandReply(u32 flags);

typedef enum MICSamplingType {
    MIC_SAMPLING_TYPE_8BIT = 0,
    MIC_SAMPLING_TYPE_12BIT = 1,
    MIC_SAMPLING_TYPE_SIGNED_8BIT = 2,
    MIC_SAMPLING_TYPE_SIGNED_12BIT = 3
} MICSamplingType;

typedef struct MICAutoParam {
    MICSamplingType type;
    void *buffer;
    u32 size;
    u32 rate;
    BOOL loop_enable;
    void (*full_callback)(s32 result, void *arg);
    void *full_arg;
} MICAutoParam;

void MIC_Init(void);
s32 MIC_StartAutoSampling(const MICAutoParam *param);
s32 MIC_StopAutoSampling(void);
void *MIC_GetLastSamplingAddress(void);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_NITRO_AUDIO_H */
