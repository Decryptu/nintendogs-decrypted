#include "scene_runtime.h"

#include "breed_catalog.h"
#include "ds_2d.h"
#include "ds_3d.h"
#include "ds_audio.h"
#include "hud_overlay.h"
#include "nitro.h"
#include "pc_config_io.h"
#include "rom_scene_loader.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static int16_t g_sfx_chime[2048];
static bool g_sfx_built = false;

static void play_ui_chime(float base_freq) {
    if (!g_sfx_built) {
        g_sfx_built = true;
    }
    for (int i = 0; i < 2048; ++i) {
        float t = (float)i / (float)DS_AUDIO_SAMPLE_RATE;
        float env = 1.0f - ((float)i / 2048.0f);
        g_sfx_chime[i] = (int16_t)(sinf(2.0f * 3.14159265f * base_freq * t) * 9000.0f * env);
    }
    ds_audio_play_pcm16(ds_audio_get_mixer(), -1, g_sfx_chime, 2048u,
                        DS_AUDIO_SAMPLE_RATE, 96, 64, false, 0u);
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
        rom_load_2d_narc_to_engine("/2D/main_menu.narc", 0, NULL);
        rom_load_2d_narc_to_engine("/2D/cns_main_menu.narc", 1, NULL);
        break;
    case SCENE_KENNEL_ADOPT:
        rom_load_2d_narc_to_engine("/2D/kennel_portal.narc", 0, NULL);
        rom_load_2d_narc_to_engine("/2D/kennel_choice.narc", 1, NULL);
        if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
        rt->room_model_loaded = rom_load_nsbmd_model("/Field/Kennel_1.nsbmd", &rt->room_model);
        break;
    case SCENE_HOME_ROOM:
        rom_load_2d_narc_to_engine("/2D/reform_mainbg_american.narc", 0, NULL);
        rom_load_2d_narc_to_engine("/2D/cns_home.narc", 1, NULL);
        if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
        rt->room_model_loaded = rom_load_nsbmd_model(kRoomPaths[rt->current_room_idx % 8], &rt->room_model);
        GX_SetVisiblePlane(GX_GetVisiblePlane() | GX_PLANEMASK_BG0);
        break;
    case SCENE_WALK_MAP:
        rt->walk_steps_taken = 0;
        rom_load_2d_narc_to_engine("/2D/map.narc", 0, NULL);
        rom_load_2d_narc_to_engine("/2D/map_00.narc", 1, NULL);
        if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
        rt->room_model_loaded = rom_load_nsbmd_model("/Field/Fld_Park1.nsbmd", &rt->room_model);
        break;
    case SCENE_CONTEST_ARENA:
        rt->contest_meter_phase = 0.0f;
        rom_load_2d_narc_to_engine("/2D/cns_compe_select.narc", 0, NULL);
        rom_load_2d_narc_to_engine("/2D/cns_dog_info_compe.narc", 1, NULL);
        if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
        rt->room_model_loaded = rom_load_nsbmd_model(
            kContestVenuePaths[rt->selected_contest % GAME_CONTEST_COUNT], &rt->room_model);
        break;
    case SCENE_SHOP:
        rt->shop_preview_room = rt->current_room_idx;
        rom_load_2d_narc_to_engine("/2D/shop_normal.narc", 0, NULL);
        rom_load_2d_narc_to_engine("/2D/shop_detail_normal.narc", 1, NULL);
        if (rt->room_model_loaded) nsbmd_free(&rt->room_model);
        rt->room_model_loaded = rom_load_nsbmd_model(kRoomPaths[rt->shop_preview_room % 8], &rt->room_model);
        break;
    case SCENE_BATH_ROOM:
        rt->bath_scrub_progress = 0.0f;
        rom_load_2d_narc_to_engine("/2D/cns_shower.narc", 0, NULL);
        rom_load_2d_narc_to_engine("/2D/cns_home.narc", 1, NULL);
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
    rt->next_trick_idx = (int)DS_VOICE_CMD_SIT;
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
        printf("Retail Anim/SFX: NSBCA=%d/6 clips loaded (hop_h + jump_a..e), SWAR[0]=%d/4 samples loaded\n",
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
    for (int ai = 0; ai < 6; ++ai) {
        if (rt->dog_anims_loaded[ai]) nsbca_free(&rt->dog_anims[ai]);
        rt->dog_anims_loaded[ai] = false;
    }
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

void scene_runtime_render_gl_3d(SceneRuntime *rt, const DsCompositorLayout *layout,
                                int window_h, float aspect) {
    bool is_3d_scene = (rt->scene == SCENE_HOME_ROOM || rt->scene == SCENE_KENNEL_ADOPT ||
                        rt->scene == SCENE_WALK_MAP || rt->scene == SCENE_CONTEST_ARENA ||
                        rt->scene == SCENE_SHOP || rt->scene == SCENE_BATH_ROOM);
    if (!rt || !layout || !is_3d_scene || !rt->dog_model_loaded) return;
    const DsScreenRect *r = &layout->bottom_rect;
    int gl_y = window_h - (r->y + r->h);

    float anim_y = 0.0f, anim_z = 0.0f;
    int aidx = rt->active_anim_idx % 6;
    if (rt->dog_anims_loaded[aidx]) {
        nsbca_sample_root(&rt->dog_anims[aidx], rt->anim_time * 30.0f, &anim_y, &anim_z);
    }
    float bob = anim_y + rt->pet_sparkle * 0.08f;
    float yaw = rt->camera_yaw + sinf(rt->anim_time * 0.8f) * 12.0f;

    if (rt->room_model_loaded) {
        nsbmd_draw_gl(&rt->room_model, r->x, gl_y, r->w, r->h,
                      aspect, yaw * 0.25f, 14.0f, 3.4f, -0.15f, false, true);
    }
    nsbmd_draw_gl_animated(&rt->dog_model, r->x, gl_y, r->w, r->h,
                           aspect, yaw, 12.0f, 2.5f, -0.10f + bob,
                           rt->anim_time, rt->pet_sparkle > 0.1f, !rt->room_model_loaded);

    /* Render companion puppies in the Home Room with their own distinct 3D breed models */
    if (rt->scene == SCENE_HOME_ROOM) {
        int extra_slot = 0;
        for (int i = 0; i < GAME_MAX_HOME_DOGS; ++i) {
            if (!rt->gs.dogs[i].active || i == rt->gs.selected_dog) continue;
            NsbmdModel *cm = rt->companion_loaded[i] ? &rt->companion_models[i] : &rt->dog_model;
            float side_yaw = yaw + ((extra_slot == 0) ? -35.0f : 35.0f);
            float side_zoom = (extra_slot == 0) ? 3.5f : 3.9f;
            nsbmd_draw_gl_animated(cm, r->x, gl_y, r->w, r->h,
                                   aspect, side_yaw, 14.0f, side_zoom, -0.22f + bob * 0.5f,
                                   rt->anim_time + (float)(extra_slot + 1) * 1.1f, false, false);
            extra_slot++;
        }
    }
    if (rt->acce_model_loaded && rt->current_acce_idx > 0) {
        float acc_y = (rt->current_acce_idx == 4) ? (-0.05f + bob) : (0.36f + bob);
        nsbmd_draw_gl(&rt->acce_model, r->x, gl_y, r->w, r->h,
                      aspect, yaw, 12.0f, 3.6f, acc_y, false, false);
    }

    if (rt->toy_model_loaded && rt->toy_throw_timer > 0.0f) {
        float phase = (2.5f - rt->toy_throw_timer) / 2.5f;
        float arc_y = fabsf(sinf(phase * 3.14159265f * 3.0f)) * 0.55f * (1.0f - phase * 0.5f);
        float spin = phase * 720.0f;
        NsbmdModel *prop = (rt->scene == SCENE_CONTEST_ARENA && rt->disc_model_loaded)
                               ? &rt->disc_model : &rt->toy_model;
        nsbmd_draw_gl(prop, r->x, gl_y, r->w, r->h,
                      aspect, spin, 20.0f, 3.8f, -0.35f + arc_y, false, false);
    }
    if (rt->trophy_model_loaded && rt->trophy_showcase_timer > 0.0f) {
        nsbmd_draw_gl(&rt->trophy_model, r->x, gl_y, r->w, r->h,
                      aspect, rt->anim_time * 120.0f, 15.0f, 3.0f, 0.25f, true, false);
    }
    if (rt->scene == SCENE_BATH_ROOM && rt->sponge_model_loaded && rt->pet_sparkle > 0.05f) {
        float sx = sinf(rt->anim_time * 12.0f) * 0.2f;
        nsbmd_draw_gl(&rt->sponge_model, r->x, gl_y, r->w, r->h,
                      aspect, rt->anim_time * 90.0f, 10.0f, 2.2f, 0.15f + sx, false, false);
    }
}

static void play_retail_sfx(const SceneRuntime *rt, int slot, float fallback_hz) {
    if (rt && slot >= 0 && slot < 4 && rt->rom_sfx_pcm[slot] && rt->rom_sfx_samples[slot] > 0u) {
        ds_audio_play_pcm16(ds_audio_get_mixer(), -1, rt->rom_sfx_pcm[slot],
                            rt->rom_sfx_samples[slot], rt->rom_sfx_rate[slot], 110, 64, false, 0u);
    } else {
        play_ui_chime(fallback_hz);
    }
}

void scene_runtime_show_toast(SceneRuntime *rt, const char *msg) {
    if (!rt || !msg) return;
    strncpy(rt->toast_text, msg, sizeof(rt->toast_text) - 1);
    rt->toast_text[sizeof(rt->toast_text) - 1] = '\0';
    rt->toast_timer = 3.0f;
}

void scene_runtime_set_ap_hud(SceneRuntime *rt, bool active, bool is_solo,
                              int disc_p, int agility_p, int obedience_p,
                              uint32_t checks, bool goal_done) {
    if (!rt) return;
    rt->ap_hud_active = active;
    rt->ap_hud_solo = is_solo;
    rt->ap_disc_permits = disc_p;
    rt->ap_agility_permits = agility_p;
    rt->ap_obedience_permits = obedience_p;
    rt->ap_checked_locations = checks;
    rt->ap_goal_done = goal_done;
}

void scene_runtime_render_gl_hud(const SceneRuntime *rt, int window_w, int window_h) {
    if (!rt || window_w <= 0 || window_h <= 0) return;

    hud_begin_gl(window_w, window_h);

    /* Top-left status panel */
    static const char *kSceneNames[8] = {
        "TITLE SCREEN", "MAIN MENU", "KENNEL", "HOME ROOM",
        "WALK PARK", "CONTEST ARENA", "INTERIOR SHOP", "BATH ROOM"
    };
    const char *sname = kSceneNames[(int)rt->scene % 8];

    float panel_h = (rt->scene == SCENE_HOME_ROOM) ? 126.0f : 44.0f;
    hud_draw_rect(12.0f, 12.0f, 380.0f, panel_h, 0.06f, 0.08f, 0.11f, 0.78f);
    hud_draw_text(22.0f, 22.0f, 2.0f, sname, 0.35f, 0.88f, 0.76f, 1.0f);

    if (rt->scene == SCENE_HOME_ROOM && rt->gs.selected_dog >= 0) {
        const GameDog *d = &rt->gs.dogs[rt->gs.selected_dog];
        char line[96];
        snprintf(line, sizeof(line), "%s | %s | $%u | %u TP",
                 d->name, kRoomNames[rt->current_room_idx % 8], rt->gs.cash, rt->gs.trainer_points);
        hud_draw_text(22.0f, 44.0f, 1.6f, line, 0.95f, 0.96f, 0.98f, 1.0f);

        hud_draw_text(22.0f, 66.0f, 1.4f, "FOOD", 0.8f, 0.85f, 0.9f, 1.0f);
        hud_draw_bar(64.0f, 66.0f, 105.0f, 10.0f, (float)d->hunger / 100.0f, 0.95f, 0.65f, 0.25f);
        hud_draw_text(182.0f, 66.0f, 1.4f, "CLEAN", 0.8f, 0.85f, 0.9f, 1.0f);
        hud_draw_bar(236.0f, 66.0f, 138.0f, 10.0f, (float)d->cleanliness / 100.0f, 0.35f, 0.78f, 0.98f);

        hud_draw_text(22.0f, 86.0f, 1.4f, "LOVE", 0.8f, 0.85f, 0.9f, 1.0f);
        hud_draw_bar(64.0f, 86.0f, 310.0f, 10.0f, (float)d->affection / 1000.0f, 0.96f, 0.42f, 0.62f);

        /* Live PC Microphone / No-Mic Fallback level meter */
        float mic_lvl = ds_mic_get_rms_level(ds_mic_get_state(), 256u) * 3.0f;
        hud_draw_text(22.0f, 106.0f, 1.4f, "MIC", 0.8f, 0.85f, 0.9f, 1.0f);
        hud_draw_bar(64.0f, 106.0f, 310.0f, 10.0f, mic_lvl, 0.35f, 0.92f, 0.55f);
    }

    /* Interactive Contest Accuracy Meter */
    if (rt->scene == SCENE_CONTEST_ARENA) {
        float mw = 360.0f;
        float mx = ((float)window_w - mw) * 0.5f;
        float my = (float)window_h - 86.0f;
        hud_draw_rect(mx - 10.0f, my - 24.0f, mw + 20.0f, 50.0f, 0.06f, 0.08f, 0.11f, 0.84f);
        hud_draw_text(mx, my - 18.0f, 1.5f, "TIMING METER - CLICK/ENTER AT GREEN CENTER!", 0.95f, 0.96f, 0.98f, 1.0f);
        hud_draw_rect(mx, my, mw, 18.0f, 0.18f, 0.20f, 0.24f, 0.95f);
        /* Green sweet spot in center */
        hud_draw_rect(mx + mw * 0.40f, my, mw * 0.20f, 18.0f, 0.20f, 0.80f, 0.45f, 0.90f);
        /* Moving cursor */
        float cursor_x = mx + rt->contest_meter_phase * (mw - 8.0f);
        hud_draw_rect(cursor_x, my - 2.0f, 8.0f, 22.0f, 1.0f, 0.95f, 0.25f, 1.0f);
    }

    /* Interactive Main Menu Selection Panel */
    if (rt->scene == SCENE_MAIN_MENU) {
        static const char *kMenuItems[6] = {
            "1. KENNEL - ADOPT PUPPY",
            "2. HOME ROOM",
            "3. WALK IN PARK",
            "4. CONTEST ARENA",
            "5. INTERIOR SHOP",
            "6. BATH ROOM"
        };
        hud_draw_rect(36.0f, 76.0f, 340.0f, 214.0f, 0.06f, 0.08f, 0.12f, 0.88f);
        for (int i = 0; i < 6; ++i) {
            float by = 88.0f + (float)i * 32.0f;
            if (i == rt->menu_cursor) {
                hud_draw_rect(44.0f, by - 4.0f, 324.0f, 26.0f, 0.18f, 0.45f, 0.38f, 0.92f);
            }
            hud_draw_text(54.0f, by + 2.0f, 1.7f, kMenuItems[i], 0.96f, 0.98f, 1.0f, 1.0f);
        }
    }

    /* Interactive Shop & Bath Room HUD */
    if (rt->scene == SCENE_SHOP) {
        char sline[96];
        snprintf(sline, sizeof(sline), "PREVIEW: %s ($200) | CASH: $%u",
                 kRoomNames[rt->shop_preview_room % 8], rt->gs.cash);
        hud_draw_rect(12.0f, 62.0f, 440.0f, 36.0f, 0.06f, 0.08f, 0.12f, 0.86f);
        hud_draw_text(22.0f, 72.0f, 1.6f, sline, 0.98f, 0.92f, 0.55f, 1.0f);
    }
    if (rt->scene == SCENE_BATH_ROOM) {
        float bw = 320.0f;
        float bx = ((float)window_w - bw) * 0.5f;
        float by = (float)window_h - 80.0f;
        hud_draw_rect(bx - 10.0f, by - 24.0f, bw + 20.0f, 44.0f, 0.06f, 0.08f, 0.11f, 0.84f);
        hud_draw_text(bx, by - 18.0f, 1.5f, "HOLD CLICK TO SCRUB WITH SPONGE!", 0.95f, 0.96f, 0.98f, 1.0f);
        hud_draw_bar(bx, by, bw, 14.0f, rt->bath_scrub_progress / 100.0f, 0.35f, 0.82f, 0.98f);
    }

    /* Interactive Walk Progress Bar */
    if (rt->scene == SCENE_WALK_MAP) {
        float ww = 320.0f;
        float wx = ((float)window_w - ww) * 0.5f;
        float wy = (float)window_h - 80.0f;
        hud_draw_rect(wx - 10.0f, wy - 24.0f, ww + 20.0f, 44.0f, 0.06f, 0.08f, 0.11f, 0.84f);
        hud_draw_text(wx, wy - 18.0f, 1.5f, "PARK WALK - CLICK/ENTER FOR PRESENT BOXES!", 0.95f, 0.96f, 0.98f, 1.0f);
        hud_draw_bar(wx, wy, ww, 14.0f, (float)rt->walk_steps_taken / 3.0f, 0.35f, 0.88f, 0.65f);
    }

    /* Archipelago Live Tracker Pill (below top-left panel when active) */
    if (rt->ap_hud_active) {
        char ap_line[96];
        snprintf(ap_line, sizeof(ap_line), "AP %s | D:%d A:%d O:%d | CHK:%u%s",
                 rt->ap_hud_solo ? "SOLO" : "LIVE",
                 rt->ap_disc_permits, rt->ap_agility_permits, rt->ap_obedience_permits,
                 rt->ap_checked_locations,
                 rt->ap_goal_done ? " [GOAL!]" : "");
        hud_draw_rect(12.0f, panel_h + 18.0f, 380.0f, 28.0f,
                      rt->ap_goal_done ? 0.14f : 0.12f,
                      rt->ap_goal_done ? 0.34f : 0.10f,
                      0.24f, 0.88f);
        hud_draw_text(22.0f, panel_h + 26.0f, 1.5f, ap_line, 0.78f, 0.92f, 1.0f, 1.0f);
    }

    /* Bottom controls bar + clickable mouse/touch Quick-Action Dock in Home Room */
    hud_draw_rect(0.0f, (float)window_h - 36.0f, (float)window_w, 36.0f, 0.05f, 0.07f, 0.10f, 0.86f);
    if (rt->scene == SCENE_HOME_ROOM) {
        static const char *kDockLabels[8] = {
            "FEED", "WASH", "BALL", "TRICK", "WALK", "CONTEST", "SHOP", "OPTIONS"
        };
        float bw = (float)window_w / 8.0f;
        for (int i = 0; i < 8; ++i) {
            float bx = (float)i * bw + 4.0f;
            hud_draw_rect(bx, (float)window_h - 32.0f, bw - 8.0f, 28.0f, 0.14f, 0.24f, 0.30f, 0.90f);
            hud_draw_text(bx + 10.0f, (float)window_h - 23.0f, 1.5f, kDockLabels[i], 0.95f, 0.98f, 1.0f, 1.0f);
        }
    } else if (rt->scene == SCENE_KENNEL_ADOPT || rt->scene == SCENE_SHOP) {
        const char *kSubDock[4] = {
            (rt->scene == SCENE_KENNEL_ADOPT) ? "PREV BREED" : "PREV ROOM",
            (rt->scene == SCENE_KENNEL_ADOPT) ? "ADOPT PUPPY" : "BUY ($200)",
            (rt->scene == SCENE_KENNEL_ADOPT) ? "NEXT BREED" : "NEXT ROOM",
            "BACK"
        };
        float bw = (float)window_w / 4.0f;
        for (int i = 0; i < 4; ++i) {
            float bx = (float)i * bw + 6.0f;
            hud_draw_rect(bx, (float)window_h - 32.0f, bw - 12.0f, 28.0f, 0.14f, 0.26f, 0.30f, 0.90f);
            hud_draw_text(bx + 14.0f, (float)window_h - 23.0f, 1.5f, kSubDock[i], 0.96f, 0.98f, 1.0f, 1.0f);
        }
    } else {
        const char *hint = "CLICK/ENTER: CONTINUE  |  BACKSPACE: OPTIONS  |  Q: LAYOUT";
        hud_draw_text(14.0f, (float)window_h - 23.0f, 1.5f, hint, 0.86f, 0.90f, 0.94f, 0.95f);
    }

    /* In-Game PC Options / QoL / No-Mic Trick Picker Modal Overlay */
    if (rt->options_open) {
        float ow = 460.0f, oh = 296.0f;
        float ox = ((float)window_w - ow) * 0.5f;
        float oy = ((float)window_h - oh) * 0.5f;
        hud_draw_rect(ox, oy, ow, oh, 0.05f, 0.07f, 0.11f, 0.94f);
        hud_draw_text(ox + 16.0f, oy + 14.0f, 1.9f, "PC OPTIONS / QOL / NO-MIC TRICKS", 0.35f, 0.88f, 0.76f, 1.0f);

        char opt_lines[8][72];
        snprintf(opt_lines[0], sizeof(opt_lines[0]), "1. CYCLE SCREEN LAYOUT (PIP/STACKED/SIDE)");
        snprintf(opt_lines[1], sizeof(opt_lines[1]), "2. CYCLE ASPECT RATIO (16:9 / 21:9 / 4:3)");
        snprintf(opt_lines[2], sizeof(opt_lines[2]), "3. TOGGLE TARGET FPS (60 / 30)");
        snprintf(opt_lines[3], sizeof(opt_lines[3]), "4. BGM MUSIC: %s", rt->bgm_muted ? "MUTED" : "ON");
        snprintf(opt_lines[4], sizeof(opt_lines[4]), "5. RTC TIME SKIP (+1 HOUR)");
        snprintf(opt_lines[5], sizeof(opt_lines[5]), "6. DOG ACCESSORY: %s", kAcceNames[rt->current_acce_idx % 5]);
        snprintf(opt_lines[6], sizeof(opt_lines[6]), "7. NO-MIC TRICK: %s",
                 ds_voice_command_name((DsVoiceCommand)rt->next_trick_idx));
        snprintf(opt_lines[7], sizeof(opt_lines[7]), "8. SAVE CARD + NINTENDOGS.INI");

        for (int i = 0; i < 8; ++i) {
            float ry = oy + 46.0f + (float)i * 29.0f;
            if (i == rt->options_cursor) {
                hud_draw_rect(ox + 10.0f, ry - 4.0f, ow - 20.0f, 24.0f, 0.18f, 0.45f, 0.38f, 0.92f);
            }
            hud_draw_text(ox + 18.0f, ry + 2.0f, 1.5f, opt_lines[i], 0.96f, 0.98f, 1.0f, 1.0f);
        }
    }

    /* Top-center toast notification */
    if (rt->toast_timer > 0.0f && rt->toast_text[0] != '\0') {
        float tw = 440.0f;
        float tx = ((float)window_w - tw) * 0.5f;
        hud_draw_rect(tx, 14.0f, tw, 34.0f, 0.10f, 0.28f, 0.24f, 0.92f);
        hud_draw_text(tx + 14.0f, 24.0f, 1.7f, rt->toast_text, 0.98f, 1.0f, 0.98f, 1.0f);
    }

    hud_end_gl();
}

void scene_runtime_update(SceneRuntime *rt, const PlatformInputState *in,
                          PcEnhancementConfig *pc_cfg, float dt_sec) {
    rt->anim_time += dt_sec;
    if (rt->toast_timer > 0.0f) {
        rt->toast_timer -= dt_sec;
        if (rt->toast_timer < 0.0f) rt->toast_timer = 0.0f;
    }
    if (rt->toy_throw_timer > 0.0f) {
        rt->toy_throw_timer -= dt_sec;
        if (rt->toy_throw_timer < 0.0f) rt->toy_throw_timer = 0.0f;
    }
    if (rt->trophy_showcase_timer > 0.0f) {
        rt->trophy_showcase_timer -= dt_sec;
        if (rt->trophy_showcase_timer < 0.0f) rt->trophy_showcase_timer = 0.0f;
    }
    rt->contest_meter_phase = 0.5f + 0.5f * sinf(rt->anim_time * 3.6f);
    if (rt->pet_sparkle > 0.0f) {
        rt->pet_sparkle -= dt_sec * 1.5f;
        if (rt->pet_sparkle < 0.0f) rt->pet_sparkle = 0.0f;
    }

    uint16_t pressed = (uint16_t)(in->keys_held & ~rt->prev_keys);
    bool touch_click = in->touch_down && !rt->prev_touch;
    rt->prev_keys = in->keys_held;
    rt->prev_touch = in->touch_down;

    /* Global PC Options / QoL overlay toggle on SELECT (Backspace) */
    if (pressed & PLATFORM_KEY_SELECT) {
        rt->options_open = !rt->options_open;
        return;
    }

    if (rt->options_open) {
        if (touch_click) {
            /* Map DS touch Y across centered options modal to rows 0..7, or close if outside */
            if (in->touch_y >= 54u && in->touch_y <= 146u) {
                int row = (int)((in->touch_y - 54u) / 11u);
                if (row >= 0 && row < 8) rt->options_cursor = row;
            } else {
                rt->options_open = false;
                return;
            }
        }
        if (pressed & PLATFORM_KEY_UP) {
            rt->options_cursor = (rt->options_cursor + 7) % 8;
        } else if (pressed & PLATFORM_KEY_DOWN) {
            rt->options_cursor = (rt->options_cursor + 1) % 8;
        } else if (pressed & PLATFORM_KEY_B) {
            rt->options_open = false;
        } else if (touch_click || (pressed & (PLATFORM_KEY_A | PLATFORM_KEY_START))) {
            switch (rt->options_cursor) {
            case 0: {
                int next = ((int)pc_cfg->compositor.layout + 1) % 3;
                pc_cfg->compositor.layout = (PlatformScreenLayout)next;
                scene_runtime_show_toast(rt, next == 0 ? "LAYOUT: STACKED" : (next == 1 ? "LAYOUT: SIDE-BY-SIDE" : "LAYOUT: 16:9 PIP"));
                break;
            }
            case 1: {
                int next = ((int)pc_cfg->aspect_mode + 1) % 3;
                pc_cfg->aspect_mode = (PcAspectMode)next;
                scene_runtime_show_toast(rt, next == 0 ? "ASPECT: 4:3" : (next == 1 ? "ASPECT: 16:9" : "ASPECT: 21:9"));
                break;
            }
            case 2:
                pc_cfg->target_fps = (pc_cfg->target_fps >= 60) ? 30 : 60;
                scene_runtime_show_toast(rt, pc_cfg->target_fps >= 60 ? "TARGET: 60 FPS" : "TARGET: 30 FPS");
                break;
            case 3:
                rt->bgm_muted = !rt->bgm_muted;
                rt->bgm_mute_dirty = true;
                scene_runtime_show_toast(rt, rt->bgm_muted ? "BGM: MUTED" : "BGM: ON");
                break;
            case 4:
                pc_rtc_skip_hours(pc_cfg, 1);
                scene_runtime_show_toast(rt, "RTC SKIPPED +1 HOUR!");
                break;
            case 5: {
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
            case 6: {
                int dog = rt->gs.selected_dog;
                DsVoiceCommand cmd = (DsVoiceCommand)rt->next_trick_idx;
                ds_mic_trigger_voice_command(ds_mic_get_state(), cmd);
                if (dog >= 0) game_poll_mic_trick(&rt->gs, dog);
                scene_runtime_show_toast(rt, ds_voice_command_name(cmd));
                rt->next_trick_idx++;
                if (rt->next_trick_idx >= DS_VOICE_CMD_COUNT) rt->next_trick_idx = DS_VOICE_CMD_CALL_DOG;
                break;
            }
            case 7: {
                PcRuntimePrefs prefs;
                prefs.enh = *pc_cfg;
                prefs.bgm_muted = rt->bgm_muted;
                bool ok_card = game_save_to_card(&rt->gs);
                bool ok_ini = pc_prefs_save_ini("nintendogs.ini", &prefs);
                if (rt->ap_hud_active) rt->ap_hint_requested = true;
                scene_runtime_show_toast(rt, (ok_card && ok_ini) ? "SAVED CARD & NINTENDOGS.INI!" : "SAVED CONFIG!");
                break;
            }
            }
        }
        return;
    }

    /* Global layout cycle on L button (Q key) */
    if (pressed & PLATFORM_KEY_L) {
        int next = ((int)pc_cfg->compositor.layout + 1) % 3;
        pc_cfg->compositor.layout = (PlatformScreenLayout)next;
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
            if (touch_click && in->touch_y >= 20 && in->touch_y <= 150) {
                /* Map DS touch Y directly to the 6 menu rows */
                int row = (in->touch_y - 20) / 22;
                if (row >= 0 && row < 6) choice = row;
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
        if (touch_click && in->touch_y >= 172u) {
            int btn = (int)(in->touch_x / 64u);
            if (btn == 0)      pressed |= PLATFORM_KEY_DOWN;
            else if (btn == 1) pressed |= PLATFORM_KEY_A;
            else if (btn == 2) pressed |= PLATFORM_KEY_UP;
            else               pressed |= PLATFORM_KEY_B;
            touch_click = false;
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
                int slot = game_adopt_puppy(&rt->gs, (uint8_t)rt->current_breed_idx, kPuppyNames[active_cnt]);
                if (slot >= 0) {
                    rt->gs.selected_dog = slot;
                    if (rt->companion_loaded[slot]) nsbmd_free(&rt->companion_models[slot]);
                    rt->companion_loaded[slot] = rom_load_nsbmd_model(
                        breed_catalog_arc_path((uint8_t)rt->current_breed_idx), &rt->companion_models[slot]);
                    play_retail_sfx(rt, 3, 880.0f);
                    char msg[64];
                    snprintf(msg, sizeof(msg), "ADOPTED %s! (%d/3 DOGS)", kPuppyNames[active_cnt], active_cnt + 1);
                    scene_runtime_show_toast(rt, msg);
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
        if (!dock_clicked && in->touch_down && dog >= 0) {
            if (touch_click) {
                game_pet_dog(&rt->gs, dog, 0.9f);
                play_retail_sfx(rt, 0, 660.0f);
                printf("[Pet] You petted %s! (Affection=%d, TP=%u)\n",
                       rt->gs.dogs[dog].name, rt->gs.dogs[dog].affection, rt->gs.trainer_points);
                fflush(stdout);
            }
            rt->pet_sparkle = 1.0f;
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
            rt->active_anim_idx = (rt->active_anim_idx + 1) % 6;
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
        if (pressed & PLATFORM_KEY_SELECT) {
            if (game_save_to_card(&rt->gs)) {
                scene_runtime_show_toast(rt, "SAVED TO NITRO CARD!");
                printf("[Save] Saved game state to Nitro CARD.\n");
            } else {
                scene_runtime_show_toast(rt, "SAVE FAILED!");
            }
            fflush(stdout);
        }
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
                /* Timing accuracy score: 100 at center (0.5), tapering toward edges */
                float dist = fabsf(rt->contest_meter_phase - 0.5f);
                int score = (int)(100.0f - dist * 160.0f);
                if (score < 10) score = 10;

                rt->toy_throw_timer = 2.5f;
                GameContestType ct = (GameContestType)(rt->selected_contest % GAME_CONTEST_COUNT);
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
