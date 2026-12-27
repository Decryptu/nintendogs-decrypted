#include "scene_runtime.h"

#include "breed_catalog.h"
#include "ds_2d.h"
#include "ds_3d.h"
#include "ds_audio.h"
#include "ds_save_compat.h"
#include "hud_overlay.h"
#include "nitro.h"
#include "pc_config_io.h"
#include "rom_scene_loader.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <GL/gl.h>
#elif defined(__APPLE__)
#include <OpenGL/gl.h>
#else
#include <GL/gl.h>
#endif

static const char *kContestVenuePaths[GAME_CONTEST_COUNT] = {
    "/Field/GP_Park1.nsbmd",    /* Disc Competition */
    "/Field/GP_Arena1.nsbmd",   /* Agility Trial */
    "/Field/GP_theater1.nsbmd", /* Obedience Trial */
};

static const char *kAccePaths[5] = {
    NULL,
    "/DogAcce/HeadA.narc",
    "/DogAcce/GlassA.narc",
    "/DogAcce/FlowerA.narc",
    "/DogAcce/CollerA.narc",
};

static const char *kAcceNames[5] = {
    "NONE", "HAT", "GLASSES", "FLOWER", "COLLAR"
};

static const char *kRoomPaths[8] = {
    "/Field/Fld_Room1.nsbmd",
    "/Field/Fld_Room2.nsbmd",
    "/Field/Fld_Room3.nsbmd",
    "/Field/Fld_Room4.nsbmd",
    "/Field/Fld_Room5.nsbmd",
    "/Field/Fld_Room6.nsbmd",
    "/Field/Fld_Room7.nsbmd",
    "/Field/Fld_Room8.nsbmd",
};

static const char *kRoomNames[8] = {
    "American", "Seaside", "Country", "Desktop",
    "Japanese", "Northern", "Studio", "Outer Space"
};

static int16_t g_sfx_chimes[4][2048];
static const float kChimeFreqs[4] = {440.0f, 587.33f, 740.0f, 880.0f};
static bool g_sfx_built = false;

static void play_ui_chime(float base_freq) {
    if (!g_sfx_built) {
        for (int c = 0; c < 4; ++c) {
            for (int i = 0; i < 2048; ++i) {
                float t = (float)i / (float)DS_AUDIO_SAMPLE_RATE;
                float env = (1.0f - ((float)i / 2048.0f));
                env = env * env; /* Smooth soft exponential decay */
                g_sfx_chimes[c][i] = (int16_t)(sinf(2.0f * 3.14159265f * kChimeFreqs[c] * t) * 2800.0f * env);
            }
        }
        g_sfx_built = true;
    }
    int best = 0;
    float best_diff = fabsf(base_freq - kChimeFreqs[0]);
    for (int c = 1; c < 4; ++c) {
        float d = fabsf(base_freq - kChimeFreqs[c]);
        if (d < best_diff) { best_diff = d; best = c; }
    }
    ds_audio_play_pcm16(ds_audio_get_mixer(), -1, g_sfx_chimes[best], 2048u,
                        DS_AUDIO_SAMPLE_RATE, 32, 64, false, 0u);
}

static void print_controls_for_scene(const SceneRuntime *rt) {
    printf("\n=== ");
    switch (rt->scene) {
    case SCENE_TITLE:
        printf("TITLE SCREEN ===\n");
        printf("  Click screen or press Enter/Z (A) to enter Main Menu.\n");
        printf("  Press L/Q (L-shoulder) to cycle screen layout (16:9 PiP / Stacked / Side-by-Side).\n");
        break;
    case SCENE_MAIN_MENU:
        printf("MAIN MENU ===\n");
        printf("  [Click or Z/Enter] Go to Kennel / Home   [X] Back to Title\n");
        printf("  [Up/Down + Z] or [A]=Kennel  [S]=Home  [W]=Walk  [Q]=Layout\n");
        break;
    case SCENE_KENNEL_ADOPT:
        printf("KENNEL - ADOPT A PUPPY ===\n");
        printf("  [Click or Z/Enter] Adopt Miniature Dachshund ('Biscuit') and go Home!\n");
        printf("  [X] Back to Main Menu\n");
        break;
    case SCENE_HOME_ROOM: {
        const GameDog *d = (rt->gs.selected_dog >= 0) ? &rt->gs.dogs[rt->gs.selected_dog] : NULL;
        printf("HOME ROOM ===\n");
        if (d && d->active) {
            printf("  Dog: %s | Hunger:%d Thirst:%d Clean:%d Affection:%d | Cash:$%u TP:%u\n",
                   d->name, d->hunger, d->thirst, d->cleanliness, d->affection,
                   rt->gs.cash, rt->gs.trainer_points);
        }
        printf("  [Click/Drag] Pet puppy   [Z] Feed/Water   [X] Brush/Wash\n");
        printf("  [A] Play Toy   [S] No-Mic Voice Trick   [W] Go Walk   [Enter] Contests   [Q] Layout\n");
        break;
    }
    case SCENE_WALK_MAP:
        printf("NEIGHBORHOOD WALK ===\n");
        printf("  [Click or Z/Enter] Complete Walk & collect ? Presents!   [X] Return Home\n");
        break;
    case SCENE_CONTEST_ARENA:
        printf("CONTEST ARENA ===\n");
        printf("  [Click or Z/Enter] Compete in Disc/Agility/Obedience!   [X] Return Home\n");
        break;
    case SCENE_SHOP:
        printf("SUPPLY SHOP ===\n");
        printf("  [Up/Down + Click/Enter] Buy Food, Toys & Interiors   [X] Return Home\n");
        break;
    case SCENE_BATH_ROOM:
        printf("BATH ROOM ===\n");
        printf("  [Click/Drag] Scrub puppy clean   [X] Return Home\n");
        break;
    }
    fflush(stdout);
}

static void render_home_3d_puppy(const SceneRuntime *rt) {
    Ds3dContext *ctx = ds3d_get_context();
    /* Keep software 3D at 256x192 so it composites directly onto Engine 0 BG0. */
    if (ctx->fb_width != DS_SCREEN_WIDTH || ctx->fb_height != DS_SCREEN_HEIGHT) {
        ds3d_resize_framebuffer(ctx, DS_SCREEN_WIDTH, DS_SCREEN_HEIGHT);
    }

    GX_SetGraphicsMode(GX_DISPMODE_GRAPHICS, GX_BGMODE_0, GX_BG0_AS_3D);
    G3X_SetClearColor(0x0000u, 0, 0x7FFF, 0, FALSE);

    G3_MtxMode(GX_MTXMODE_PROJECTION);
    G3_Identity();
    G3_MtxMode(GX_MTXMODE_POSITION_VECTOR);
    G3_Identity();

    float bob = sinf(rt->anim_time * 4.0f) * 0.06f + rt->pet_sparkle * 0.08f;
    float wag = sinf(rt->anim_time * 10.0f) * 0.08f;

    /* Warm Dachshund fur palette (RGB555) */
    u16 fur_body = (rt->pet_sparkle > 0.1f) ? 0x1E7Fu : 0x15B5u; /* Golden-brown, glows when petted */
    u16 fur_ear  = 0x0CECu;
    u16 nose_col = 0x0842u;

    G3_PolygonAttr(0, GX_POLYGONMODE_MODULATE, GX_CULL_NONE, 1, 31, 0);
    G3_TexImageParam(GX_TEXFMT_NONE, 0, 0, 0, 0, 0, 0);

    /* Body quad */
    G3_Begin(GX_BEGIN_QUADS);
    G3_Color(fur_body);
    G3_Vtx((fx16)((-0.30f) * 4096), (fx16)((-0.35f + bob) * 4096), 0);
    G3_Vtx((fx16)(( 0.30f) * 4096), (fx16)((-0.35f + bob) * 4096), 0);
    G3_Vtx((fx16)(( 0.25f) * 4096), (fx16)(( 0.05f + bob) * 4096), 0);
    G3_Vtx((fx16)((-0.25f) * 4096), (fx16)(( 0.05f + bob) * 4096), 0);

    /* Head quad */
    G3_Color(fur_body);
    G3_Vtx((fx16)((-0.20f) * 4096), (fx16)((0.02f + bob) * 4096), (fx16)(-0.1f * 4096));
    G3_Vtx((fx16)(( 0.20f) * 4096), (fx16)((0.02f + bob) * 4096), (fx16)(-0.1f * 4096));
    G3_Vtx((fx16)(( 0.18f) * 4096), (fx16)((0.38f + bob) * 4096), (fx16)(-0.1f * 4096));
    G3_Vtx((fx16)((-0.18f) * 4096), (fx16)((0.38f + bob) * 4096), (fx16)(-0.1f * 4096));

    /* Left & Right floppy Dachshund ears */
    G3_Color(fur_ear);
    G3_Vtx((fx16)((-0.32f) * 4096), (fx16)((0.04f + bob) * 4096), (fx16)(-0.15f * 4096));
    G3_Vtx((fx16)((-0.18f) * 4096), (fx16)((0.04f + bob) * 4096), (fx16)(-0.15f * 4096));
    G3_Vtx((fx16)((-0.18f) * 4096), (fx16)((0.34f + bob) * 4096), (fx16)(-0.15f * 4096));
    G3_Vtx((fx16)((-0.28f) * 4096), (fx16)((0.30f + bob) * 4096), (fx16)(-0.15f * 4096));

    G3_Vtx((fx16)(( 0.18f) * 4096), (fx16)((0.04f + bob) * 4096), (fx16)(-0.15f * 4096));
    G3_Vtx((fx16)(( 0.32f) * 4096), (fx16)((0.04f + bob) * 4096), (fx16)(-0.15f * 4096));
    G3_Vtx((fx16)(( 0.28f) * 4096), (fx16)((0.30f + bob) * 4096), (fx16)(-0.15f * 4096));
    G3_Vtx((fx16)(( 0.18f) * 4096), (fx16)((0.34f + bob) * 4096), (fx16)(-0.15f * 4096));

    /* Wagging tail */
    G3_Color(fur_ear);
    G3_Vtx((fx16)((0.26f) * 4096),        (fx16)((-0.15f + bob) * 4096), (fx16)(0.1f * 4096));
    G3_Vtx((fx16)((0.42f + wag) * 4096),  (fx16)(( 0.05f + bob) * 4096), (fx16)(0.1f * 4096));
    G3_Vtx((fx16)((0.38f + wag) * 4096),  (fx16)(( 0.10f + bob) * 4096), (fx16)(0.1f * 4096));
    G3_Vtx((fx16)((0.24f) * 4096),        (fx16)((-0.08f + bob) * 4096), (fx16)(0.1f * 4096));

    /* Nose */
    G3_Color(nose_col);
    G3_Vtx((fx16)((-0.04f) * 4096), (fx16)((0.12f + bob) * 4096), (fx16)(-0.2f * 4096));
    G3_Vtx((fx16)(( 0.04f) * 4096), (fx16)((0.12f + bob) * 4096), (fx16)(-0.2f * 4096));
    G3_Vtx((fx16)(( 0.03f) * 4096), (fx16)((0.18f + bob) * 4096), (fx16)(-0.2f * 4096));
    G3_Vtx((fx16)((-0.03f) * 4096), (fx16)((0.18f + bob) * 4096), (fx16)(-0.2f * 4096));
    G3_End();

    G3_SwapBuffers(GX_SORTMODE_AUTO, GX_BUFFERMODE_Z);
}

static int next_unlocked_breed(const GameState *gs, int cur, int dir) {
    for (int step = 1; step <= NINTENDOGS_TOTAL_BREEDS; ++step) {
        int cand = (cur + dir * step + NINTENDOGS_TOTAL_BREEDS * 4) % NINTENDOGS_TOTAL_BREEDS;
        if (gs->unlocked_breeds_mask & (1u << cand)) return cand;
    }
    return 0;
}

void scene_runtime_switch(SceneRuntime *rt, InteractiveScene next_scene) {
    rt->scene = next_scene;
    rt->requested_sseq_idx = (next_scene == SCENE_HOME_ROOM || next_scene == SCENE_SHOP) ? 1 : 0;
    GX_SetGraphicsMode(GX_DISPMODE_GRAPHICS, GX_BGMODE_0,
                       (next_scene == SCENE_HOME_ROOM) ? GX_BG0_AS_3D : GX_BG0_AS_2D);

    switch (next_scene) {
    case SCENE_TITLE:
        rom_load_2d_narc_to_engine("/2D/title_bg_00.narc", 0, NULL);
        rom_load_2d_narc_to_engine("/2D/title_00.narc", 1, NULL);
        break;
    case SCENE_MAIN_MENU:
        /* Engine 0 = Touch Screen (cns_main_menu with real JNCD/JNCL retail buttons)
         * Engine 1 = Top Screen (main_menu) */
        rom_load_2d_narc_to_engine("/2D/cns_main_menu.narc", 0, NULL);
        rom_load_2d_narc_to_engine("/2D/main_menu.narc", 1, NULL);
        break;
    case SCENE_KENNEL_ADOPT:
        rom_load_2d_narc_to_engine("/2D/kennel_choice.narc", 0, NULL);
        rom_load_2d_narc_to_engine("/2D/kennel_portal.narc", 1, NULL);
        if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
        rt->room_model_loaded = rom_load_nsbmd_model("/Field/Kennel_1.nsbmd", &rt->room_model);
        break;
    case SCENE_HOME_ROOM:
        /* Engine 0 (bottom touch screen) = pure 3D Home Room + 3D Puppy (no 2D Supplies overlay).
         * Engine 1 (top screen) = crisp retail room overview. */
        GX_SetVisiblePlane(GX_PLANEMASK_BG0);
        rom_load_2d_narc_to_engine("/2D/reform_mainbg_american.narc", 1, NULL);
        if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
        rt->room_model_loaded = rom_load_nsbmd_model(kRoomPaths[rt->current_room_idx % 8], &rt->room_model);
        break;
    case SCENE_WALK_MAP:
        rt->walk_steps_taken = 0;
        GX_SetVisiblePlane(GX_PLANEMASK_BG0);
        rom_load_2d_narc_to_engine("/2D/map.narc", 1, NULL);
        if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
        rt->room_model_loaded = rom_load_nsbmd_model("/Field/Fld_Park1.nsbmd", &rt->room_model);
        break;
    case SCENE_CONTEST_ARENA:
        rt->contest_meter_phase = 0.0f;
        GX_SetVisiblePlane(GX_PLANEMASK_BG0);
        rom_load_2d_narc_to_engine("/2D/cns_dog_info_compe.narc", 1, NULL);
        if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
        rt->room_model_loaded = rom_load_nsbmd_model(
            kContestVenuePaths[rt->selected_contest % GAME_CONTEST_COUNT], &rt->room_model);
        break;
    case SCENE_SHOP:
        rt->shop_preview_room = rt->current_room_idx;
        GX_SetVisiblePlane(GX_PLANEMASK_BG0);
        rom_load_2d_narc_to_engine("/2D/reform_mainbg_american.narc", 1, NULL);
        if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
        rt->room_model_loaded = rom_load_nsbmd_model(kRoomPaths[rt->shop_preview_room % 8], &rt->room_model);
        break;
    case SCENE_BATH_ROOM:
        rt->bath_scrub_progress = 0.0f;
        GX_SetVisiblePlane(GX_PLANEMASK_BG0);
        rom_load_2d_narc_to_engine("/2D/reform_mainbg_american.narc", 1, NULL);
        if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
        rt->room_model_loaded = rom_load_nsbmd_model("/Field/Bath_room.nsbmd", &rt->room_model);
        break;
    }

    print_controls_for_scene(rt);
}

void scene_runtime_init(SceneRuntime *rt, bool rom_mounted) {
    memset(rt, 0, sizeof(*rt));
    game_state_init(&rt->gs);
    if (game_load_from_card(&rt->gs)) {
        printf("[Save] Loaded existing Nitro CARD save (Cash=$%u, TP=%u).\n",
               rt->gs.cash, rt->gs.trainer_points);
    }
    rt->walk_seed = 1u;
    rt->camera_yaw = 25.0f;
    rt->prev_camera_yaw = 25.0f;
    rt->interp_alpha = 1.0f;
    rt->frame_interp_enabled = true;
    rt->hud_2d_upscaler = DS_UPSCALE_MMPX_2X;
    rt->hud_3d_upscaler = DS_UPSCALE_XBR_2X;
    rt->hud_res_scale = 3;
    rt->hud_target_fps = 60;
    rt->hud_aa_enabled = true;
    rt->next_trick_idx = (int)DS_VOICE_CMD_SIT;
    adge_dog_ai_init(&rt->dog_ai, 0xAD6E0003u);
    snprintf(rt->puppy_name_input, sizeof(rt->puppy_name_input), "Biscuit");
    snprintf(rt->ap_host_input, sizeof(rt->ap_host_input), "archipelago.gg:38281");
    snprintf(rt->ap_slot_input, sizeof(rt->ap_slot_input), "Nintendogs");
    snprintf(rt->ap_chat_input, sizeof(rt->ap_chat_input), "!hint Flying Disc");
    if (rom_mounted) {
        rt->dog_model_loaded = rom_load_nsbmd_model(breed_catalog_arc_path(0), &rt->dog_model);
        rt->room_model_loaded = rom_load_nsbmd_model(kRoomPaths[0], &rt->room_model);
        rt->toy_model_loaded = rom_load_nsbmd_model("/Item/BallA.narc", &rt->toy_model);
        rt->disc_model_loaded = rom_load_nsbmd_model("/Item/FrisbeeA.narc", &rt->disc_model);
        rt->trophy_model_loaded = rom_load_nsbmd_model("/Item/TrophyGD.narc", &rt->trophy_model);
        rt->sponge_model_loaded = rom_load_nsbmd_model("/Item/Sponge.narc", &rt->sponge_model);
        int anims_ok = 0;
        for (int ai = 0; ai < 6; ++ai) {
            rt->dog_anims_loaded[ai] = rom_load_nsbca_from_narc("/Dog/Anm/Keep.narc", (uint32_t)(4 + ai), &rt->dog_anims[ai]);
            if (rt->dog_anims_loaded[ai]) anims_ok++;
        }
        static const char *kTrickAnims[3] = {
            "/Dog/Anm/Load/A_L_sit_a.nsbca",
            "/Dog/Anm/Load/A_L_down_a.nsbca",
            "/Dog/Anm/Load/A_L_lie_aL.nsbca"
        };
        for (int ti = 0; ti < 3; ++ti) {
            rt->dog_anims_loaded[6 + ti] = rom_load_nsbca_file(kTrickAnims[ti], &rt->dog_anims[6 + ti]);
            if (rt->dog_anims_loaded[6 + ti]) anims_ok++;
        }
        int sfx_loaded = 0;
        for (uint32_t si = 0; si < 4u; ++si) {
            if (rom_load_sdat_swav(0, si, &rt->rom_sfx_pcm[si], &rt->rom_sfx_samples[si], &rt->rom_sfx_rate[si])) {
                sfx_loaded++;
            }
        }
        printf("3D Models: Dachshund=%s (%u verts, %u tex), Room=%s (%u verts, %u tex), Ball=%u, Disc=%u, Trophy=%u\n",
               rt->dog_model_loaded ? "OK" : "N/A", rt->dog_model.vertex_count, rt->dog_model.texture_count,
               rt->room_model_loaded ? "OK" : "N/A", rt->room_model.vertex_count, rt->room_model.texture_count,
               rt->toy_model.vertex_count, rt->disc_model.vertex_count, rt->trophy_model.vertex_count);
        printf("Retail Anim/SFX: NSBCA=%d/9 clips loaded (30-bone skinning: hop/jump + sit/down/lie), SWAR[0]=%d/4 samples\n",
               anims_ok, sfx_loaded);
        scene_runtime_switch(rt, SCENE_TITLE);
    }
}

void scene_runtime_shutdown(SceneRuntime *rt) {
    if (!rt) return;
    if (rt->dog_model_loaded) nsbmd_free(&rt->dog_model);
    for (int i = 0; i < GAME_MAX_HOME_DOGS; ++i) {
        if (rt->companion_loaded[i]) nsbmd_free(&rt->companion_models[i]);
        rt->companion_loaded[i] = false;
    }
    if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
    if (rt->toy_model_loaded) nsbmd_free(&rt->toy_model);
    if (rt->disc_model_loaded) nsbmd_free(&rt->disc_model);
    if (rt->trophy_model_loaded) nsbmd_free(&rt->trophy_model);
    if (rt->sponge_model_loaded) nsbmd_free(&rt->sponge_model);
    if (rt->acce_model_loaded) nsbmd_free(&rt->acce_model);
    for (int ai = 0; ai < 9; ++ai) {
        if (rt->dog_anims_loaded[ai]) nsbca_free(&rt->dog_anims[ai]);
        rt->dog_anims_loaded[ai] = false;
    }
    ds_audio_stop_all(ds_audio_get_mixer());
    for (int i = 0; i < 4; ++i) {
        free(rt->rom_sfx_pcm[i]);
        rt->rom_sfx_pcm[i] = NULL;
    }
    rt->dog_model_loaded = false;
    rt->room_model_loaded = false;
    rt->toy_model_loaded = false;
    rt->disc_model_loaded = false;
    rt->trophy_model_loaded = false;
    rt->sponge_model_loaded = false;
    rt->acce_model_loaded = false;
}

static float model_extent(const NsbmdModel *m) {
    if (!m) return 1.0f;
    float dx = m->bbox_max[0] - m->bbox_min[0];
    float dy = m->bbox_max[1] - m->bbox_min[1];
    float dz = m->bbox_max[2] - m->bbox_min[2];
    float e = dx;
    if (dy > e) e = dy;
    if (dz > e) e = dz;
    return (e > 1e-4f) ? e : 1.0f;
}

void scene_runtime_render_gl_3d(SceneRuntime *rt, const DsCompositorLayout *layout,
                                int window_h, float aspect) {
    bool is_3d_scene = (rt->scene == SCENE_HOME_ROOM || rt->scene == SCENE_KENNEL_ADOPT ||
                        rt->scene == SCENE_WALK_MAP || rt->scene == SCENE_CONTEST_ARENA ||
                        rt->scene == SCENE_SHOP || rt->scene == SCENE_BATH_ROOM);
    if (!rt || !layout || !is_3d_scene || !rt->dog_model_loaded) return;
    const DsScreenRect *r = &layout->bottom_rect;
    int gl_y = window_h - (r->y + r->h);

    float anim_y = 0.0f, anim_z = 0.0f;
    int aidx = rt->active_anim_idx % 9;
    const NsbcaAnim *active_anim = rt->dog_anims_loaded[aidx] ? &rt->dog_anims[aidx] : NULL;
    float alpha = rt->frame_interp_enabled ? rt->interp_alpha : 1.0f;
    if (alpha < 0.0f) alpha = 0.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    float render_time = pc_lerp_f(rt->prev_anim_time, rt->anim_time, alpha);
    float render_cam_yaw = pc_lerp_f(rt->prev_camera_yaw, rt->camera_yaw, alpha);
    float render_dog_yaw = pc_lerp_f(rt->prev_dog_yaw, rt->dog_ai.current_yaw_deg, alpha);
    float anim_frame = render_time * 30.0f;
    if (active_anim) {
        nsbca_sample_root(active_anim, anim_frame, &anim_y, &anim_z);
    }

    /* Compute real-world puppy height in DS units so camera, floor & props match true proportions. */
    float dog_h = rt->dog_model.bbox_max[1] - rt->dog_model.bbox_min[1];
    if (dog_h < 0.5f) dog_h = 2.5f;
    float dog_floor_offset = -rt->dog_model.bbox_min[1];
    float dog_cx = 0.5f * (rt->dog_model.bbox_min[0] + rt->dog_model.bbox_max[0]);
    float dog_cz = 0.5f * (rt->dog_model.bbox_min[2] + rt->dog_model.bbox_max[2]);

    /* Shared world-space camera orbiting the puppy on the room/park floor. */
    float cam_rad = render_cam_yaw * 3.14159265f / 180.0f;
    float cam_dist = dog_h * 3.35f;
    float cam_h = dog_h * 1.25f;
    NsbmdCamera cam;
    cam.vp_x = r->x;
    cam.vp_y = gl_y;
    cam.vp_w = r->w;
    cam.vp_h = r->h;
    cam.aspect = aspect;
    cam.fovy_deg = 42.0f;
    cam.znear = 0.2f;
    cam.zfar = 600.0f;
    cam.target[0] = 0.0f;
    cam.target[1] = dog_h * 0.58f;
    cam.target[2] = 0.0f;
    cam.eye[0] = sinf(cam_rad) * cam_dist;
    cam.eye[1] = cam_h;
    cam.eye[2] = cosf(cam_rad) * cam_dist;
    cam.up[0] = 0.0f;
    cam.up[1] = 1.0f;
    cam.up[2] = 0.0f;

    bool outdoor = (rt->scene == SCENE_WALK_MAP || rt->scene == SCENE_CONTEST_ARENA);
    nsbmd_begin_world_pass(&cam,
                           outdoor ? 0.68f : 0.90f,
                           outdoor ? 0.85f : 0.87f,
                           outdoor ? 0.98f : 0.81f);

    /* 1. Render environment (Home Room / Park / Kennel / Bath / Contest) at TRUE 1:1 world scale! */
    if (rt->room_model_loaded) {
        float env_cx = 0.5f * (rt->room_model.bbox_min[0] + rt->room_model.bbox_max[0]);
        float env_cz = 0.5f * (rt->room_model.bbox_min[2] + rt->room_model.bbox_max[2]);
        /* Keep floor at y=0 (most DS fields sit at y=0, shift horizontally so puppy is in the center) */
        nsbmd_draw_gl_world(&rt->room_model, NULL, 0.0f,
                            -env_cx, 0.0f, -env_cz,
                            0.0f, 0.0f, 0.0f, 1.0f,
                            0.0f, false);
    }

    /* 2. Render main puppy standing on the floor in the exact same depth buffer & world space. */
    float dog_yaw = render_dog_yaw + sinf(render_time * 0.6f) * 6.0f;
    float bob = (anim_y + rt->pet_sparkle * 0.08f) * (dog_h * 0.25f);
    nsbmd_draw_gl_world(&rt->dog_model, active_anim, anim_frame,
                        -dog_cx, dog_floor_offset + bob, -dog_cz,
                        dog_yaw, 0.0f, 0.0f, 1.0f,
                        render_time, rt->pet_sparkle > 0.1f);

    /* 3. Render companion puppies in the Home Room standing beside the main puppy. */
    if (rt->scene == SCENE_HOME_ROOM) {
        int extra_slot = 0;
        for (int i = 0; i < GAME_MAX_HOME_DOGS; ++i) {
            if (!rt->gs.dogs[i].active || i == rt->gs.selected_dog) continue;
            NsbmdModel *cm = rt->companion_loaded[i] ? &rt->companion_models[i] : &rt->dog_model;
            float side_x = (extra_slot == 0) ? (-dog_h * 1.25f) : (dog_h * 1.25f);
            float side_z = -dog_h * 0.75f;
            float side_yaw = dog_yaw + ((extra_slot == 0) ? 25.0f : -25.0f);
            float c_floor = -cm->bbox_min[1];
            nsbmd_draw_gl_world(cm, NULL, 0.0f,
                                side_x, c_floor, side_z,
                                side_yaw, 0.0f, 0.0f, 1.0f,
                                rt->anim_time + (float)(extra_slot + 1) * 1.1f, false);
            extra_slot++;
        }
    }

    /* 4. Accessories scaled proportionally to the puppy's head. */
    if (rt->acce_model_loaded && rt->current_acce_idx > 0) {
        float acc_scale = (dog_h * 0.34f) / model_extent(&rt->acce_model);
        float acc_y = (rt->current_acce_idx == 4) ? (dog_h * 0.52f) : (dog_h * 0.92f);
        nsbmd_draw_gl_world(&rt->acce_model, NULL, 0.0f,
                            0.0f, acc_y + bob, dog_h * 0.22f,
                            dog_yaw, 0.0f, 0.0f, acc_scale,
                            0.0f, false);
    }

    /* 5. Thrown Tennis Ball / Flying Disc at real toy proportions bouncing in front of the puppy. */
    if (rt->toy_model_loaded && rt->toy_throw_timer > 0.0f) {
        float phase = (2.5f - rt->toy_throw_timer) / 2.5f;
        float bounce_h = fabsf(sinf(phase * 3.14159265f * 3.0f)) * dog_h * 0.85f * (1.0f - phase * 0.45f);
        float spin = phase * 720.0f;
        bool is_disc = (rt->scene == SCENE_CONTEST_ARENA && rt->disc_model_loaded);
        NsbmdModel *prop = is_disc ? &rt->disc_model : &rt->toy_model;
        float target_sz = is_disc ? (dog_h * 0.38f) : (dog_h * 0.18f);
        float prop_scale = target_sz / model_extent(prop);
        float prop_x = sinf(phase * 3.14159265f) * dog_h * 0.65f;
        float prop_z = dog_h * (0.95f - phase * 0.40f);
        float prop_y = target_sz * 0.5f + bounce_h;
        nsbmd_draw_gl_world(prop, NULL, 0.0f,
                            prop_x, prop_y, prop_z,
                            spin, is_disc ? 10.0f : spin * 0.5f, 0.0f, prop_scale,
                            0.0f, false);
    }

    /* 6. Contest Trophy showcase beside the puppy. */
    if (rt->trophy_model_loaded && rt->trophy_showcase_timer > 0.0f) {
        float tr_scale = (dog_h * 0.55f) / model_extent(&rt->trophy_model);
        nsbmd_draw_gl_world(&rt->trophy_model, NULL, 0.0f,
                            dog_h * 0.75f, dog_h * 0.15f, dog_h * 0.35f,
                            rt->anim_time * 120.0f, 0.0f, 0.0f, tr_scale,
                            0.0f, true);
    }

    /* 7. Bath Sponge scrubbing over the puppy's back. */
    if (rt->scene == SCENE_BATH_ROOM && rt->sponge_model_loaded && rt->pet_sparkle > 0.05f) {
        float sp_scale = (dog_h * 0.24f) / model_extent(&rt->sponge_model);
        float sx = sinf(rt->anim_time * 12.0f) * dog_h * 0.25f;
        nsbmd_draw_gl_world(&rt->sponge_model, NULL, 0.0f,
                            sx, dog_h * 0.78f, dog_h * 0.15f,
                            rt->anim_time * 90.0f, 0.0f, 0.0f, sp_scale,
                            0.0f, false);
    }

    nsbmd_end_world_pass();
}

static void play_retail_sfx(const SceneRuntime *rt, int slot, float fallback_hz) {
    /* Use gentle soft UI chime for petting/menu clicks (SWAR[0][0] is a harsh system tone). */
    if (slot == 0) {
        play_ui_chime(fallback_hz);
        return;
    }
    if (rt && slot > 0 && slot < 4 && rt->rom_sfx_pcm[slot] && rt->rom_sfx_samples[slot] > 0u) {
        ds_audio_play_pcm16(ds_audio_get_mixer(), -1, rt->rom_sfx_pcm[slot],
                            rt->rom_sfx_samples[slot], rt->rom_sfx_rate[slot], 48, 64, false, 0u);
    } else {
        play_ui_chime(fallback_hz);
    }
}

static void ap_toast_colors(uint8_t kind, float *bg_r, float *bg_g, float *bg_b,
                            float *ac_r, float *ac_g, float *ac_b) {
    switch (kind) {
    case 1: /* Progression: Gold/Lavender */
        *bg_r = 0.14f; *bg_g = 0.10f; *bg_b = 0.22f;
        *ac_r = 0.96f; *ac_g = 0.80f; *ac_b = 0.28f;
        break;
    case 2: /* Useful: Sky Blue */
        *bg_r = 0.08f; *bg_g = 0.14f; *bg_b = 0.24f;
        *ac_r = 0.32f; *ac_g = 0.78f; *ac_b = 0.98f;
        break;
    case 3: /* Filler: Soft Mint */
        *bg_r = 0.09f; *bg_g = 0.16f; *bg_b = 0.16f;
        *ac_r = 0.65f; *ac_g = 0.95f; *ac_b = 0.82f;
        break;
    case 4: /* Trap: Crimson */
        *bg_r = 0.24f; *bg_g = 0.07f; *bg_b = 0.09f;
        *ac_r = 0.98f; *ac_g = 0.38f; *ac_b = 0.38f;
        break;
    case 5: /* Sent Check: Emerald */
        *bg_r = 0.07f; *bg_g = 0.20f; *bg_b = 0.14f;
        *ac_r = 0.30f; *ac_g = 0.90f; *ac_b = 0.55f;
        break;
    case 6: /* Hint: Amber */
        *bg_r = 0.20f; *bg_g = 0.15f; *bg_b = 0.06f;
        *ac_r = 0.98f; *ac_g = 0.75f; *ac_b = 0.20f;
        break;
    case 7: /* Goal: Bright Gold */
        *bg_r = 0.22f; *bg_g = 0.18f; *bg_b = 0.04f;
        *ac_r = 1.00f; *ac_g = 0.90f; *ac_b = 0.30f;
        break;
    case 8: /* Chat: Soft Cyan */
        *bg_r = 0.07f; *bg_g = 0.16f; *bg_b = 0.22f;
        *ac_r = 0.45f; *ac_g = 0.92f; *ac_b = 0.98f;
        break;
    case 9: /* Error: Coral Red */
        *bg_r = 0.26f; *bg_g = 0.07f; *bg_b = 0.10f;
        *ac_r = 1.00f; *ac_g = 0.44f; *ac_b = 0.52f;
        break;
    default: /* Info */
        *bg_r = 0.08f; *bg_g = 0.18f; *bg_b = 0.18f;
        *ac_r = 0.40f; *ac_g = 0.88f; *ac_b = 0.76f;
        break;
    }
}

static void push_ap_log_line(SceneRuntime *rt, const char *line, uint8_t kind) {
    if (!rt || !line) return;
    if (rt->ap_log_count < 8) {
        snprintf(rt->ap_log[rt->ap_log_count], 96, "%s", line);
        rt->ap_log_kind[rt->ap_log_count] = kind;
        rt->ap_log_count++;
    } else {
        for (int i = 0; i < 7; ++i) {
            memcpy(rt->ap_log[i], rt->ap_log[i + 1], 96);
            rt->ap_log_kind[i] = rt->ap_log_kind[i + 1];
        }
        snprintf(rt->ap_log[7], 96, "%s", line);
        rt->ap_log_kind[7] = kind;
    }
}

void scene_runtime_show_ap_toast(SceneRuntime *rt, const char *title, const char *detail, uint8_t kind) {
    if (!rt || !title) return;
    char combined[96];
    if (detail && detail[0] != '\0') {
        snprintf(combined, sizeof(combined), "%s - %s", title, detail);
    } else {
        snprintf(combined, sizeof(combined), "%s", title);
    }
    strncpy(rt->toast_text, combined, sizeof(rt->toast_text) - 1);
    rt->toast_text[sizeof(rt->toast_text) - 1] = '\0';
    rt->toast_timer = 4.5f;
    push_ap_log_line(rt, combined, kind);

    if (rt->toast_feed_count < 4) {
        int idx = rt->toast_feed_count++;
        snprintf(rt->toast_feed[idx].title, sizeof(rt->toast_feed[idx].title), "%s", title);
        snprintf(rt->toast_feed[idx].detail, sizeof(rt->toast_feed[idx].detail), "%s", detail ? detail : "");
        rt->toast_feed[idx].kind = kind;
        rt->toast_feed[idx].timer = 4.5f;
    } else if (rt->toast_queue_count < 16) {
        int idx = rt->toast_queue_count++;
        snprintf(rt->toast_queue[idx].title, sizeof(rt->toast_queue[idx].title), "%s", title);
        snprintf(rt->toast_queue[idx].detail, sizeof(rt->toast_queue[idx].detail), "%s", detail ? detail : "");
        rt->toast_queue[idx].kind = kind;
    } else {
        rt->toast_overflow_count++;
    }

    if (kind == 1 || kind == 7) play_ui_chime(880.0f);
    else if (kind == 4 || kind == 9) play_ui_chime(440.0f);
    else if (kind == 5 || kind == 6) play_ui_chime(740.0f);
    else play_ui_chime(587.33f);
}

void scene_runtime_show_toast(SceneRuntime *rt, const char *msg) {
    if (!rt || !msg) return;
    strncpy(rt->toast_text, msg, sizeof(rt->toast_text) - 1);
    rt->toast_text[sizeof(rt->toast_text) - 1] = '\0';
    rt->toast_timer = 3.0f;
    push_ap_log_line(rt, msg, 0);
}

void scene_runtime_set_ap_hud(SceneRuntime *rt, bool active, bool is_solo, bool connecting,
                              int disc_p, int agility_p, int obedience_p,
                              bool has_disc, int trick_books,
                              uint32_t checks, bool goal_done) {
    if (!rt) return;
    rt->ap_hud_active = active;
    rt->ap_hud_solo = is_solo;
    rt->ap_hud_connecting = connecting;
    rt->ap_disc_permits = disc_p;
    rt->ap_agility_permits = agility_p;
    rt->ap_obedience_permits = obedience_p;
    rt->ap_has_flying_disc = has_disc;
    rt->ap_trick_books = trick_books;
    rt->ap_checked_locations = checks;
    rt->ap_goal_done = goal_done;
}

void scene_runtime_render_gl_hud(const SceneRuntime *rt, int window_w, int window_h) {
    if (!rt || window_w <= 0 || window_h <= 0) return;

    /* Pure retail UI during gameplay: only draw PC/AP system overlays when explicitly toggled
     * via F1 / Tab / Shift, or when Archipelago multiworld notifications are active. */
    bool show_ap_toasts = (rt->toast_feed_count > 0);
    if (!rt->options_open && !rt->ap_panel_open && !show_ap_toasts) {
        return;
    }

    hud_begin_gl(window_w, window_h);

    /* In-Game PC Options / QoL / No-Mic Trick Picker Modal Overlay (F1 / Tab / Shift) */
    if (rt->options_open) {
        float ow = 520.0f, oh = 440.0f;
        float ox = ((float)window_w - ow) * 0.5f;
        float oy = ((float)window_h - oh) * 0.5f;
        hud_draw_rect(ox, oy, ow, oh, 0.05f, 0.07f, 0.11f, 0.94f);
        hud_draw_text(ox + 16.0f, oy + 14.0f, 1.9f, "PC OPTIONS / UPSCALING / FPS / QOL", 0.35f, 0.88f, 0.76f, 1.0f);

        char fps_label[24];
        if (rt->hud_target_fps <= 0) snprintf(fps_label, sizeof(fps_label), "UNLIMITED");
        else snprintf(fps_label, sizeof(fps_label), "%d FPS", rt->hud_target_fps);

        char opt_lines[13][76];
        snprintf(opt_lines[0], sizeof(opt_lines[0]), "1. SCREEN LAYOUT (PIP / STACKED / SIDE)");
        snprintf(opt_lines[1], sizeof(opt_lines[1]), "2. ASPECT RATIO (16:9 / 21:9 / 4:3 / AUTO)");
        snprintf(opt_lines[2], sizeof(opt_lines[2]), "3. 2D UPSCALER: %s", ds_upscaler_name(rt->hud_2d_upscaler));
        snprintf(opt_lines[3], sizeof(opt_lines[3]), "4. 3D TEX UPSCALER: %s", ds_upscaler_name(rt->hud_3d_upscaler));
        snprintf(opt_lines[4], sizeof(opt_lines[4]), "5. 3D RES SCALE: %dX  |  MSAA: %s",
                 rt->hud_res_scale, rt->hud_aa_enabled ? "4X ON" : "OFF");
        snprintf(opt_lines[5], sizeof(opt_lines[5]), "6. TARGET FPS: %s", fps_label);
        snprintf(opt_lines[6], sizeof(opt_lines[6]), "7. BGM MUSIC: %s", rt->bgm_muted ? "MUTED" : "ON");
        snprintf(opt_lines[7], sizeof(opt_lines[7]), "8. RTC TIME SKIP (+1 HOUR)");
        snprintf(opt_lines[8], sizeof(opt_lines[8]), "9. DOG ACCESSORY: %s", kAcceNames[rt->current_acce_idx % 5]);
        snprintf(opt_lines[9], sizeof(opt_lines[9]), "10. NO-MIC TRICK: %s",
                 ds_voice_command_name((DsVoiceCommand)rt->next_trick_idx));
        snprintf(opt_lines[10], sizeof(opt_lines[10]), "11. SAVE CARD + NINTENDOGS.INI");
        snprintf(opt_lines[11], sizeof(opt_lines[11]), "12. ARCHIPELAGO CONNECT / CHAT / SOLO");
        snprintf(opt_lines[12], sizeof(opt_lines[12]), "13. IMPORT RETAIL DS .SAV / .DSV");

        for (int i = 0; i < 13; ++i) {
            float ry = oy + 46.0f + (float)i * 29.0f;
            if (i == rt->options_cursor) {
                hud_draw_rect(ox + 10.0f, ry - 4.0f, ow - 20.0f, 24.0f, 0.18f, 0.45f, 0.38f, 0.92f);
            }
            hud_draw_text(ox + 18.0f, ry + 2.0f, 1.45f, opt_lines[i], 0.96f, 0.98f, 1.0f, 1.0f);
        }
    }

    /* In-Game Archipelago Multiworld Connect / Play Solo / Chat Panel */
    if (rt->ap_panel_open) {
        float aw = 580.0f, ah = 468.0f;
        float ax = ((float)window_w - aw) * 0.5f;
        float ay = ((float)window_h - ah) * 0.5f;
        hud_draw_rect(ax, ay, aw, ah, 0.06f, 0.05f, 0.12f, 0.95f);
        hud_draw_text(ax + 16.0f, ay + 12.0f, 1.8f, "ARCHIPELAGO MULTIWORLD & CHAT", 0.72f, 0.88f, 1.0f, 1.0f);

        /* Status & Inventory summary bar */
        const char *st_label = rt->ap_hud_solo ? "PLAY SOLO"
                             : (rt->ap_hud_active ? "CONNECTED"
                             : (rt->ap_hud_connecting ? "CONNECTING..." : "OFFLINE"));
        char status_line[96];
        snprintf(status_line, sizeof(status_line),
                 "[%s] CHECKS:%u/52  DISC:%d/4 AGIL:%d/4 OBED:%d/4  FD:%s TB:%d/2%s",
                 st_label, rt->ap_checked_locations,
                 rt->ap_disc_permits, rt->ap_agility_permits, rt->ap_obedience_permits,
                 rt->ap_has_flying_disc ? "Y" : "N", rt->ap_trick_books,
                 rt->ap_goal_done ? " [GOAL!]" : "");
        hud_draw_rect(ax + 10.0f, ay + 36.0f, aw - 20.0f, 22.0f, 0.11f, 0.13f, 0.22f, 0.95f);
        hud_draw_text(ax + 16.0f, ay + 42.0f, 1.15f, status_line,
                      rt->ap_hud_active ? 0.55f : 0.78f,
                      rt->ap_hud_active ? 0.96f : 0.80f,
                      rt->ap_hud_active ? 0.72f : 0.88f, 1.0f);

        char pw_mask[34];
        size_t pw_len = strlen(rt->ap_password_input);
        if (pw_len > 32) pw_len = 32;
        memset(pw_mask, '*', pw_len);
        pw_mask[pw_len] = '\0';

        char ap_rows[7][88];
        snprintf(ap_rows[0], sizeof(ap_rows[0]), "1. START PLAY SOLO (OFFLINE SEED)");
        snprintf(ap_rows[1], sizeof(ap_rows[1]), "2. HOST: %s%s", rt->ap_host_input, rt->ap_panel_cursor == 1 ? "_" : "");
        snprintf(ap_rows[2], sizeof(ap_rows[2]), "3. SLOT: %s%s", rt->ap_slot_input, rt->ap_panel_cursor == 2 ? "_" : "");
        snprintf(ap_rows[3], sizeof(ap_rows[3]), "4. PASS: %s%s", pw_len ? pw_mask : "(NONE)", rt->ap_panel_cursor == 3 ? "_" : "");
        snprintf(ap_rows[4], sizeof(ap_rows[4]), "5. CONNECT LIVE SERVER");
        snprintf(ap_rows[5], sizeof(ap_rows[5]), "6. SEND CHAT/HINT: %s%s", rt->ap_chat_input, rt->ap_panel_cursor == 5 ? "_" : "");
        snprintf(ap_rows[6], sizeof(ap_rows[6]), "7. DISCONNECT");

        for (int i = 0; i < 7; ++i) {
            float ry = ay + 66.0f + (float)i * 26.0f;
            if (i == rt->ap_panel_cursor) {
                hud_draw_rect(ax + 10.0f, ry - 3.0f, aw - 20.0f, 22.0f, 0.24f, 0.22f, 0.48f, 0.92f);
            }
            hud_draw_text(ax + 18.0f, ry + 2.0f, 1.35f, ap_rows[i], 0.96f, 0.98f, 1.0f, 1.0f);
        }

        hud_draw_text(ax + 16.0f, ay + 254.0f, 1.25f, "ACTIVITY LOG (UP/DOWN SELECT, TYPE TO EDIT, X=CLOSE):", 0.65f, 0.82f, 0.95f, 1.0f);
        for (int i = 0; i < rt->ap_log_count && i < 8; ++i) {
            float bg_r, bg_g, bg_b, ac_r, ac_g, ac_b;
            ap_toast_colors(rt->ap_log_kind[i], &bg_r, &bg_g, &bg_b, &ac_r, &ac_g, &ac_b);
            hud_draw_text(ax + 18.0f, ay + 276.0f + (float)i * 22.0f, 1.2f, rt->ap_log[i], ac_r, ac_g, ac_b, 1.0f);
        }
    }

    /* Stacked color-coded Archipelago toast feed (top-right / top-center) */
    if (show_ap_toasts) {
        float tw = 460.0f;
        float tx = ((float)window_w - tw) * 0.5f;
        float ty = 14.0f;
        for (int i = 0; i < rt->toast_feed_count && i < 4; ++i) {
            float alpha = (rt->toast_feed[i].timer < 0.6f) ? (rt->toast_feed[i].timer / 0.6f) : 1.0f;
            if (alpha < 0.0f) alpha = 0.0f;
            float bg_r, bg_g, bg_b, ac_r, ac_g, ac_b;
            ap_toast_colors(rt->toast_feed[i].kind, &bg_r, &bg_g, &bg_b, &ac_r, &ac_g, &ac_b);
            bool has_detail = (rt->toast_feed[i].detail[0] != '\0');
            float th = has_detail ? 44.0f : 30.0f;
            hud_draw_rect(tx, ty, tw, th, bg_r, bg_g, bg_b, 0.92f * alpha);
            hud_draw_rect(tx, ty, 6.0f, th, ac_r, ac_g, ac_b, 1.0f * alpha);
            hud_draw_text(tx + 14.0f, ty + 7.0f, 1.45f, rt->toast_feed[i].title, ac_r, ac_g, ac_b, alpha);
            if (has_detail) {
                hud_draw_text(tx + 14.0f, ty + 25.0f, 1.2f, rt->toast_feed[i].detail, 0.92f, 0.95f, 0.98f, 0.95f * alpha);
            }
            ty += th + 6.0f;
        }
    }

    hud_end_gl();
}

void scene_runtime_update(SceneRuntime *rt, const PlatformInputState *in,
                          PcEnhancementConfig *pc_cfg, float dt_sec) {
    rt->prev_anim_time = rt->anim_time;
    rt->prev_camera_yaw = rt->camera_yaw;
    rt->prev_dog_yaw = rt->dog_ai.current_yaw_deg;
    if (pc_cfg) {
        rt->frame_interp_enabled = pc_cfg->frame_interpolation;
        rt->hud_2d_upscaler = pc_cfg->compositor.upscaler;
        rt->hud_3d_upscaler = pc_cfg->tex_upscaler;
        rt->hud_res_scale = pc_cfg->internal_res_scale;
        rt->hud_target_fps = pc_cfg->target_fps;
        rt->hud_aa_enabled = pc_cfg->anti_aliasing;
    }
    rt->anim_time += dt_sec;
    if (rt->toast_timer > 0.0f) {
        rt->toast_timer -= dt_sec;
        if (rt->toast_timer < 0.0f) rt->toast_timer = 0.0f;
    }
    /* Advance stacked AP toast feed and drain queued notifications */
    for (int i = 0; i < rt->toast_feed_count; ) {
        rt->toast_feed[i].timer -= dt_sec;
        if (rt->toast_feed[i].timer <= 0.0f) {
            for (int j = i; j + 1 < rt->toast_feed_count; ++j) {
                rt->toast_feed[j] = rt->toast_feed[j + 1];
            }
            rt->toast_feed_count--;
        } else {
            ++i;
        }
    }
    while (rt->toast_feed_count < 4 && rt->toast_queue_count > 0) {
        int dst = rt->toast_feed_count++;
        snprintf(rt->toast_feed[dst].title, sizeof(rt->toast_feed[dst].title), "%s", rt->toast_queue[0].title);
        snprintf(rt->toast_feed[dst].detail, sizeof(rt->toast_feed[dst].detail), "%s", rt->toast_queue[0].detail);
        rt->toast_feed[dst].kind = rt->toast_queue[0].kind;
        rt->toast_feed[dst].timer = 4.5f;
        for (int j = 0; j + 1 < rt->toast_queue_count; ++j) {
            rt->toast_queue[j] = rt->toast_queue[j + 1];
        }
        rt->toast_queue_count--;
    }
    if (rt->toast_feed_count < 4 && rt->toast_queue_count == 0 && rt->toast_overflow_count > 0) {
        int dst = rt->toast_feed_count++;
        snprintf(rt->toast_feed[dst].title, sizeof(rt->toast_feed[dst].title),
                 "+%d MORE AP NOTIFICATIONS", rt->toast_overflow_count);
        snprintf(rt->toast_feed[dst].detail, sizeof(rt->toast_feed[dst].detail),
                 "OPEN F1 -> ARCHIPELAGO LOG TO VIEW");
        rt->toast_feed[dst].kind = 0;
        rt->toast_feed[dst].timer = 4.0f;
        rt->toast_overflow_count = 0;
    }
    if (rt->toy_throw_timer > 0.0f) {
        rt->toy_throw_timer -= dt_sec;
        if (rt->toy_throw_timer < 0.0f) rt->toy_throw_timer = 0.0f;
    }
    if (rt->trophy_showcase_timer > 0.0f) {
        rt->trophy_showcase_timer -= dt_sec;
        if (rt->trophy_showcase_timer < 0.0f) rt->trophy_showcase_timer = 0.0f;
    }
    /* Agility runs a slightly brisker timing bar than Disc/Obedience */
    float meter_spd = ((rt->selected_contest % 3) == 1) ? 4.8f : 3.6f;
    rt->contest_meter_phase = 0.5f + 0.5f * sinf(rt->anim_time * meter_spd);
    if (rt->pet_sparkle > 0.0f) {
        rt->pet_sparkle -= dt_sec * 1.5f;
        if (rt->pet_sparkle < 0.0f) rt->pet_sparkle = 0.0f;
    }

    uint16_t pressed = (uint16_t)(in->keys_held & ~rt->prev_keys);
    bool touch_click = in->touch_down && !rt->prev_touch;
    rt->prev_keys = in->keys_held;
    rt->prev_touch = in->touch_down;

    /* Global PC Options / QoL overlay toggle on SELECT (suppressed while typing in text fields) */
    bool typing_active = rt->ap_panel_open || (rt->scene == SCENE_KENNEL_ADOPT);
    if ((pressed & PLATFORM_KEY_SELECT) && !typing_active) {
        rt->options_open = !rt->options_open;
        return;
    }

    /* In-Game Archipelago Panel input handling */
    if (rt->ap_panel_open) {
        char *edit_buf = NULL;
        size_t edit_cap = 0;
        if (rt->ap_panel_cursor == 1) { edit_buf = rt->ap_host_input; edit_cap = sizeof(rt->ap_host_input); }
        else if (rt->ap_panel_cursor == 2) { edit_buf = rt->ap_slot_input; edit_cap = sizeof(rt->ap_slot_input); }
        else if (rt->ap_panel_cursor == 3) { edit_buf = rt->ap_password_input; edit_cap = sizeof(rt->ap_password_input); }
        else if (rt->ap_panel_cursor == 5) { edit_buf = rt->ap_chat_input; edit_cap = sizeof(rt->ap_chat_input); }

        if (edit_buf) {
            if (in->text_backspace) {
                size_t l = strlen(edit_buf);
                if (l > 0) edit_buf[l - 1] = '\0';
            }
            for (uint8_t ci = 0; ci < in->text_len; ++ci) {
                size_t l = strlen(edit_buf);
                if (l + 1u < edit_cap) {
                    edit_buf[l] = in->text_input[ci];
                    edit_buf[l + 1] = '\0';
                }
            }
        }
        if (pressed & PLATFORM_KEY_UP) {
            rt->ap_panel_cursor = (rt->ap_panel_cursor + 6) % 7;
        } else if (pressed & PLATFORM_KEY_DOWN) {
            rt->ap_panel_cursor = (rt->ap_panel_cursor + 1) % 7;
        } else if ((pressed & PLATFORM_KEY_B) && !edit_buf) {
            rt->ap_panel_open = false;
        } else if (touch_click || in->text_enter || (pressed & PLATFORM_KEY_START)) {
            if (touch_click && in->touch_y >= 40u && in->touch_y <= 130u) {
                int r = (int)((in->touch_y - 40u) / 13u);
                if (r >= 0 && r < 7) rt->ap_panel_cursor = r;
            } else if (touch_click && (in->touch_y < 24u || in->touch_y > 176u)) {
                rt->ap_panel_open = false;
                return;
            }
            if (rt->ap_panel_cursor == 0) {
                rt->ap_solo_request = true;
                rt->ap_panel_open = false;
            } else if (rt->ap_panel_cursor == 4) {
                rt->ap_connect_request = true;
                rt->ap_panel_open = false;
            } else if (rt->ap_panel_cursor == 5) {
                rt->ap_chat_request = true;
            } else if (rt->ap_panel_cursor == 6) {
                rt->ap_disconnect_request = true;
                rt->ap_panel_open = false;
            }
        }
        return;
    }

    if (rt->options_open) {
        if (touch_click) {
            if (in->touch_y >= 34u && in->touch_y <= 164u) {
                int row = (int)((in->touch_y - 34u) / 10u);
                if (row >= 0 && row < 13) rt->options_cursor = row;
            } else {
                rt->options_open = false;
                return;
            }
        }
        if (pressed & PLATFORM_KEY_UP) {
            rt->options_cursor = (rt->options_cursor + 12) % 13;
        } else if (pressed & PLATFORM_KEY_DOWN) {
            rt->options_cursor = (rt->options_cursor + 1) % 13;
        } else if (pressed & PLATFORM_KEY_B) {
            rt->options_open = false;
        } else if (touch_click || (pressed & (PLATFORM_KEY_A | PLATFORM_KEY_START))) {
            switch (rt->options_cursor) {
            case 0: {
                int next = ((int)pc_cfg->compositor.layout + 1) % 3;
                pc_cfg->compositor.layout = (PlatformScreenLayout)next;
                rt->pc_options_dirty = true;
                scene_runtime_show_toast(rt, next == 0 ? "LAYOUT: STACKED" : (next == 1 ? "LAYOUT: SIDE-BY-SIDE" : "LAYOUT: 16:9 PIP"));
                break;
            }
            case 1: {
                int next = ((int)pc_cfg->aspect_mode + 1) % 4;
                pc_cfg->aspect_mode = (PcAspectMode)next;
                rt->pc_options_dirty = true;
                static const char *kAspectLabels[4] = {
                    "ASPECT: 4:3", "ASPECT: 16:9", "ASPECT: 21:9", "ASPECT: AUTO"
                };
                scene_runtime_show_toast(rt, kAspectLabels[next]);
                break;
            }
            case 2: {
                DsUpscalerMode next = (DsUpscalerMode)(((int)pc_cfg->compositor.upscaler + 1) % DS_UPSCALE_MODE_COUNT);
                pc_cfg->compositor.upscaler = next;
                rt->hud_2d_upscaler = next;
                rt->pc_options_dirty = true;
                char msg[64];
                snprintf(msg, sizeof(msg), "2D UPSCALER: %s", ds_upscaler_name(next));
                scene_runtime_show_toast(rt, msg);
                break;
            }
            case 3: {
                DsUpscalerMode next = (DsUpscalerMode)(((int)pc_cfg->tex_upscaler + 1) % DS_UPSCALE_MODE_COUNT);
                pc_cfg->tex_upscaler = next;
                rt->hud_3d_upscaler = next;
                rt->pc_options_dirty = true;
                char msg[64];
                snprintf(msg, sizeof(msg), "3D TEX UPSCALER: %s", ds_upscaler_name(next));
                scene_runtime_show_toast(rt, msg);
                break;
            }
            case 4: {
                int next_scale = pc_options_next_res_scale(pc_cfg->internal_res_scale);
                if (next_scale == 1) {
                    pc_cfg->anti_aliasing = !pc_cfg->anti_aliasing;
                }
                pc_cfg->internal_res_scale = next_scale;
                rt->hud_res_scale = next_scale;
                rt->hud_aa_enabled = pc_cfg->anti_aliasing;
                rt->pc_options_dirty = true;
                char msg[64];
                snprintf(msg, sizeof(msg), "3D RES: %dX  MSAA: %s",
                         next_scale, pc_cfg->anti_aliasing ? "4X ON" : "OFF");
                scene_runtime_show_toast(rt, msg);
                break;
            }
            case 5: {
                pc_cfg->target_fps = pc_options_next_fps(pc_cfg->target_fps);
                rt->hud_target_fps = pc_cfg->target_fps;
                rt->pc_options_dirty = true;
                char msg[64];
                if (pc_cfg->target_fps <= 0) snprintf(msg, sizeof(msg), "TARGET FPS: UNLIMITED");
                else snprintf(msg, sizeof(msg), "TARGET FPS: %d", pc_cfg->target_fps);
                scene_runtime_show_toast(rt, msg);
                break;
            }
            case 6:
                rt->bgm_muted = !rt->bgm_muted;
                rt->bgm_mute_dirty = true;
                scene_runtime_show_toast(rt, rt->bgm_muted ? "BGM: MUTED" : "BGM: ON");
                break;
            case 7:
                pc_rtc_skip_hours(pc_cfg, 1);
                scene_runtime_show_toast(rt, "RTC SKIPPED +1 HOUR!");
                break;
            case 8: {
                rt->current_acce_idx = (rt->current_acce_idx + 1) % 5;
                if (rt->acce_model_loaded) {
                    nsbmd_free(&rt->acce_model);
                    rt->acce_model_loaded = false;
                }
                if (kAccePaths[rt->current_acce_idx]) {
                    rt->acce_model_loaded = rom_load_nsbmd_model(kAccePaths[rt->current_acce_idx], &rt->acce_model);
                }
                scene_runtime_show_toast(rt, kAcceNames[rt->current_acce_idx]);
                break;
            }
            case 9: {
                int dog = rt->gs.selected_dog;
                DsVoiceCommand cmd = (DsVoiceCommand)rt->next_trick_idx;
                ds_mic_trigger_voice_command(ds_mic_get_state(), cmd);
                if (dog >= 0) game_poll_mic_trick(&rt->gs, dog);
                scene_runtime_show_toast(rt, ds_voice_command_name(cmd));
                rt->next_trick_idx++;
                if (rt->next_trick_idx >= DS_VOICE_CMD_COUNT) rt->next_trick_idx = DS_VOICE_CMD_CALL_DOG;
                break;
            }
            case 10: {
                PcRuntimePrefs prefs;
                prefs.enh = *pc_cfg;
                prefs.bgm_muted = rt->bgm_muted;
                bool ok_card = game_save_to_card(&rt->gs);
                bool ok_ini = pc_prefs_save_ini("nintendogs.ini", &prefs);
                if (rt->ap_hud_active) rt->ap_hint_requested = true;
                scene_runtime_show_toast(rt, (ok_card && ok_ini) ? "SAVED CARD & NINTENDOGS.INI!" : "SAVED CONFIG!");
                break;
            }
            case 11:
                rt->options_open = false;
                rt->ap_panel_open = true;
                break;
            case 12: {
                DsRetailSaveSummary sum;
                bool ok = ds_save_import_file("saves/nintendogs.sav", &rt->gs, &sum) ||
                          ds_save_import_file("saves/nintendogs.dsv", &rt->gs, &sum);
                if (ok) {
                    char imsg[80];
                    snprintf(imsg, sizeof(imsg), "IMPORTED DS SAVE: %u DOGS, $%u!", sum.dogs_imported, sum.cash_imported);
                    scene_runtime_show_toast(rt, imsg);
                    if (rt->gs.selected_dog >= 0) {
                        int bidx = (int)rt->gs.dogs[rt->gs.selected_dog].breed_id;
                        if (rt->dog_model_loaded) nsbmd_free(&rt->dog_model);
                        rt->dog_model_loaded = rom_load_nsbmd_model(breed_catalog_arc_path((uint8_t)bidx), &rt->dog_model);
                    }
                } else {
                    scene_runtime_show_toast(rt, "PUT SAVES/NINTENDOGS.SAV OR .DSV!");
                }
                rt->options_open = false;
                break;
            }
            }
        }
        return;
    }

    /* Global layout cycle on L button (Q key; suppressed while typing puppy name) */
    if ((pressed & PLATFORM_KEY_L) && rt->scene != SCENE_KENNEL_ADOPT) {
        int next = ((int)pc_cfg->compositor.layout + 1) % 3;
        pc_cfg->compositor.layout = (PlatformScreenLayout)next;
        rt->pc_options_dirty = true;
        const char *names[3] = {"Stacked", "Side-by-Side", "16:9 PiP"};
        printf("[Layout] Switched to %s\n", names[next]);
        fflush(stdout);
    }

    switch (rt->scene) {
    case SCENE_TITLE:
        if (touch_click || (pressed & (PLATFORM_KEY_A | PLATFORM_KEY_START))) {
            scene_runtime_switch(rt, SCENE_MAIN_MENU);
        }
        break;

    case SCENE_MAIN_MENU:
        if (pressed & PLATFORM_KEY_UP) {
            rt->menu_cursor = (rt->menu_cursor + 5) % 6;
        } else if (pressed & PLATFORM_KEY_DOWN) {
            rt->menu_cursor = (rt->menu_cursor + 1) % 6;
        } else if (pressed & PLATFORM_KEY_B) {
            scene_runtime_switch(rt, SCENE_TITLE);
        } else if (touch_click || (pressed & (PLATFORM_KEY_A | PLATFORM_KEY_START))) {
            int choice = rt->menu_cursor;
            if (touch_click) {
                /* Hit-test the exact centered retail cns_main_menu.narc OAM buttons:
                 *   Top-left (Shopping):      x < 128, y < 100 -> Shop
                 *   Top-right (Walk):         x >= 128, y < 100 -> Walk in Park
                 *   Bottom-left (Kennel):     x < 100, y >= 100 -> Kennel
                 *   Bottom-center (Contests): 100..195, y >= 100 -> Contests
                 *   Bottom-right (Home):      x >= 195, y >= 100 -> Home Room */
                if (in->touch_y < 100u) {
                    choice = (in->touch_x < 128u) ? 4 : 2;
                } else if (in->touch_x < 100u) {
                    choice = 0;
                } else if (in->touch_x < 195u) {
                    choice = 3;
                } else {
                    choice = 1;
                }
            }
            if (choice > 0 && rt->gs.selected_dog < 0) {
                game_adopt_puppy(&rt->gs, 0, "Biscuit");
            }
            static const InteractiveScene kTargets[6] = {
                SCENE_KENNEL_ADOPT, SCENE_HOME_ROOM, SCENE_WALK_MAP,
                SCENE_CONTEST_ARENA, SCENE_SHOP, SCENE_BATH_ROOM
            };
            scene_runtime_switch(rt, kTargets[choice % 6]);
        }
        break;

    case SCENE_KENNEL_ADOPT:
        /* Live keyboard puppy naming! */
        if (in->text_backspace) {
            size_t l = strlen(rt->puppy_name_input);
            if (l > 0) rt->puppy_name_input[l - 1] = '\0';
        }
        for (uint8_t ci = 0; ci < in->text_len; ++ci) {
            char ch = in->text_input[ci];
            size_t l = strlen(rt->puppy_name_input);
            if (((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                 (ch >= '0' && ch <= '9') || ch == ' ') &&
                l + 1u < sizeof(rt->puppy_name_input)) {
                rt->puppy_name_input[l] = ch;
                rt->puppy_name_input[l + 1] = '\0';
            }
        }
        if (touch_click && in->touch_y >= 172u) {
            int btn = (int)(in->touch_x / 64u);
            if (btn == 0)      pressed |= PLATFORM_KEY_DOWN;
            else if (btn == 1) pressed |= PLATFORM_KEY_START;
            else if (btn == 2) pressed |= PLATFORM_KEY_UP;
            else               pressed |= PLATFORM_KEY_B;
            touch_click = false;
        }
        /* Ignore letter-mapped gameplay hotkeys (A/B) when the user just typed a character */
        if (in->text_len > 0u) {
            pressed &= (uint16_t)~(PLATFORM_KEY_A | PLATFORM_KEY_B);
        }
        if (pressed & (PLATFORM_KEY_UP | PLATFORM_KEY_DOWN)) {
            int dir = (pressed & PLATFORM_KEY_UP) ? 1 : -1;
            rt->current_breed_idx = next_unlocked_breed(&rt->gs, rt->current_breed_idx, dir);
            if (rt->dog_model_loaded) nsbmd_free(&rt->dog_model);
            rt->dog_model_loaded = rom_load_nsbmd_model(breed_catalog_arc_path((uint8_t)rt->current_breed_idx), &rt->dog_model);
            scene_runtime_show_toast(rt, breed_catalog_name((uint8_t)rt->current_breed_idx));
        } else if (pressed & PLATFORM_KEY_B) {
            scene_runtime_switch(rt, SCENE_MAIN_MENU);
        } else if (touch_click || (pressed & (PLATFORM_KEY_A | PLATFORM_KEY_START))) {
            static const char *kPuppyNames[GAME_MAX_HOME_DOGS] = {"Biscuit", "Mochi", "Peanut"};
            int active_cnt = 0;
            for (int i = 0; i < GAME_MAX_HOME_DOGS; ++i) {
                if (rt->gs.dogs[i].active) active_cnt++;
            }
            if (active_cnt < GAME_MAX_HOME_DOGS) {
                const char *chosen_name = rt->puppy_name_input[0] ? rt->puppy_name_input : kPuppyNames[active_cnt];
                int slot = game_adopt_puppy(&rt->gs, (uint8_t)rt->current_breed_idx, chosen_name);
                if (slot >= 0) {
                    rt->gs.selected_dog = slot;
                    if (rt->companion_loaded[slot]) nsbmd_free(&rt->companion_models[slot]);
                    rt->companion_loaded[slot] = rom_load_nsbmd_model(
                        breed_catalog_arc_path((uint8_t)rt->current_breed_idx), &rt->companion_models[slot]);
                    play_retail_sfx(rt, 3, 880.0f);
                    char msg[64];
                    snprintf(msg, sizeof(msg), "ADOPTED %s! (%d/3 DOGS)", chosen_name, active_cnt + 1);
                    scene_runtime_show_toast(rt, msg);
                    snprintf(rt->puppy_name_input, sizeof(rt->puppy_name_input), "%s",
                             kPuppyNames[(active_cnt + 1) % GAME_MAX_HOME_DOGS]);
                }
            } else {
                scene_runtime_show_toast(rt, "HOME FULL (3/3 DOGS)!");
            }
            scene_runtime_switch(rt, SCENE_HOME_ROOM);
        }
        break;

    case SCENE_HOME_ROOM: {
        int dog = rt->gs.selected_dog;
        bool dock_clicked = false;
        if (touch_click && in->touch_y >= 172u && dog >= 0) {
            /* Bottom touch dock: 8 equal buttons across DS X 0..255 */
            int btn = (int)(in->touch_x / 32u);
            dock_clicked = true;
            if (btn == 0)      pressed |= PLATFORM_KEY_A;
            else if (btn == 1) scene_runtime_switch(rt, SCENE_BATH_ROOM);
            else if (btn == 2) pressed |= PLATFORM_KEY_X;
            else if (btn == 3) pressed |= PLATFORM_KEY_Y;
            else if (btn == 4) pressed |= PLATFORM_KEY_R;
            else if (btn == 5) pressed |= PLATFORM_KEY_START;
            else if (btn == 6) scene_runtime_switch(rt, SCENE_SHOP);
            else if (btn == 7) rt->options_open = true;
        }
        if (!dock_clicked && dog >= 0) {
            bool stroke_burst = adge_dog_ai_pet_stroke(&rt->dog_ai, in->touch_down, in->touch_x, in->touch_y);
            if (touch_click || stroke_burst) {
                game_pet_dog(&rt->gs, dog, stroke_burst ? 1.1f : 0.7f);
                play_retail_sfx(rt, 0, stroke_burst ? 740.0f : 660.0f);
                rt->pet_sparkle = 1.0f;
            } else if (in->touch_down) {
                rt->pet_sparkle = 0.8f;
            }
            int ai_clip = adge_dog_ai_step(&rt->dog_ai, dt_sec,
                                           rt->gs.dogs[dog].hunger,
                                           rt->gs.dogs[dog].affection,
                                           rt->toy_throw_timer > 0.0f,
                                           in->touch_down);
            if (rt->toy_throw_timer <= 0.0f && rt->pet_sparkle <= 0.2f) {
                rt->active_anim_idx = ai_clip;
            }
        }
        if (pressed & (PLATFORM_KEY_UP | PLATFORM_KEY_DOWN)) {
            int dir = (pressed & PLATFORM_KEY_UP) ? 1 : -1;
            rt->current_breed_idx = next_unlocked_breed(&rt->gs, rt->current_breed_idx, dir);
            if (rt->dog_model_loaded) nsbmd_free(&rt->dog_model);
            rt->dog_model_loaded = rom_load_nsbmd_model(breed_catalog_arc_path((uint8_t)rt->current_breed_idx), &rt->dog_model);
            scene_runtime_show_toast(rt, breed_catalog_name((uint8_t)rt->current_breed_idx));
            printf("[Breed] Switched 3D model to %s (%u verts, %u tex)\n",
                   breed_catalog_name((uint8_t)rt->current_breed_idx),
                   rt->dog_model.vertex_count, rt->dog_model.texture_count);
            fflush(stdout);
        }
        if ((pressed & PLATFORM_KEY_A) && dog >= 0) {
            if (rt->gs.inventory[0] == 0) rt->gs.inventory[0] = 3;
            game_feed_dog(&rt->gs, dog, 0);
            game_give_water(&rt->gs, dog);
            play_retail_sfx(rt, 1, 520.0f);
            scene_runtime_show_toast(rt, "FED AND WATERED!");
            printf("[Care] Fed & watered %s! (Hunger=%d, Thirst=%d)\n",
                   rt->gs.dogs[dog].name, rt->gs.dogs[dog].hunger, rt->gs.dogs[dog].thirst);
            fflush(stdout);
        }
        if ((pressed & PLATFORM_KEY_B) && dog >= 0) {
            game_brush_dog(&rt->gs, dog);
            game_wash_dog(&rt->gs, dog);
            printf("[Care] Brushed & washed %s! (Clean=%d)\n",
                   rt->gs.dogs[dog].name, rt->gs.dogs[dog].cleanliness);
            fflush(stdout);
        }
        if ((pressed & PLATFORM_KEY_X) && dog >= 0) {
            game_play_toy(&rt->gs, dog, 10);
            rt->pet_sparkle = 1.0f;
            rt->toy_throw_timer = 2.5f;
            play_retail_sfx(rt, 2, 740.0f);
            scene_runtime_show_toast(rt, "THREW TENNIS BALL!");
            printf("[Toy] Played Tennis Ball with %s! (Affection=%d, TP=%u)\n",
                   rt->gs.dogs[dog].name, rt->gs.dogs[dog].affection, rt->gs.trainer_points);
            fflush(stdout);
        }
        if ((pressed & PLATFORM_KEY_Y) && dog >= 0) {
            DsVoiceCommand cmd = (DsVoiceCommand)rt->next_trick_idx;
            ds_mic_trigger_voice_command(ds_mic_get_state(), cmd);
            game_poll_mic_trick(&rt->gs, dog);
            rt->active_anim_idx = (cmd == DS_VOICE_CMD_SIT) ? 6 :
                                  (cmd == DS_VOICE_CMD_LIE_DOWN) ? 7 :
                                  (cmd == DS_VOICE_CMD_ROLL_OVER) ? 8 :
                                  ((rt->active_anim_idx + 1) % 9);
            rt->pet_sparkle = 1.0f;
            printf("[No-Mic Trick] Command '%s' performed! (Level=%u/3, TP=%u)\n",
                   ds_voice_command_name(cmd),
                   rt->gs.dogs[dog].trick_level[cmd - 1],
                   rt->gs.trainer_points);
            fflush(stdout);
            rt->next_trick_idx++;
            if (rt->next_trick_idx >= DS_VOICE_CMD_COUNT) rt->next_trick_idx = DS_VOICE_CMD_SIT;
        }
        if (in->keys_held & PLATFORM_KEY_LEFT)  rt->camera_yaw -= 90.0f * dt_sec;
        if (in->keys_held & PLATFORM_KEY_RIGHT) rt->camera_yaw += 90.0f * dt_sec;
        if (pressed & PLATFORM_KEY_R) {
            scene_runtime_switch(rt, SCENE_WALK_MAP);
        }
        if (pressed & PLATFORM_KEY_START) {
            scene_runtime_switch(rt, SCENE_CONTEST_ARENA);
        }
        if (!rt->dog_model_loaded) {
            render_home_3d_puppy(rt);
        }
        break;
    }

    case SCENE_WALK_MAP:
        if (pressed & PLATFORM_KEY_B) {
            scene_runtime_switch(rt, SCENE_HOME_ROOM);
        } else if (touch_click || (pressed & (PLATFORM_KEY_A | PLATFORM_KEY_START))) {
            rt->walk_steps_taken++;
            play_retail_sfx(rt, 2, 600.0f);
            if (rt->walk_steps_taken >= 3) {
                int dog = rt->gs.selected_dog;
                if (dog >= 0) {
                    rt->gs.dogs[dog].stamina = 100;
                    GameWalkResult wr = game_go_walk(&rt->gs, dog, rt->walk_seed++);
                    char msg[96];
                    snprintf(msg, sizeof(msg), "WALK DONE! +%u BOXES +$%u +%u TP",
                             wr.presents_found, wr.cash_earned, wr.trainer_points_earned);
                    scene_runtime_show_toast(rt, msg);
                    printf("[Walk] %s\n", msg);
                    fflush(stdout);
                }
                scene_runtime_switch(rt, SCENE_HOME_ROOM);
            } else {
                scene_runtime_show_toast(rt, "FOUND PRESENT BOX ON WALK!");
            }
        }
        break;

    case SCENE_CONTEST_ARENA:
        if (pressed & PLATFORM_KEY_B) {
            scene_runtime_switch(rt, SCENE_HOME_ROOM);
        } else if (touch_click || (pressed & (PLATFORM_KEY_A | PLATFORM_KEY_START))) {
            int dog = rt->gs.selected_dog;
            if (dog >= 0) {
                /* Timing accuracy score: 100 at center (0.5), tapering toward edges.
                 * Obedience Trial adds a trick mastery bonus (+4 per learned trick level). */
                float dist = fabsf(rt->contest_meter_phase - 0.5f);
                int score = (int)(100.0f - dist * 160.0f);
                GameContestType ct = (GameContestType)(rt->selected_contest % GAME_CONTEST_COUNT);
                if (ct == GAME_CONTEST_OBEDIENCE) {
                    int trick_sum = 0;
                    for (int t = 0; t < GAME_TRICK_COUNT; ++t) trick_sum += rt->gs.dogs[dog].trick_level[t];
                    score += trick_sum * 4;
                    if (score > 100) score = 100;
                }
                if (score < 10) score = 10;

                rt->toy_throw_timer = 2.5f;
                if (ct == GAME_CONTEST_AGILITY) rt->active_anim_idx = 1; /* jump_a hurdle */
                int cls = 0;
                while (cls < GAME_CLASS_CHAMPIONSHIP && rt->gs.trophies[ct][cls] >= 2) cls++;
                GameContestResult cr = game_enter_contest(&rt->gs, dog, ct, (GameContestClass)cls, score);
                const char *cnames[3] = {"DISC", "AGILITY", "OBEDIENCE"};
                char msg[96];
                if (cr.entered) {
                    if (cr.placement == 1u) {
                        rt->trophy_showcase_timer = 3.5f;
                        play_retail_sfx(rt, 3, 920.0f);
                    } else {
                        play_retail_sfx(rt, 1, 520.0f);
                    }
                    snprintf(msg, sizeof(msg), "%s SCORE %d -> #%u! +$%u",
                             cnames[ct], score, cr.placement, cr.prize_cash);
                } else {
                    snprintf(msg, sizeof(msg), "%s LOCKED - NEED PERMIT!", cnames[ct]);
                }
                scene_runtime_show_toast(rt, msg);
                printf("[Contest] %s\n", msg);
                fflush(stdout);
                rt->selected_contest++;
                if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
                rt->room_model_loaded = rom_load_nsbmd_model(
                    kContestVenuePaths[rt->selected_contest % GAME_CONTEST_COUNT], &rt->room_model);
            }
        }
        break;

    case SCENE_SHOP:
        if (touch_click && in->touch_y >= 172u) {
            int btn = (int)(in->touch_x / 64u);
            if (btn == 0)      pressed |= PLATFORM_KEY_LEFT;
            else if (btn == 1) pressed |= PLATFORM_KEY_A;
            else if (btn == 2) pressed |= PLATFORM_KEY_RIGHT;
            else               pressed |= PLATFORM_KEY_B;
            touch_click = false;
        }
        if (pressed & (PLATFORM_KEY_UP | PLATFORM_KEY_DOWN | PLATFORM_KEY_LEFT | PLATFORM_KEY_RIGHT)) {
            int dir = (pressed & (PLATFORM_KEY_UP | PLATFORM_KEY_RIGHT)) ? 1 : 7;
            rt->shop_preview_room = (rt->shop_preview_room + dir) % 8;
            if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
            rt->room_model_loaded = rom_load_nsbmd_model(kRoomPaths[rt->shop_preview_room], &rt->room_model);
            scene_runtime_show_toast(rt, kRoomNames[rt->shop_preview_room]);
        } else if (pressed & PLATFORM_KEY_B) {
            scene_runtime_switch(rt, SCENE_HOME_ROOM);
        } else if (touch_click || (pressed & (PLATFORM_KEY_A | PLATFORM_KEY_START))) {
            if (game_buy_item(&rt->gs, (uint8_t)(40 + rt->shop_preview_room), 200u)) {
                rt->current_room_idx = rt->shop_preview_room;
                rt->gs.active_interior = (uint8_t)rt->current_room_idx;
                play_retail_sfx(rt, 3, 880.0f);
                scene_runtime_show_toast(rt, "INTERIOR PURCHASED & APPLIED!");
                scene_runtime_switch(rt, SCENE_HOME_ROOM);
            } else {
                scene_runtime_show_toast(rt, "NEED $200 FOR RENOVATION!");
            }
        }
        break;

    case SCENE_BATH_ROOM:
        if (pressed & PLATFORM_KEY_B) {
            scene_runtime_switch(rt, SCENE_HOME_ROOM);
        } else if (in->touch_down || (in->keys_held & PLATFORM_KEY_A)) {
            rt->pet_sparkle = 1.0f;
            rt->bath_scrub_progress += dt_sec * 45.0f;
            if (rt->bath_scrub_progress >= 100.0f) {
                rt->bath_scrub_progress = 100.0f;
                if (rt->gs.selected_dog >= 0) game_wash_dog(&rt->gs, rt->gs.selected_dog);
                play_retail_sfx(rt, 3, 960.0f);
                scene_runtime_show_toast(rt, "SPARKLING CLEAN! +20 TP");
                scene_runtime_switch(rt, SCENE_HOME_ROOM);
            }
        }
        break;
    }
}
