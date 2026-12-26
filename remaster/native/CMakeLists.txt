cmake_minimum_required(VERSION 3.20)
project(SingleDeckNative LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    message(FATAL_ERROR "Configure with Linux multilib clang++")
endif()
find_package(Qt6 6.2 REQUIRED COMPONENTS Gui)
add_library(native-backend STATIC backend.cpp)
target_link_libraries(native-backend PUBLIC Qt6::Gui)
target_include_directories(native-backend PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
set(VD_CORE "" CACHE PATH "External v1.0.3 core directory")
if(VD_CORE)
    execute_process(COMMAND git -C "${VD_CORE}" rev-parse HEAD OUTPUT_VARIABLE revision
                    OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    if(NOT revision STREQUAL "5cafcc009f448f38ead1d0ca6d5fadf8d33cd987")
        message(FATAL_ERROR "Expected VanillaDeluxeGodot v1.0.3")
    endif()
    execute_process(COMMAND git -C "${VD_CORE}" diff --quiet HEAD -- . COMMAND_ERROR_IS_FATAL ANY)
    include(fixture.cmake)
    enable_testing()
    add_executable(native-replay replay.cpp)
    target_link_libraries(native-replay PRIVATE native-backend)
    target_include_directories(native-replay PRIVATE "${VD_CORE}")
    add_test(NAME replay COMMAND native-replay $<TARGET_FILE:native-fixture>)
    set_tests_properties(replay PROPERTIES TIMEOUT 20)
endif()
set(SD_LINK "" CACHE PATH "Output directory of partial_link.py")
if(SD_LINK AND VD_CORE)
    # Keep the game's allocator and destructor registration separate from the host CRT.
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/game-local.o"
        COMMAND objcopy --redefine-sym __dso_handle=sd_dso --redefine-sym __cxa_atexit=sd_atexit
          --redefine-sym __cxa_pure_virtual=sd_pure --redefine-sym _ZdlPv=sd_delete
          --redefine-sym _Znaj=sd_new_array --redefine-sym _ZdaPv=sd_delete_array
          "${SD_LINK}/core.o" "${CMAKE_CURRENT_BINARY_DIR}/game-local.o"
        DEPENDS "${SD_LINK}/core.o" VERBATIM)
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/gfx2d.cpp"
        COMMAND python3 -B materials.py
            "${VD_CORE}/hw/gfx2d.cpp" "${CMAKE_CURRENT_BINARY_DIR}/gfx2d.cpp"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        DEPENDS sprite_probe.py materials.py instrument.py "${VD_CORE}/hw/gfx2d.cpp" VERBATIM)
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/gfx3d.cpp"
        COMMAND python3 -B bands.py "${VD_CORE}/hw" "${CMAKE_CURRENT_BINARY_DIR}/gfx3d.cpp"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        DEPENDS bands.py "${VD_CORE}/hw/gfx3d.cpp" "${VD_CORE}/hw/gfx3d_raster.inl" VERBATIM)
    add_executable(native-game game.cpp host.cpp worker.cpp planes.cpp polygons.cpp
        "${CMAKE_CURRENT_BINARY_DIR}/gfx2d.cpp" "${CMAKE_CURRENT_BINARY_DIR}/gfx3d.cpp"
        "${CMAKE_CURRENT_BINARY_DIR}/game-local.o" "${VD_CORE}/ext/host/classic_feed.cpp")
    target_compile_options(native-game PRIVATE -m32 -msse4.2 -pthread)
    target_link_options(native-game PRIVATE -m32 -pthread -Wl,--wrap=gfx3d_render)
    target_compile_definitions(native-game PRIVATE SD_CARTRIDGE)
    target_include_directories(native-game PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${VD_CORE}" "${VD_CORE}/hw" "${VD_CORE}/platform")
    target_link_libraries(native-game PRIVATE crypto)
    add_executable(native-run run.cpp)
    target_link_libraries(native-run PRIVATE native-backend)
endif()
if(TARGET native-game)
    find_package(Qt6 REQUIRED COMPONENTS Widgets OpenGL OpenGLWidgets)
    find_package(SDL2 CONFIG REQUIRED)
    include(../xbrz.cmake)
    target_include_directories(native-backend PUBLIC "${sd_xbrz_SOURCE_DIR}")
    # The player and native preview share the sources in this checkout.
    get_filename_component(ref "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
    target_compile_options(native-backend PRIVATE "-iquote${ref}")
    target_compile_definitions(native-backend PRIVATE SD_PACK="${CMAKE_CURRENT_SOURCE_DIR}/../local-packs/wii")
    add_library(native-art STATIC remaster.cpp "${ref}/actors.cpp" "${ref}/spawn.cpp" "${ref}/power_art.cpp"
        "${ref}/model.cpp" "${sd_xbrz_SOURCE_DIR}/xbrz/xbrz.cpp")
    target_include_directories(native-art PRIVATE "${ref}")
    option(SD_TUNE_HOST "Optimize the native artwork compositor for this CPU" ON)
    if(SD_TUNE_HOST)
        # Local renderer only. Preserve the pinned game ABI and floating-point
        # rounding of the original lighting and filter expressions.
        target_compile_options(native-art PRIVATE -march=native -ffp-contract=off)
    endif()
    target_compile_definitions(native-art PRIVATE SINGLEDECK_NATIVE SD_PACK="${CMAKE_CURRENT_SOURCE_DIR}/../local-packs/wii")
    target_link_libraries(native-art PUBLIC native-backend)
    target_link_libraries(native-run PRIVATE native-art)
    add_executable(native-player player.cpp)
    target_compile_definitions(native-player PRIVATE SINGLEDECK_NATIVE)
    target_link_libraries(native-player PRIVATE native-art)
    target_include_directories(native-player PRIVATE "${ref}")
    target_link_libraries(native-player PRIVATE native-backend Qt6::Widgets Qt6::OpenGLWidgets SDL2::SDL2)
    option(SD_VULKAN "Build the Qt Vulkan layer compositor when available" ON)
    get_target_property(gui_features Qt6::Gui QT_ENABLED_PUBLIC_FEATURES)
    if(SD_VULKAN AND Qt6_VERSION VERSION_GREATER_EQUAL 6.8 AND "vulkan" IN_LIST gui_features)
        find_package(Vulkan QUIET)
        find_package(Qt6GuiPrivate QUIET)
        find_package(Qt6ShaderTools QUIET)
        if(Vulkan_FOUND AND TARGET Qt6::GuiPrivate AND TARGET Qt6::ShaderTools AND COMMAND qt_add_shaders)
            target_compile_definitions(native-player PRIVATE SD_VULKAN_VIEW)
            target_sources(native-player PRIVATE vulkan_view.cpp)
            target_include_directories(native-player PRIVATE "${Vulkan_INCLUDE_DIRS}")
            target_link_libraries(native-player PRIVATE Qt6::GuiPrivate)
            qt_add_shaders(native-player "native_layer_shaders" PREFIX "/native"
                           FILES layers.vert layers.frag)
        else()
            message(STATUS "Vulkan, Qt GuiPrivate or ShaderTools missing, building the GL and CPU presenters")
        endif()
    endif()
    add_dependencies(native-player native-game)
endif()
