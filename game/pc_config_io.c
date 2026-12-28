#include "pc_config_io.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif

static char g_config_ini_path[512] = "nintendogs.ini";
static char g_save_file_path[512] = "saves/nintendogs.sav";
static char g_dsv_file_path[512] = "saves/nintendogs.dsv";

static void ensure_parent_dir(const char *path) {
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

void pc_paths_set_data_dir(const char *dir) {
    if (!dir || dir[0] == '\0') {
        snprintf(g_config_ini_path, sizeof(g_config_ini_path), "nintendogs.ini");
        snprintf(g_save_file_path, sizeof(g_save_file_path), "saves/nintendogs.sav");
        snprintf(g_dsv_file_path, sizeof(g_dsv_file_path), "saves/nintendogs.dsv");
        return;
    }
    size_t len = strlen(dir);
    while (len > 1 && (dir[len - 1] == '/' || dir[len - 1] == '\\')) {
        --len;
    }
    snprintf(g_config_ini_path, sizeof(g_config_ini_path), "%.*s/nintendogs.ini", (int)len, dir);
    snprintf(g_save_file_path, sizeof(g_save_file_path), "%.*s/saves/nintendogs.sav", (int)len, dir);
    snprintf(g_dsv_file_path, sizeof(g_dsv_file_path), "%.*s/saves/nintendogs.dsv", (int)len, dir);
}

const char *pc_paths_config_ini(void) { return g_config_ini_path; }
const char *pc_paths_save_file(void) { return g_save_file_path; }
const char *pc_paths_dsv_file(void) { return g_dsv_file_path; }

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
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0' || *p == '\n' || *p == '\r' || *p == '#' || *p == ';') continue;

        char *eq = strchr(p, '=');
        if (!eq) continue;
        *eq = '\0';
        char *k_end = eq;
        while (k_end > p && (k_end[-1] == ' ' || k_end[-1] == '\t')) *--k_end = '\0';
        const char *k = p;
        const char *v = eq + 1;
        while (*v == ' ' || *v == '\t') v++;
        long iv = strtol(v, NULL, 10);

        if (strcmp(k, "aspect_mode") == 0) {
            if (iv >= 0 && iv <= 3) prefs->enh.aspect_mode = (PcAspectMode)iv;
        } else if (strcmp(k, "target_fps") == 0) {
            prefs->enh.target_fps = pc_options_sanitize_fps((int)iv);
        } else if (strcmp(k, "internal_res_scale") == 0) {
            if (iv >= 1 && iv <= 8) prefs->enh.internal_res_scale = (int)iv;
        } else if (strcmp(k, "hud_keep_4_3_safe_zone") == 0) {
            prefs->enh.hud_keep_4_3_safe_zone = (iv != 0);
        } else if (strcmp(k, "layout") == 0) {
            if (iv >= 0 && iv <= 2) prefs->enh.compositor.layout = (PlatformScreenLayout)iv;
        } else if (strcmp(k, "pip_corner") == 0) {
            if (iv >= 0 && iv <= 3) prefs->enh.compositor.pip_corner = (DsPipCorner)iv;
        } else if (strcmp(k, "filter") == 0) {
            prefs->enh.compositor.filter = (iv == 0) ? DS_FILTER_NEAREST : DS_FILTER_LINEAR;
        } else if (strcmp(k, "upscaler") == 0) {
            if (iv >= 0 && iv < DS_UPSCALE_MODE_COUNT) prefs->enh.compositor.upscaler = (DsUpscalerMode)iv;
        } else if (strcmp(k, "tex_upscaler") == 0) {
            if (iv >= 0 && iv < DS_UPSCALE_MODE_COUNT) prefs->enh.tex_upscaler = (DsUpscalerMode)iv;
        } else if (strcmp(k, "anti_aliasing") == 0) {
            prefs->enh.anti_aliasing = (iv != 0);
        } else if (strcmp(k, "frame_interpolation") == 0) {
            prefs->enh.frame_interpolation = (iv != 0);
        } else if (strcmp(k, "vsync") == 0) {
            prefs->enh.vsync = (iv != 0);
        } else if (strcmp(k, "rolling_save_backups") == 0) {
            if (iv < 0) iv = 0;
            if (iv > 10) iv = 10;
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
    ensure_parent_dir(path);
    FILE *fp = fopen(path, "w");
    if (!fp) return false;

    fprintf(fp, "# Nintendogs Decrypted PC Configuration\n");
    fprintf(fp, "aspect_mode=%d\n", (int)prefs->enh.aspect_mode);
    fprintf(fp, "target_fps=%d\n", prefs->enh.target_fps);
    fprintf(fp, "internal_res_scale=%d\n", prefs->enh.internal_res_scale);
    fprintf(fp, "hud_keep_4_3_safe_zone=%d\n", prefs->enh.hud_keep_4_3_safe_zone ? 1 : 0);
    fprintf(fp, "layout=%d\n", (int)prefs->enh.compositor.layout);
    fprintf(fp, "pip_corner=%d\n", (int)prefs->enh.compositor.pip_corner);
    fprintf(fp, "filter=%d\n", (int)prefs->enh.compositor.filter);
    fprintf(fp, "upscaler=%d\n", (int)prefs->enh.compositor.upscaler);
    fprintf(fp, "tex_upscaler=%d\n", (int)prefs->enh.tex_upscaler);
    fprintf(fp, "anti_aliasing=%d\n", prefs->enh.anti_aliasing ? 1 : 0);
    fprintf(fp, "frame_interpolation=%d\n", prefs->enh.frame_interpolation ? 1 : 0);
    fprintf(fp, "vsync=%d\n", prefs->enh.vsync ? 1 : 0);
    fprintf(fp, "rolling_save_backups=%d\n", prefs->enh.rolling_save_backups);
    fprintf(fp, "rtc_offset_seconds=%lld\n", (long long)prefs->enh.rtc_offset_seconds);
    fprintf(fp, "no_mic_fallback=%d\n", prefs->enh.no_mic_fallback ? 1 : 0);
    fprintf(fp, "bgm_muted=%d\n", prefs->bgm_muted ? 1 : 0);
    fclose(fp);
    return true;
}
