add_library(nintendogs_fs STATIC
    nds_rom.c
    narc.c
    nitro_compress.c
    editions.c
)

target_include_directories(nintendogs_fs PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(nintendogs_fs PUBLIC nintendogs_config)
