#include "pc_config_io.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void pc_prefs_default(PcRuntimePrefs *prefs) {
    if (!prefs) return;
    pc_options_default(&prefs->enh);
    prefs->bgm_muted = false;
}

bool pc_prefs_load_ini(const char *path, PcRuntimePrefs *prefs) {
    if (!path || !prefs) return false;
    FILE *fp = fopen(path, "r");
    if (!fp) return false;

    char line[256];
    while (fgets(line, sizeof(line), fp)) {
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *k = line;
        const char *v = eq + 1;
        long iv = strtol(v, NULL, 10);

        if (strcmp(k, "aspect_mode") == 0) {
            if (iv >= 0 && iv <= 3) prefs->enh.aspect_mode = (PcAspectMode)iv;
        } else if (strcmp(k, "target_fps") == 0) {
            prefs->enh.target_fps = (iv <= 30) ? 30 : 60;
        } else if (strcmp(k, "layout") == 0) {
            if (iv >= 0 && iv <= 2) prefs->enh.compositor.layout = (PlatformScreenLayout)iv;
        } else if (strcmp(k, "pip_corner") == 0) {
            if (iv >= 0 && iv <= 3) prefs->enh.compositor.pip_corner = (DsPipCorner)iv;
        } else if (strcmp(k, "filter") == 0) {
            prefs->enh.compositor.filter = (iv == 0) ? DS_FILTER_NEAREST : DS_FILTER_LINEAR;
        } else if (strcmp(k, "rolling_save_backups") == 0) {
            prefs->enh.rolling_save_backups = (int)iv;
        } else if (strcmp(k, "rtc_offset_seconds") == 0) {
            prefs->enh.rtc_offset_seconds = (int64_t)strtoll(v, NULL, 10);
        } else if (strcmp(k, "no_mic_fallback") == 0) {
            prefs->enh.no_mic_fallback = (iv != 0);
        } else if (strcmp(k, "bgm_muted") == 0) {
            prefs->bgm_muted = (iv != 0);
        }
    }
    fclose(fp);
    return true;
}

bool pc_prefs_save_ini(const char *path, const PcRuntimePrefs *prefs) {
    if (!path || !prefs) return false;
    FILE *fp = fopen(path, "w");
    if (!fp) return false;

    fprintf(fp, "# Nintendogs Decrypted PC Configuration\n");
    fprintf(fp, "aspect_mode=%d\n", (int)prefs->enh.aspect_mode);
    fprintf(fp, "target_fps=%d\n", prefs->enh.target_fps);
    fprintf(fp, "layout=%d\n", (int)prefs->enh.compositor.layout);
    fprintf(fp, "pip_corner=%d\n", (int)prefs->enh.compositor.pip_corner);
    fprintf(fp, "filter=%d\n", (int)prefs->enh.compositor.filter);
    fprintf(fp, "rolling_save_backups=%d\n", prefs->enh.rolling_save_backups);
    fprintf(fp, "rtc_offset_seconds=%lld\n", (long long)prefs->enh.rtc_offset_seconds);
    fprintf(fp, "no_mic_fallback=%d\n", prefs->enh.no_mic_fallback ? 1 : 0);
    fprintf(fp, "bgm_muted=%d\n", prefs->bgm_muted ? 1 : 0);
    fclose(fp);
    return true;
}
