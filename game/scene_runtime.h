#ifndef NINTENDOGS_GAME_SCENE_RUNTIME_H
#define NINTENDOGS_GAME_SCENE_RUNTIME_H

#include <stdbool.h>
#include <stdint.h>

#include "adge_decomp.h"
#include "gameplay.h"
#include "nsbca.h"
#include "nsbmd.h"
#include "pc_options.h"
#include "platform_app.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum InteractiveScene {
    SCENE_TITLE = 0,
    SCENE_MAIN_MENU,
    SCENE_KENNEL_ADOPT,
    SCENE_HOME_ROOM,
    SCENE_WALK_MAP,
    SCENE_CONTEST_ARENA,
    SCENE_SHOP,
    SCENE_BATH_ROOM
} InteractiveScene;

typedef struct SceneRuntime {
    InteractiveScene scene;
    GameState gs;
    uint16_t prev_keys;
    bool prev_touch;
    float anim_time;
    float prev_anim_time;
    float pet_sparkle;
    float camera_yaw;
    float prev_camera_yaw;
    float prev_dog_yaw;
    float interp_alpha;
    bool frame_interp_enabled;
    bool pc_options_dirty;
    DsUpscalerMode hud_2d_upscaler;
    DsUpscalerMode hud_3d_upscaler;
    int hud_res_scale;
    int hud_target_fps;
    bool hud_aa_enabled;
    uint32_t walk_seed;
    int selected_contest;
    int next_trick_idx;
    bool dog_model_loaded;
    NsbmdModel dog_model;
    bool companion_loaded[GAME_MAX_HOME_DOGS];
    NsbmdModel companion_models[GAME_MAX_HOME_DOGS];
    bool room_model_loaded;
    NsbmdModel room_model;
    bool dog_anims_loaded[9];
    NsbcaAnim dog_anims[9]; /* 0..5: Keep[4..9] hop/jump, 6=sit, 7=down, 8=lie */
    int active_anim_idx;
    bool toy_model_loaded;
    NsbmdModel toy_model;
    bool disc_model_loaded;
    NsbmdModel disc_model;
    bool trophy_model_loaded;
    NsbmdModel trophy_model;
    bool sponge_model_loaded;
    NsbmdModel sponge_model;
    bool acce_model_loaded;
    NsbmdModel acce_model;
    int current_acce_idx; /* 0=None, 1=Hat, 2=Glasses, 3=Flower, 4=Collar */
    float toy_throw_timer;
    float contest_meter_phase; /* 0..1 oscillating accuracy bar */
    float trophy_showcase_timer;
    float bath_scrub_progress; /* 0..100 */
    int walk_steps_taken;
    int current_breed_idx;
    int current_room_idx;
    int shop_preview_room;
    int menu_cursor;
    AdgeDogAi dog_ai;

    /* In-game PC Options / QoL / No-Mic Trick Picker / AP Connect overlay */
    bool options_open;
    int options_cursor;
    bool bgm_muted;
    bool bgm_mute_dirty;
    int requested_sseq_idx;
    bool ap_hint_requested;

    /* Live puppy naming input (Kennel) */
    char puppy_name_input[16];

    /* In-game Archipelago Connect / Play Solo / Room Chat panel */
    bool ap_panel_open;
    int ap_panel_cursor;
    char ap_host_input[48];
    char ap_slot_input[24];
    char ap_password_input[32];
    char ap_chat_input[48];
    bool ap_solo_request;
    bool ap_connect_request;
    bool ap_disconnect_request;
    bool ap_chat_request;
    char ap_log[8][96];
    uint8_t ap_log_kind[8];
    int ap_log_count;

    int16_t *rom_sfx_pcm[4];
    uint32_t rom_sfx_samples[4];
    uint32_t rom_sfx_rate[4];

    /* Stacked color-coded Archipelago / system toast queue */
    struct {
        char title[80];
        char detail[80];
        uint8_t kind;
        float timer;
    } toast_feed[4];
    int toast_feed_count;
    struct {
        char title[80];
        char detail[80];
        uint8_t kind;
    } toast_queue[16];
    int toast_queue_count;
    int toast_overflow_count;

    char toast_text[96];
    float toast_timer;

    /* Optional Archipelago HUD summary (populated by AP builds) */
    bool ap_hud_active;
    bool ap_hud_solo;
    bool ap_hud_connecting;
    int ap_disc_permits;
    int ap_agility_permits;
    int ap_obedience_permits;
    bool ap_has_flying_disc;
    int ap_trick_books;
    uint32_t ap_checked_locations;
    bool ap_goal_done;
} SceneRuntime;

void scene_runtime_init(SceneRuntime *rt, bool rom_mounted);
void scene_runtime_shutdown(SceneRuntime *rt);
void scene_runtime_switch(SceneRuntime *rt, InteractiveScene next_scene);
void scene_runtime_show_toast(SceneRuntime *rt, const char *msg);
void scene_runtime_show_ap_toast(SceneRuntime *rt, const char *title, const char *detail, uint8_t kind);
void scene_runtime_set_ap_hud(SceneRuntime *rt, bool active, bool is_solo, bool connecting,
                              int disc_p, int agility_p, int obedience_p,
                              bool has_disc, int trick_books,
                              uint32_t checks, bool goal_done);
void scene_runtime_update(SceneRuntime *rt, const PlatformInputState *in,
                          PcEnhancementConfig *pc_cfg, float dt_sec);
void scene_runtime_render_gl_3d(SceneRuntime *rt, const DsCompositorLayout *layout,
                                int window_h, float aspect);
void scene_runtime_render_gl_hud(const SceneRuntime *rt, int window_w, int window_h);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_GAME_SCENE_RUNTIME_H */
