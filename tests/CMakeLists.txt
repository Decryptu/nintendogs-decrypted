add_executable(test_fs test_fs.c)
target_link_libraries(test_fs PRIVATE nintendogs_fs)
add_test(NAME test_fs COMMAND test_fs)

add_executable(test_editions test_editions.c)
target_link_libraries(test_editions PRIVATE nintendogs_fs)
add_test(NAME test_editions COMMAND test_editions)

add_executable(test_nitro test_nitro.c)
target_link_libraries(test_nitro PRIVATE nintendogs_nitro)
add_test(NAME test_nitro COMMAND test_nitro)

add_executable(test_boot test_boot.c)
target_link_libraries(test_boot PRIVATE nintendogs_game)
add_test(NAME test_boot COMMAND test_boot)

add_executable(test_gfx2d test_gfx2d.c)
target_link_libraries(test_gfx2d PRIVATE nintendogs_nitro)
add_test(NAME test_gfx2d COMMAND test_gfx2d)

add_executable(test_gfx3d test_gfx3d.c)
target_link_libraries(test_gfx3d PRIVATE nintendogs_nitro)
add_test(NAME test_gfx3d COMMAND test_gfx3d)

add_executable(test_audio test_audio.c)
target_link_libraries(test_audio PRIVATE nintendogs_nitro)
add_test(NAME test_audio COMMAND test_audio)

add_executable(test_sseq test_sseq.c)
target_link_libraries(test_sseq PRIVATE nintendogs_audio)
add_test(NAME test_sseq COMMAND test_sseq)

add_executable(test_gameplay test_gameplay.c)
target_link_libraries(test_gameplay PRIVATE nintendogs_game)
add_test(NAME test_gameplay COMMAND test_gameplay)

add_executable(test_pc_enhancements test_pc_enhancements.c)
target_link_libraries(test_pc_enhancements PRIVATE nintendogs_game)
add_test(NAME test_pc_enhancements COMMAND test_pc_enhancements)

add_executable(test_nsbmd_nsbca test_nsbmd_nsbca.c)
target_link_libraries(test_nsbmd_nsbca PRIVATE nintendogs_game)
add_test(NAME test_nsbmd_nsbca COMMAND test_nsbmd_nsbca)

add_executable(test_config_and_breeds test_config_and_breeds.c)
target_link_libraries(test_config_and_breeds PRIVATE nintendogs_game)
add_test(NAME test_config_and_breeds COMMAND test_config_and_breeds)

add_executable(test_save_compat test_save_compat.c)
target_link_libraries(test_save_compat PRIVATE nintendogs_game)
add_test(NAME test_save_compat COMMAND test_save_compat)

add_executable(test_nitro_text test_nitro_text.c)
target_link_libraries(test_nitro_text PRIVATE nintendogs_game)
add_test(NAME test_nitro_text COMMAND test_nitro_text)

add_executable(test_comp4x4 test_comp4x4.c)
target_link_libraries(test_comp4x4 PRIVATE nintendogs_gfx)
add_test(NAME test_comp4x4 COMMAND test_comp4x4)

add_executable(test_upscaler test_upscaler.c)
target_link_libraries(test_upscaler PRIVATE nintendogs_gfx)
add_test(NAME test_upscaler COMMAND test_upscaler)

if(NINTENDOGS_AP)
    add_executable(test_ap_client test_ap_client.cpp)
    target_link_libraries(test_ap_client PRIVATE nintendogs_ap)
    add_test(NAME test_ap_client COMMAND test_ap_client)
endif()
