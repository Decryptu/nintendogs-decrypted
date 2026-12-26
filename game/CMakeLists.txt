add_library(nintendogs_game STATIC
    engine_boot.c
    gameplay.c
    pc_options.c
    pc_config_io.c
    breed_catalog.c
    rom_scene_loader.c
    scene_runtime.c
    adge_decomp.c
    ds_save_compat.c
    nitro_text.c
)

target_include_directories(nintendogs_game PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(nintendogs_game PUBLIC
    nintendogs_config
    nintendogs_nitro
)

if(UNIX AND NOT APPLE)
    target_link_libraries(nintendogs_game PRIVATE m)
endif()
