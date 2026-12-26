add_library(nintendogs_nitro STATIC
    nitro_os.c
    nitro_mi.c
    nitro_fx.c
    nitro_fs.c
    nitro_card.c
    nitro_rtc.c
    nitro_gx.c
    nitro_g2.c
    nitro_g3.c
    nitro_input.c
    nitro_audio.c
)

target_link_libraries(nintendogs_nitro PUBLIC
    nintendogs_config
    nintendogs_fs
    nintendogs_app
    nintendogs_gfx
    nintendogs_audio
)

if(UNIX AND NOT APPLE)
    target_link_libraries(nintendogs_nitro PUBLIC m)
endif()

if(UNIX)
    find_package(Threads REQUIRED)
    target_link_libraries(nintendogs_nitro PUBLIC Threads::Threads)
endif()
