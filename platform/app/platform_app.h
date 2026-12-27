#ifndef NINTENDOGS_PLATFORM_APP_H
#define NINTENDOGS_PLATFORM_APP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* DS hardware button bitmask (matches REG_KEYINPUT / PAD_Read bit layout). */
enum PlatformDsKey {
    PLATFORM_KEY_A      = (1u << 0),
    PLATFORM_KEY_B      = (1u << 1),
    PLATFORM_KEY_SELECT = (1u << 2),
    PLATFORM_KEY_START  = (1u << 3),
    PLATFORM_KEY_RIGHT  = (1u << 4),
    PLATFORM_KEY_LEFT   = (1u << 5),
    PLATFORM_KEY_UP     = (1u << 6),
    PLATFORM_KEY_DOWN   = (1u << 7),
    PLATFORM_KEY_R      = (1u << 8),
    PLATFORM_KEY_L      = (1u << 9),
    PLATFORM_KEY_X      = (1u << 10),
    PLATFORM_KEY_Y      = (1u << 11),
};

typedef enum PlatformScreenLayout {
    PLATFORM_LAYOUT_STACKED = 0,       /* Classic DS: Top over Bottom (256x384 base) */
    PLATFORM_LAYOUT_SIDE_BY_SIDE = 1,  /* Side-by-side (512x192 base) */
    PLATFORM_LAYOUT_WIDESCREEN_PIP = 2 /* 16:9 Primary + PiP Secondary */
} PlatformScreenLayout;

typedef struct PlatformInputState {
    uint16_t keys_held;      /* Bitmask of PlatformDsKey */
    bool touch_down;         /* True when mouse/stylus is pressed on touch screen */
    uint16_t touch_x;        /* 0..255 DS touch X */
    uint16_t touch_y;        /* 0..191 DS touch Y */
    bool lid_closed;
    char text_input[16];     /* Printable ASCII characters typed this frame */
    uint8_t text_len;
    bool text_backspace;
    bool text_enter;
} PlatformInputState;

typedef struct PlatformRtcTime {
    uint16_t year;   /* e.g. 2026 (offset from 2000 in DS RTC) */
    uint8_t month;   /* 1..12 */
    uint8_t day;     /* 1..31 */
    uint8_t weekday; /* 0=Sunday..6=Saturday */
    uint8_t hour;    /* 0..23 */
    uint8_t minute;  /* 0..59 */
    uint8_t second;  /* 0..59 */
} PlatformRtcTime;

typedef void (*PlatformAudioCallback)(int16_t *stereo_frames, size_t frame_count, void *userdata);

typedef struct PlatformAppConfig {
    const char *title;
    int width;
    int height;
    PlatformScreenLayout layout;
    bool headless;
} PlatformAppConfig;

typedef struct PlatformApp PlatformApp;

PlatformApp *platform_app_create(const PlatformAppConfig *cfg);
void platform_app_destroy(PlatformApp *app);

/* Pump window/input events. Returns false when quit is requested. */
bool platform_app_poll(PlatformApp *app);

/* Present the current frame (swaps OpenGL buffers if windowed). */
void platform_app_present(PlatformApp *app);

/* Query current input state. */
void platform_app_get_input(const PlatformApp *app, PlatformInputState *out);

/* Query current live window client dimensions (tracks dynamic user resizes). */
void platform_app_get_size(const PlatformApp *app, int *out_w, int *out_h);

/* Synchronize active screen layout so mouse-to-touch coordinate mapping stays accurate. */
void platform_app_set_layout(PlatformApp *app, PlatformScreenLayout layout);

/* Enable or disable OpenGL VSync (swap interval 1 vs 0) for high-FPS pacing. */
void platform_app_set_vsync(PlatformApp *app, bool enabled);

/* Show a user-facing modal notice (Win32 MessageBox when windowed, stderr otherwise). */
void platform_app_show_notice(bool headless, const char *title, const char *body);

/* Inject synthetic input (for tests / no-mic fallback / automation). */
void platform_app_set_input(PlatformApp *app, const PlatformInputState *in);

/* Audio device lifecycle (stereo 16-bit PCM at sample_rate, e.g. 32728 or 44100 Hz). */
bool platform_app_audio_start(PlatformApp *app, uint32_t sample_rate, PlatformAudioCallback cb, void *userdata);
void platform_app_audio_stop(PlatformApp *app);

/* Live PC microphone capture lifecycle (mono 16-bit PCM at sample_rate, e.g. 8000 Hz). */
typedef void (*PlatformMicCallback)(const int16_t *mono_samples, size_t sample_count, void *userdata);
bool platform_app_mic_start(PlatformApp *app, uint32_t sample_rate, PlatformMicCallback cb, void *userdata);
void platform_app_mic_stop(PlatformApp *app);

/* High-resolution monotonic clock and sleep. */
uint64_t platform_time_us(void);
void platform_sleep_ms(uint32_t ms);
/* Hybrid sleep + sub-millisecond spin-wait for jitter-free 60/120/144/240 FPS pacing. */
void platform_sleep_until_us(uint64_t target_us);

/* Host local wall-clock time + configurable offset (seconds) for RTC shim. */
void platform_rtc_get_time(int64_t offset_seconds, PlatformRtcTime *out);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_PLATFORM_APP_H */
