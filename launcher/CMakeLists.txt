# twoxy-launcher: the start screen before the game, a program apart from WiiCompiled (launcher/README.md).
# SDL3 from the system (find_package; the release builds bring their own), Dear ImGui fetched at the tag and hash Aurora
# pins (third_party/aurora/cmake/AuroraDearImguiProvider.cmake), the rest in launcher/third_party.
# Usage: tools/build/launcher.sh (ccache, lld, build/launcher/compile_commands.json for clangd)
cmake_minimum_required(VERSION 3.25)
project(twoxy_launcher LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(SDL3 3.2 REQUIRED CONFIG)

include(FetchContent)
FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.9b-docking.tar.gz
    URL_HASH SHA256=466fdef9b18de15f0bb6e288e3d00ffa3d82200ec458ce5e4f724a161d9528a5
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
)
FetchContent_MakeAvailable(imgui)
add_library(launcher_imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
)
target_include_directories(launcher_imgui PUBLIC ${imgui_SOURCE_DIR})
target_link_libraries(launcher_imgui PUBLIC SDL3::SDL3)

# Bubblegum Sans, the launcher's letters, fetched at a pinned commit of google/fonts and checked (no binaries in the
# repository; its license is third_party/fonts/LICENSE-BubblegumSans.txt). menu_look.cpp embeds it (#embed).
set(LAUNCHER_FONT "${CMAKE_BINARY_DIR}/fonts/BubblegumSans-Regular.ttf")
file(DOWNLOAD
    https://raw.githubusercontent.com/google/fonts/75e7dd8232e0f51768d8613d049d75812698d64e/ofl/bubblegumsans/BubblegumSans-Regular.ttf
    "${LAUNCHER_FONT}"
    EXPECTED_HASH SHA256=db8d1c71c398266ecabe9ae4923c4feb1323441a4f056a9339e41d8f847bd0c0)

# The sources built so far; the others in src/ are mkw-recomp's copy, added as they are adapted (launcher/README.md).
add_executable(twoxy-launcher
    src/main.cpp
    src/menu_look.cpp
    src/launcher_backdrop.cpp
    src/launcher_brand.cpp
    src/launcher_logo.cpp
    src/launcher_look.cpp
    src/launcher_proc.cpp
    src/launcher_cfg.cpp
    src/launcher_keys.cpp
    src/launcher_mods.cpp
    src/launcher_mods_page.cpp
    src/launcher_import.cpp
    src/launcher_tool.cpp
    src/mods_browse.cpp
    src/launcher_settings.cpp
    src/launcher_renderer.cpp
    src/shim/launcher_plat.cpp
    src/shim/launcher_text.cpp
    src/shim/rt_log.cpp
    ../runtime/third_party/pugixml/pugixml.cpp   # the Riivolution XML, read with the runtime's parser
)
target_include_directories(twoxy-launcher PRIVATE src)
target_include_directories(twoxy-launcher SYSTEM PRIVATE third_party)   # their warnings are not ours to fix
# The game's Config.toml is read and written with the runtime's own header (runtime_config.h, toml11), so the launcher
# and the game agree on every key.
target_include_directories(twoxy-launcher PRIVATE ../runtime/include)
target_include_directories(twoxy-launcher SYSTEM PRIVATE ../runtime/third_party/toml11 ../runtime/third_party/pugixml)
target_link_libraries(twoxy-launcher PRIVATE launcher_imgui SDL3::SDL3)
target_compile_definitions(twoxy-launcher PRIVATE LAUNCHER_FONT_TTF="${LAUNCHER_FONT}")
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(twoxy-launcher PRIVATE -Wall -Wextra)
endif()
