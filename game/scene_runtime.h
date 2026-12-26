#ifndef NINTENDOGS_GAME_SCENE_RUNTIME_H
#define NINTENDOGS_GAME_SCENE_RUNTIME_H

#include <stdbool.h>
#include <stdint.h>

#include "gameplay.h"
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
    SCENE_CONTEST_ARENA
} InteractiveScene;

typedef struct SceneRuntime {
    InteractiveScene scene;
    GameState gs;
    uint16_t prev_keys;
    bool prev_touch;
    float anim_time;
    float pet_sparkle;
    uint32_t walk_seed;
    int selected_contest;
    int next_trick_idx;
} SceneRuntime;

void scene_runtime_init(SceneRuntime *rt, bool rom_mounted);
void scene_runtime_switch(SceneRuntime *rt, InteractiveScene next_scene);
void scene_runtime_update(SceneRuntime *rt, const PlatformInputState *in,
                          PcEnhancementConfig *pc_cfg, float dt_sec);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_GAME_SCENE_RUNTIME_H */
