#include "scene_runtime.h"

#include "ds_2d.h"
#include "ds_3d.h"
#include "ds_audio.h"
#include "nitro.h"
#include "rom_scene_loader.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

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

void scene_runtime_switch(SceneRuntime *rt, InteractiveScene next_scene) {
    rt->scene = next_scene;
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
        break;
    case SCENE_HOME_ROOM:
        rom_load_2d_narc_to_engine("/2D/reform_mainbg_american.narc", 0, NULL);
        rom_load_2d_narc_to_engine("/2D/cns_home.narc", 1, NULL);
        GX_SetVisiblePlane(GX_GetVisiblePlane() | GX_PLANEMASK_BG0);
        break;
    case SCENE_WALK_MAP:
        rom_load_2d_narc_to_engine("/2D/map.narc", 0, NULL);
        rom_load_2d_narc_to_engine("/2D/map_00.narc", 1, NULL);
        break;
    case SCENE_CONTEST_ARENA:
        rom_load_2d_narc_to_engine("/2D/cns_compe_select.narc", 0, NULL);
        rom_load_2d_narc_to_engine("/2D/cns_dog_info_compe.narc", 1, NULL);
        break;
    }

    print_controls_for_scene(rt);
}

void scene_runtime_init(SceneRuntime *rt, bool rom_mounted) {
    memset(rt, 0, sizeof(*rt));
    game_state_init(&rt->gs);
    rt->walk_seed = 1u;
    rt->next_trick_idx = (int)DS_VOICE_CMD_SIT;
    if (rom_mounted) {
        scene_runtime_switch(rt, SCENE_TITLE);
    }
}

void scene_runtime_update(SceneRuntime *rt, const PlatformInputState *in,
                          PcEnhancementConfig *pc_cfg, float dt_sec) {
    rt->anim_time += dt_sec;
    if (rt->pet_sparkle > 0.0f) {
        rt->pet_sparkle -= dt_sec * 1.5f;
        if (rt->pet_sparkle < 0.0f) rt->pet_sparkle = 0.0f;
    }

    uint16_t pressed = (uint16_t)(in->keys_held & ~rt->prev_keys);
    bool touch_click = in->touch_down && !rt->prev_touch;
    rt->prev_keys = in->keys_held;
    rt->prev_touch = in->touch_down;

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
        if (pressed & PLATFORM_KEY_B) {
            scene_runtime_switch(rt, SCENE_TITLE);
        } else if (pressed & PLATFORM_KEY_X) {
            scene_runtime_switch(rt, SCENE_KENNEL_ADOPT);
        } else if (pressed & PLATFORM_KEY_Y) {
            if (rt->gs.selected_dog < 0) game_adopt_puppy(&rt->gs, 0, "Biscuit");
            scene_runtime_switch(rt, SCENE_HOME_ROOM);
        } else if (pressed & PLATFORM_KEY_R) {
            if (rt->gs.selected_dog < 0) game_adopt_puppy(&rt->gs, 0, "Biscuit");
            scene_runtime_switch(rt, SCENE_WALK_MAP);
        } else if (touch_click || (pressed & (PLATFORM_KEY_A | PLATFORM_KEY_START))) {
            if (rt->gs.selected_dog < 0) scene_runtime_switch(rt, SCENE_KENNEL_ADOPT);
            else                         scene_runtime_switch(rt, SCENE_HOME_ROOM);
        }
        break;

    case SCENE_KENNEL_ADOPT:
        if (pressed & PLATFORM_KEY_B) {
            scene_runtime_switch(rt, SCENE_MAIN_MENU);
        } else if (touch_click || (pressed & (PLATFORM_KEY_A | PLATFORM_KEY_START))) {
            if (rt->gs.selected_dog < 0) {
                game_adopt_puppy(&rt->gs, 0, "Biscuit");
                printf("[Kennel] Adopted Miniature Dachshund 'Biscuit'!\n");
            }
            scene_runtime_switch(rt, SCENE_HOME_ROOM);
        }
        break;

    case SCENE_HOME_ROOM: {
        int dog = rt->gs.selected_dog;
        if (in->touch_down && dog >= 0) {
            if (touch_click) {
                game_pet_dog(&rt->gs, dog, 0.9f);
                printf("[Pet] You petted %s! (Affection=%d, TP=%u)\n",
                       rt->gs.dogs[dog].name, rt->gs.dogs[dog].affection, rt->gs.trainer_points);
                fflush(stdout);
            }
            rt->pet_sparkle = 1.0f;
        }
        if ((pressed & PLATFORM_KEY_A) && dog >= 0) {
            if (rt->gs.inventory[0] == 0) rt->gs.inventory[0] = 3;
            game_feed_dog(&rt->gs, dog, 0);
            game_give_water(&rt->gs, dog);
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
            printf("[Toy] Played Tennis Ball with %s! (Affection=%d, TP=%u)\n",
                   rt->gs.dogs[dog].name, rt->gs.dogs[dog].affection, rt->gs.trainer_points);
            fflush(stdout);
        }
        if ((pressed & PLATFORM_KEY_Y) && dog >= 0) {
            DsVoiceCommand cmd = (DsVoiceCommand)rt->next_trick_idx;
            ds_mic_trigger_voice_command(ds_mic_get_state(), cmd);
            game_poll_mic_trick(&rt->gs, dog);
            printf("[No-Mic Trick] Command '%s' performed! (Level=%u/3, TP=%u)\n",
                   ds_voice_command_name(cmd),
                   rt->gs.dogs[dog].trick_level[cmd - 1],
                   rt->gs.trainer_points);
            fflush(stdout);
            rt->next_trick_idx++;
            if (rt->next_trick_idx >= DS_VOICE_CMD_COUNT) rt->next_trick_idx = DS_VOICE_CMD_SIT;
        }
        if (pressed & PLATFORM_KEY_R) {
            scene_runtime_switch(rt, SCENE_WALK_MAP);
        }
        if (pressed & PLATFORM_KEY_START) {
            scene_runtime_switch(rt, SCENE_CONTEST_ARENA);
        }
        render_home_3d_puppy(rt);
        break;
    }

    case SCENE_WALK_MAP:
        if (pressed & PLATFORM_KEY_B) {
            scene_runtime_switch(rt, SCENE_HOME_ROOM);
        } else if (touch_click || (pressed & (PLATFORM_KEY_A | PLATFORM_KEY_START))) {
            int dog = rt->gs.selected_dog;
            if (dog >= 0) {
                rt->gs.dogs[dog].stamina = 100;
                GameWalkResult wr = game_go_walk(&rt->gs, dog, rt->walk_seed++);
                printf("[Walk] Walk #%u complete! Found %u presents, +$%u, +%u TP (Total Cash=$%u)\n",
                       rt->gs.walks_completed, wr.presents_found, wr.cash_earned,
                       wr.trainer_points_earned, rt->gs.cash);
                fflush(stdout);
            }
            scene_runtime_switch(rt, SCENE_HOME_ROOM);
        }
        break;

    case SCENE_CONTEST_ARENA:
        if (pressed & PLATFORM_KEY_B) {
            scene_runtime_switch(rt, SCENE_HOME_ROOM);
        } else if (touch_click || (pressed & (PLATFORM_KEY_A | PLATFORM_KEY_START))) {
            int dog = rt->gs.selected_dog;
            if (dog >= 0) {
                GameContestType ct = (GameContestType)(rt->selected_contest % GAME_CONTEST_COUNT);
                int cls = 0;
                while (cls < GAME_CLASS_CHAMPIONSHIP && rt->gs.trophies[ct][cls] >= 2) cls++;
                GameContestResult cr = game_enter_contest(&rt->gs, dog, ct, (GameContestClass)cls, 95);
                const char *cnames[3] = {"Disc", "Agility", "Obedience"};
                printf("[Contest] %s Class %d: Placement #%u! Prize +$%u, +%u TP\n",
                       cnames[ct], cls + 1, cr.placement, cr.prize_cash, cr.trainer_points_earned);
                fflush(stdout);
                rt->selected_contest++;
            }
            scene_runtime_switch(rt, SCENE_HOME_ROOM);
        }
        break;
    }
}
