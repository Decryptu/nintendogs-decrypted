#include "ds_audio.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL: %s (line %d)\n", #cond, __LINE__);            \
            exit(1);                                                             \
        }                                                                        \
    } while (0)

static void write_u32_le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void test_sdat_and_adpcm(void) {
    uint8_t sdat[128];
    memset(sdat, 0, sizeof(sdat));
    memcpy(sdat, "SDAT", 4);
    write_u32_le(sdat + 8, sizeof(sdat));
    write_u32_le(sdat + 32, 64u); /* FAT offset */
    memcpy(sdat + 64, "FAT ", 4);
    write_u32_le(sdat + 72, 1u);  /* 1 entry */
    write_u32_le(sdat + 76, 96u); /* file 0 offset */
    write_u32_le(sdat + 80, 16u); /* file 0 size */

    DsSdatInfo info;
    CHECK(ds_parse_sdat(sdat, sizeof(sdat), &info));
    CHECK(info.fat_entry_count == 1u);

    DsSdatFatEntry fe;
    CHECK(ds_sdat_get_fat_entry(sdat, sizeof(sdat), &info, 0, &fe));
    CHECK(fe.offset == 96u && fe.size == 16u);

    /* IMA-ADPCM decode: header (predictor=0, step_idx=10) + 2 bytes (4 samples) */
    uint8_t adpcm[6] = {0x00, 0x00, 10, 0, 0x73, 0xF8};
    int16_t pcm[4] = {0};
    size_t n = ds_decode_ima_adpcm(adpcm, sizeof(adpcm), pcm, 4);
    CHECK(n == 4u);
    CHECK(pcm[0] > 0 && pcm[1] > pcm[0]);
}

static void test_mixer_and_mic_fallback(void) {
    DsAudioMixer *m = ds_audio_get_mixer();
    ds_audio_mixer_init(m, 32728);

    int16_t tone[64];
    for (int i = 0; i < 64; ++i) tone[i] = 10000;

    /* Play on channel 0 panned hard left (pan=0), channel 1 panned hard right (pan=127) */
    CHECK(ds_audio_play_pcm16(m, 0, tone, 64, 32728, 127, 0, false, 0) == 0);
    CHECK(ds_audio_play_pcm16(m, 1, tone, 64, 32728, 127, 127, false, 0) == 1);

    int16_t stereo[32 * 2];
    ds_audio_mix(m, stereo, 32);
    CHECK(stereo[0] >= 9500 && stereo[1] >= 9500);

    ds_audio_stop_channel(m, 1);
    ds_audio_mix(m, stereo, 16);
    CHECK(stereo[0] >= 9500 && stereo[1] == 0);

    /* No-Mic Voice Command Fallback */
    DsMicState *mic = ds_mic_get_state();
    ds_mic_init(mic);
    CHECK(mic->no_mic_fallback_enabled);
    CHECK(ds_mic_get_rms_level(mic, 128) < 0.001f);

    ds_mic_trigger_voice_command(mic, DS_VOICE_CMD_SIT);
    CHECK(ds_mic_get_rms_level(mic, 128) > 0.1f);
    CHECK(ds_mic_consume_voice_command(mic) == DS_VOICE_CMD_SIT);
    CHECK(ds_mic_consume_voice_command(mic) == DS_VOICE_CMD_NONE);
    CHECK(strcmp(ds_voice_command_name(DS_VOICE_CMD_ROLL_OVER), "Roll Over") == 0);
}

int main(void) {
    test_sdat_and_adpcm();
    test_mixer_and_mic_fallback();
    printf("test_audio: all checks passed\n");
    return 0;
}
