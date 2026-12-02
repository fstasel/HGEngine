cmake_minimum_required(VERSION 3.16)
project(hg_engine VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT DEFINED HG_TARGET_OS)
    if(ANDROID)
        set(HG_TARGET_OS "Android")
    elseif(WIN32)
        set(HG_TARGET_OS "Windows")
    elseif(APPLE)
        set(HG_TARGET_OS "macOS")
    else()
        set(HG_TARGET_OS "Linux")
    endif()
endif()

set(HG_SOURCES
    src/main.c
    src/hg_decompress.c
    src/hg_assets.c
    src/hg_video.c
    src/hg_text.c
    src/hg_audio.c
    src/hg_settings.c
    src/hg_map3d.c
    src/hg_map_sim.c
    src/hg_map_render.c
    src/hg_combat.c
    src/hg_items.c
    src/hg_intro.c
    src/hg_net.c
    src/hg_net_gui.c
    src/hg_frontend.c
    src/hg_viewport.c
    src/hg_save.c
    src/hg_png.c
    src/hg_tables.c
    src/hg_turkish_pack.c
    src/hg_archive.c
    src/hg_importer.c
    src/hg_setup_ui.c
)

if(ANDROID)
    # Android NDK build: SDL2 Activity loads 16 KB page-aligned libmain.so (pure C11, no libc++_shared.so)
    find_package(SDL2 QUIET)
    if(TARGET SDL2::SDL2 OR SDL2_FOUND)
        add_library(main SHARED ${HG_SOURCES})
        target_include_directories(main PRIVATE include ${SDL2_INCLUDE_DIRS})
        target_link_libraries(main PRIVATE SDL2 log android m)
    else()
        add_library(main SHARED ${HG_SOURCES} platforms/android/sysroot/android_sdl2_backend.c)
        target_include_directories(main PRIVATE include)
        target_link_libraries(main PRIVATE log android aaudio m)
    endif()
    target_link_options(main PRIVATE "-Wl,-z,max-page-size=16384")
    target_compile_definitions(main PRIVATE HG_PLATFORM_ANDROID=1 HG_PLATFORM_NAME="${HG_TARGET_OS}")
    set(HG_TARGET main)
else()
    find_package(SDL2 QUIET)
    if(NOT SDL2_FOUND)
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(SDL2 REQUIRED sdl2)
    endif()

    if(WIN32)
        add_executable(hg_engine WIN32 ${HG_SOURCES} platforms/windows/hg_engine.rc)
        target_compile_definitions(hg_engine PRIVATE HG_PLATFORM_WINDOWS=1 HG_PLATFORM_NAME="${HG_TARGET_OS}")
    elseif(APPLE)
        add_executable(hg_engine MACOSX_BUNDLE ${HG_SOURCES} platforms/macos/sysroot/mac_crt_shim.c)
        target_compile_definitions(hg_engine PRIVATE HG_PLATFORM_MACOS=1 HG_PLATFORM_NAME="${HG_TARGET_OS}")
        set_target_properties(hg_engine PROPERTIES
            MACOSX_BUNDLE_GUI_IDENTIFIER "com.demoteam.hgengine"
            MACOSX_BUNDLE_BUNDLE_NAME "HG Engine"
            MACOSX_BUNDLE_BUNDLE_VERSION "1.0.0"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "1.0"
        )
    else()
        add_executable(hg_engine ${HG_SOURCES})
        target_compile_definitions(hg_engine PRIVATE HG_PLATFORM_LINUX=1 HG_PLATFORM_NAME="${HG_TARGET_OS}")
    endif()

    target_include_directories(hg_engine PRIVATE
        include
        ${SDL2_INCLUDE_DIRS}
    )

    if(TARGET SDL2::SDL2)
        if(TARGET SDL2::SDL2main)
            target_link_libraries(hg_engine PRIVATE SDL2::SDL2main)
        endif()
        target_link_libraries(hg_engine PRIVATE SDL2::SDL2)
    else()
        target_link_libraries(hg_engine PRIVATE ${SDL2_LIBRARIES})
    endif()

    if(WIN32)
        target_link_libraries(hg_engine PRIVATE ws2_32)
    else()
        target_link_libraries(hg_engine PRIVATE m)
    endif()
    set(HG_TARGET hg_engine)
endif()

if(MSVC)
    target_compile_options(${HG_TARGET} PRIVATE /W3 /O2)
else()
    target_compile_options(${HG_TARGET} PRIVATE -Wall -Wextra -Wno-unused-parameter -O2)
endif()

install(TARGETS ${HG_TARGET}
    RUNTIME DESTINATION .
    BUNDLE  DESTINATION .
    LIBRARY DESTINATION lib
)

# Sandboxed CPack archive configuration
set(CPACK_PACKAGE_NAME "HGEngine")
set(CPACK_PACKAGE_VENDOR "Demoteam")
set(CPACK_PACKAGE_VERSION "1.0.0")
set(CPACK_PACKAGE_FILE_NAME "HGEngine-${CPACK_PACKAGE_VERSION}-${HG_TARGET_OS}")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/releases")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY ON)
if(WIN32)
    set(CPACK_GENERATOR "ZIP")
else()
    set(CPACK_GENERATOR "TGZ")
endif()
include(CPack)
