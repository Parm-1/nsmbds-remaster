if(NOT APPLE)
    find_package(OpenSSL REQUIRED COMPONENTS Crypto)
endif()
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${root}/nsmb_usa.sha1")
file(READ "${root}/nsmb_usa.sha1" cartridge_id LIMIT 40)
add_custom_command(OUTPUT routes.inc gates.inc selector.inc ride_height.inc lift_handlers.inc snail.inc snow.inc castle.inc worm.inc matching.inc movement.inc spin.inc koopa.inc moray.inc shark.inc scuttlebug.inc wiggler.inc bob_omb.inc
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/port.py" "${CMAKE_CURRENT_BINARY_DIR}/matching.inc"
    DEPENDS port.py "${root}/src/ov015/boss_packun.cpp" "${root}/src/ov008/world_map_scene.cpp" "${root}/include/ov008/common.h"
        "${root}/src/main/view_bounds_checks.cpp"
        "${root}/src/ov010/quad_grid.cpp" "${root}/src/ov010/frame_cycles.cpp" "${root}/src/main/course_table.cpp" "${root}/src/main/course_entries.cpp" "${root}/src/ov000/tile_map_view_ov000.cpp"
        "${root}/src/ov000/tile_map_view_display_layers.cpp" "${root}/include/ov000/tile_map_view_ov000.h"
        "${root}/src/ov011/slot_player_facing_power_acceleration.cpp" "${root}/src/ov010/slot_player.cpp" "${root}/include/ov010/slot_player.h"
        "${root}/include/ov010/slot_player_value_tables.h" "${root}/src/ov010/slot_player_value_tables.cpp" "${root}/src/ov010/goomba.cpp" "${root}/src/ov071/kabochan.cpp" "${root}/src/ov010/koopa_troopa.cpp"
        "${root}/src/ov108/crasher.cpp" "${root}/src/ov038/crow.cpp" "${root}/src/ov042/killer.cpp"
        "${root}/src/ov087/water_current.cpp"
        "${root}/src/ov026/hanabi.cpp" "${root}/src/ov054/w_yougan.cpp"
        "${root}/src/ov010/content_object.cpp" "${root}/src/ov010/countdown_timer.cpp" "${root}/src/ov011/file_table_slot_oam_entries.cpp"
        "${root}/src/ov000/tile_contact.cpp" "${root}/include/ov000/tile_contact.h" "${root}/include/main/text_reader_and_canvas.h"
        "${root}/src/ov000/tile_contact_tile_pairs.cpp" "${root}/src/ov010/slot_shakes.cpp"
        "${root}/include/ov011/slot_player_facing_power_acceleration.h" "${root}/include/ov011/slot_player_state.h"
        "${root}/src/ov054/counter_digit_gauge_cell_oam_entries.cpp" "${root}/src/ov000/course_scene.cpp"
        "${root}/src/ov012/goal_flag.cpp" "${root}/src/ov054/star_coin.cpp" "${root}/src/ov089/seesaw.cpp" "${root}/src/autoload_2/sine_table.cpp"
        "${root}/src/ov000/reactive_object.cpp" "${root}/src/ov000/sub_screen_panel.cpp" "${root}/src/ov010/projectile.cpp"
        "${root}/src/ov090/rocking_mushroom.cpp" "${root}/src/ov090/ride_height_mushroom.cpp"
        "${root}/src/ov010/rotating_platform.cpp" "${root}/src/ov090/spring_mushroom.cpp"
        "${root}/src/ov010/horizontal_mover.cpp" "${root}/src/ov010/vertical_mover.cpp"
        "${root}/src/ov020/damaging_edge_mover.cpp" "${root}/src/ov024/karon.cpp"
        "${root}/src/ov010/coin.cpp"
        "${root}/src/ov034/battan.cpp"
        "${root}/src/ov057/wanwan.cpp"
        "${root}/include/ov034/battan.h"
        "${root}/src/ov120/i_test_kui.cpp"
        "${root}/src/ov028/koopa_jr.cpp" "${root}/src/ov016/sand_worm.cpp"
        "${root}/src/ov036/donketu.cpp" "${root}/src/ov116/sinking_surface.cpp" "${root}/src/ov082/gabon.cpp"
        "${root}/src/ov111/growing_block.cpp" "${root}/src/ov054/flying_block.cpp" "${root}/src/ov054/block.cpp"
        "${root}/src/ov019/chorotank.cpp"
        "${root}/src/ov058/togepuku.cpp"
        "${root}/src/ov018/bosspuku.cpp" "${root}/src/ov050/surface_jumper.cpp"
        "${root}/src/autoload_2/approach_target_values.cpp" "${root}/src/ov048/surface_rebounder.cpp"
        "${root}/src/autoload_2/arctangent_table.cpp" "${root}/src/ov097/suna_surface.cpp" "${root}/src/ov088/a_jiku.cpp"
        "${root}/src/ov010/curve_weight.cpp" "${root}/src/ov118/flag_entrance.cpp"
        "${root}/src/ov121/big_iron_ball.cpp" "${root}/src/ov121/iron_ball.cpp"
        "${root}/src/ov118/savage_lift.cpp" "${root}/src/ov100/lift.cpp" "${root}/src/ov069/gorem.cpp" "${root}/src/ov010/model_projectile.cpp"
        "${root}/src/ov010/model_projectile_third_kind_model.cpp" "${root}/src/ov056/sledge_bros.cpp"
        "${root}/src/ov054/file_table_slot_image_oam_entries.cpp" "${root}/src/ov054/surface_waves.cpp"
        "${root}/src/ov078/hojiro.cpp" "${root}/src/ov078/hojiro_creator.cpp"
        "${root}/src/ov042/togezo.cpp" "${root}/src/ov042/bombhei.cpp" "${root}/src/ov022/goomba_or_bombhei_creator.cpp"
        "${root}/src/ov047/dossy.cpp" "${root}/src/ov033/wiggler.cpp" "${root}/src/ov079/moray.cpp" "${root}/src/ov080/gasagoso.cpp" "${root}/src/ov080/gasagoso_creator.cpp"
        "${root}/src/ov010/content_object_value_tables.cpp" "${root}/include/ov010/content_object.h"
    VERBATIM)
add_library(g3_course_data STATIC course.cpp movement.cpp world_cannon.cpp bridge.cpp sand_worm.cpp skipper.cpp petey.cpp kuribo.cpp thunder.cpp tank.cpp snail.cpp snow.cpp desert.cpp cloud.cpp river.cpp sewer.cpp shark.cpp moray.cpp scuttlebug.cpp wiggler.cpp bob_omb.cpp drawbridge.cpp models.cpp frame_changes.cpp ride_height.inc lift_handlers.inc snail.inc snow.inc castle.inc worm.inc matching.inc movement.inc spin.inc koopa.inc moray.inc shark.inc scuttlebug.inc wiggler.inc bob_omb.inc)
target_include_directories(g3_course_data PRIVATE "${root}/include" "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(g3_course_data PRIVATE G3_COURSE_SHA1="${cartridge_id}")
target_link_libraries(g3_course_data PUBLIC g3_geometry)
if(NOT APPLE)
    target_link_libraries(g3_course_data PRIVATE OpenSSL::Crypto)
endif()

# Collect branch counts only in the simulation, level and scene code. Keep
# the replay driver, graphics backend and other consumers identical.
set(G3_COURSE_PGO "OFF" CACHE STRING "GCC profile-guided course build (OFF, TRAIN or USE)")
set_property(CACHE G3_COURSE_PGO PROPERTY STRINGS OFF TRAIN USE)
if(NOT G3_COURSE_PGO STREQUAL "OFF")
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_VERSION VERSION_LESS 11
       OR NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_BUILD_TYPE STREQUAL "Release")
        message(FATAL_ERROR "Course PGO requires a Linux Release build with GCC 11 or newer")
    endif()
    set(profile_dir "${CMAKE_CURRENT_BINARY_DIR}/profiles")
    if(G3_COURSE_PGO STREQUAL "TRAIN")
        set(profile_flags "-fprofile-generate=${profile_dir}")
        target_link_options(g3_course_data INTERFACE -fprofile-generate)
    elseif(G3_COURSE_PGO STREQUAL "USE")
        if(NOT IS_DIRECTORY "${profile_dir}")
            message(FATAL_ERROR "Run the TRAIN build's g3_course_core_tests --coverage first in this build tree")
        endif()
        # Keep normal optimization for functions that the routes never call.
        set(profile_flags "-fprofile-use=${profile_dir}" -fprofile-partial-training
            -Werror=missing-profile -Werror=coverage-mismatch)
    else()
        message(FATAL_ERROR "G3_COURSE_PGO must be OFF, TRAIN or USE")
    endif()
    set_property(SOURCE course.cpp movement.cpp models.cpp frame_changes.cpp APPEND PROPERTY COMPILE_OPTIONS ${profile_flags})
endif()

# Save handling runs only at interactive course boundaries. Keep the
# benchmark and renderer independent of the filesystem implementation.
add_library(g3_course_progress STATIC progress.cpp selector.cpp routes.inc gates.inc selector.inc)
target_include_directories(g3_course_progress PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(g3_course_progress PUBLIC g3_course_data)

if(BUILD_TESTING)
    add_executable(g3_course_selector_tests selector_tests.cpp)
    target_link_libraries(g3_course_selector_tests PRIVATE g3_course_progress)
    add_test(NAME course_selector COMMAND g3_course_selector_tests)
    add_executable(g3_course_progress_tests progress_tests.cpp)
    target_link_libraries(g3_course_progress_tests PRIVATE g3_course_progress)
    add_test(NAME course_progress COMMAND g3_course_progress_tests)
    add_executable(g3_course_core_tests core_tests.cpp)
    target_link_libraries(g3_course_core_tests PRIVATE g3_course_data)
    add_test(NAME course_portable COMMAND g3_course_core_tests)
    add_test(NAME course_cpu_help COMMAND g3_course_core_tests --help)
    set_tests_properties(course_cpu_help PROPERTIES PASS_REGULAR_EXPRESSION "--benchmark-shortcut  shortcut-run")
endif()

if(G3_VULKAN)
    add_executable(g3_course main.cpp)
    target_include_directories(g3_course PRIVATE ../src)
    target_compile_options(g3_course PRIVATE -Wall -Wextra)
    target_compile_definitions(g3_course PRIVATE SDL_MAIN_HANDLED)
    target_link_libraries(g3_course PRIVATE g3_course_progress g3_vulkan SDL2::SDL2)
    if(BUILD_TESTING)
        add_executable(g3_course_tests tests.cpp)
        target_link_libraries(g3_course_tests PRIVATE g3_course_data g3_vulkan)
        add_test(NAME course_native COMMAND g3_course_tests)
        add_test(NAME course_vulkan_help COMMAND g3_course_tests --help)
        set_tests_properties(course_vulkan_help PROPERTIES PASS_REGULAR_EXPRESSION "--verify-shortcut-run")
        # CTest can launch a cross-built test directly. Here the host
        # Python interpreter is the test and launches the player itself.
        if(CMAKE_CROSSCOMPILING)
            set(course_runner ${CMAKE_CROSSCOMPILING_EMULATOR})
        endif()
        add_test(NAME course_inputs COMMAND "${Python3_EXECUTABLE}" -B
                 "${CMAKE_CURRENT_SOURCE_DIR}/test_routes.py" ${course_runner} $<TARGET_FILE:g3_course>)
    endif()
endif()
