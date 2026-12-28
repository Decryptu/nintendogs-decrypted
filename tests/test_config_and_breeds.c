#include "breed_catalog.h"
#include "pc_config_io.h"
#include "scene_runtime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define TEST_RMDIR _rmdir
#else
#include <unistd.h>
#define TEST_RMDIR rmdir
#endif

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL: %s (line %d)\n", #cond, __LINE__);            \
            exit(1);                                                             \
        }                                                                        \
    } while (0)

int main(void) {
    /* 1. Verify all 20 breed descriptors */
    for (uint8_t i = 0; i < NINTENDOGS_TOTAL_BREEDS; ++i) {
        const BreedCatalogEntry *e = breed_catalog_get(i);
        CHECK(e != NULL && e->breed_id == i);
        CHECK(e->name != NULL && e->name[0] != '\0');
        CHECK(strncmp(e->dog_arc_path, "/DogArc/", 8) == 0);
    }
    CHECK(strcmp(breed_catalog_name(0), "Miniature Dachshund") == 0);
    CHECK(strcmp(breed_catalog_name(18), "Dalmatian") == 0);

    /* 2. Verify nintendogs.ini round-trip persistence */
    PcRuntimePrefs p1;
    pc_prefs_default(&p1);
    p1.enh.aspect_mode = PC_ASPECT_ULTRAWIDE_21_9;
    p1.enh.target_fps = 240;
    p1.enh.internal_res_scale = 8;
    p1.enh.compositor.layout = PLATFORM_LAYOUT_SIDE_BY_SIDE;
    p1.enh.compositor.upscaler = DS_UPSCALE_GDAPT_MMPX_2X;
    p1.enh.tex_upscaler = DS_UPSCALE_MMPX_2X;
    p1.enh.anti_aliasing = false;
    p1.enh.frame_interpolation = false;
    p1.enh.vsync = true;
    p1.enh.rtc_offset_seconds = 3600;
    p1.bgm_muted = true;

    const char *tmp_ini = "test_nintendogs_prefs.ini";
    CHECK(pc_prefs_save_ini(tmp_ini, &p1));

    PcRuntimePrefs p2;
    pc_prefs_default(&p2);
    CHECK(pc_prefs_load_ini(tmp_ini, &p2));
    CHECK(p2.enh.aspect_mode == PC_ASPECT_ULTRAWIDE_21_9);
    CHECK(p2.enh.target_fps == 240);
    CHECK(p2.enh.internal_res_scale == 8);
    CHECK(p2.enh.compositor.layout == PLATFORM_LAYOUT_SIDE_BY_SIDE);
    CHECK(p2.enh.compositor.upscaler == DS_UPSCALE_GDAPT_MMPX_2X);
    CHECK(p2.enh.tex_upscaler == DS_UPSCALE_MMPX_2X);
    CHECK(p2.enh.anti_aliasing == false);
    CHECK(p2.enh.frame_interpolation == false);
    CHECK(p2.enh.vsync == true);
    CHECK(p2.enh.rtc_offset_seconds == 3600);
    CHECK(p2.bgm_muted == true);
    remove(tmp_ini);

    /* 2b. Verify --data / RECOMPLAUNCHER_DATA path resolution & parent dir creation */
    CHECK(strcmp(pc_paths_config_ini(), "nintendogs.ini") == 0);
    CHECK(strcmp(pc_paths_save_file(), "saves/nintendogs.sav") == 0);
    pc_paths_set_data_dir("tmp_test_recompdata/");
    CHECK(strcmp(pc_paths_config_ini(), "tmp_test_recompdata/nintendogs.ini") == 0);
    CHECK(strcmp(pc_paths_save_file(), "tmp_test_recompdata/saves/nintendogs.sav") == 0);
    CHECK(strcmp(pc_paths_dsv_file(), "tmp_test_recompdata/saves/nintendogs.dsv") == 0);
    CHECK(pc_prefs_save_ini(pc_paths_config_ini(), &p1));
    PcRuntimePrefs p3;
    pc_prefs_default(&p3);
    CHECK(pc_prefs_load_ini(pc_paths_config_ini(), &p3));
    CHECK(p3.enh.target_fps == 240);
    remove(pc_paths_config_ini());
    TEST_RMDIR("tmp_test_recompdata");
    pc_paths_set_data_dir(NULL);
    CHECK(strcmp(pc_paths_config_ini(), "nintendogs.ini") == 0);

    /* 3. Verify Options overlay toggle, upscaler/FPS controls & RTC skip inside SceneRuntime */
    SceneRuntime rt;
    scene_runtime_init(&rt, false);
    PcEnhancementConfig cfg;
    pc_options_default(&cfg);
    PlatformInputState in;
    memset(&in, 0, sizeof(in));

    in.keys_held = PLATFORM_KEY_SELECT;
    scene_runtime_update(&rt, &in, &cfg, 0.016f);
    CHECK(rt.options_open == true);

    /* Move cursor to row 2 (2D Upscaler) and activate */
    rt.options_cursor = 2;
    in.keys_held = PLATFORM_KEY_A;
    scene_runtime_update(&rt, &in, &cfg, 0.016f);
    CHECK(cfg.compositor.upscaler == DS_UPSCALE_XBR_2X);
    CHECK(rt.pc_options_dirty == true);

    /* Release A, then move cursor to row 5 (Target FPS: 60 -> 120) */
    in.keys_held = 0;
    scene_runtime_update(&rt, &in, &cfg, 0.016f);
    rt.options_cursor = 5;
    in.keys_held = PLATFORM_KEY_A;
    scene_runtime_update(&rt, &in, &cfg, 0.016f);
    CHECK(cfg.target_fps == 120);

    /* Release A, then move cursor to row 7 (RTC +1 hour) and activate */
    in.keys_held = 0;
    scene_runtime_update(&rt, &in, &cfg, 0.016f);
    rt.options_cursor = 7;
    in.keys_held = PLATFORM_KEY_A;
    scene_runtime_update(&rt, &in, &cfg, 0.016f);
    CHECK(cfg.rtc_offset_seconds == 3600);

    scene_runtime_shutdown(&rt);
    printf("test_config_and_breeds: all checks passed\n");
    return 0;
}
