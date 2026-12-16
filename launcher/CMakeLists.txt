# twoxy-launcher: the start screen before the game, a program apart from WiiCompiled (launcher/README.md).
# SDL3 from the system (find_package; the release builds bring their own), Dear ImGui fetched at the tag and hash Aurora
# pins (third_party/aurora/cmake/AuroraDearImguiProvider.cmake), the rest in launcher/third_party.
# Usage: tools/build/launcher.sh (ccache, lld, build/launcher/compile_commands.json for clangd)
cmake_minimum_required(VERSION 3.25)
project(twoxy_launcher LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(SDL3 3.2 REQUIRED CONFIG)

include(FetchContent)
# Right-to-left lines (src/ui_bidi.cpp) and no wrap inside a number (patches/README.md). The patch's hash is in the
# command, so a changed patch fetches and patches Dear ImGui again.
file(SHA256 ${CMAKE_CURRENT_SOURCE_DIR}/patches/imgui-bidi.patch IMGUI_BIDI_PATCH_SHA256)
FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.9b-docking.tar.gz
    URL_HASH SHA256=466fdef9b18de15f0bb6e288e3d00ffa3d82200ec458ce5e4f724a161d9528a5
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    PATCH_COMMAND patch -p1 -i ${CMAKE_CURRENT_SOURCE_DIR}/patches/imgui-bidi.patch
          COMMAND ${CMAKE_COMMAND} -E echo "imgui-bidi.patch ${IMGUI_BIDI_PATCH_SHA256}"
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

# The fonts behind Bubblegum (Roboto, Arabic, Hindi's syllables) and the catalogs, made by tools/i18n from i18n/ (uv
# brings fonttools and HarfBuzz; nothing binary in the repository). Hindi's syllables come from hi.po's texts.
set(I18N_TOOLS ${CMAKE_CURRENT_SOURCE_DIR}/../tools/i18n)
set(I18N_UI ${CMAKE_CURRENT_SOURCE_DIR}/../i18n/ui)
file(GLOB I18N_PY CONFIGURE_DEPENDS ${I18N_TOOLS}/*.py)
file(GLOB I18N_PO CONFIGURE_DEPENDS ${I18N_UI}/*.po)
set(FONT_DIR "${CMAKE_BINARY_DIR}/fonts")
set(LAUNCHER_ROBOTO "${FONT_DIR}/Roboto-Medium.ttf")
set(LAUNCHER_ARABIC "${FONT_DIR}/NotoSansArabic-Medium.ttf")
set(LAUNCHER_DEVANAGARI "${FONT_DIR}/NotoSansDevanagari-Syllables-Medium.ttf")
set(LAUNCHER_FONTS ${LAUNCHER_ROBOTO} ${LAUNCHER_ARABIC} ${LAUNCHER_DEVANAGARI})
find_program(UV uv REQUIRED)
add_custom_command(OUTPUT ${LAUNCHER_FONTS}
    COMMAND ${UV} run --quiet ${I18N_TOOLS}/fonts.py ${FONT_DIR} --cache ${CMAKE_BINARY_DIR}/fonts-cache
    DEPENDS ${I18N_PY} ${I18N_UI}/hi.po
    COMMENT "Fonts for the launcher's languages (tools/i18n/fonts.py)" VERBATIM)
set(I18N_LANGS en ja fr de it es nl pt pt_br ru zh_hans zh_hant ko es_419 ca gl eu pl tr uk th vi id ar hi)
set(I18N_C "")
foreach(lang IN LISTS I18N_LANGS)
    list(APPEND I18N_C "${CMAKE_BINARY_DIR}/i18n/ui_text_${lang}.c")
endforeach()
add_custom_command(OUTPUT ${I18N_C}
    COMMAND ${UV} run --quiet ${I18N_TOOLS}/catalog.py gen ${CMAKE_BINARY_DIR}/i18n
    # after fonts.py, which keeps i18n/syllables/hi.tsv up to date
    DEPENDS ${I18N_PY} ${I18N_UI}/twoxy.pot ${I18N_PO} ${LAUNCHER_FONTS}
    COMMENT "The launcher's catalogs (tools/i18n/catalog.py gen)" VERBATIM)
# #embed: rebuilt when a font changes
set_source_files_properties(src/menu_look.cpp PROPERTIES OBJECT_DEPENDS "${LAUNCHER_FONTS};${LAUNCHER_FONT}")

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
    src/launcher_pad.cpp
    src/launcher_mods.cpp
    src/launcher_mods_page.cpp
    src/launcher_import.cpp
    src/launcher_tool.cpp
    src/mods_browse.cpp
    src/launcher_settings.cpp
    src/launcher_rows.cpp
    src/launcher_more_tabs.cpp
    src/launcher_home.cpp
    src/launcher_gpu.cpp
    src/launcher_lastrun.cpp
    src/launcher_shortcut.cpp
    src/launcher_steam.cpp
    src/launcher_renderer.cpp
    src/ui_text.cpp
    src/ui_bidi.cpp
    src/shim/launcher_plat.cpp
    src/shim/rt_log.cpp
    ${I18N_C}            # the catalogs, in C for their designated initializers
    ${LAUNCHER_FONTS}    # made before menu_look.cpp embeds them
    ../runtime/third_party/pugixml/pugixml.cpp   # the Riivolution XML, read with the runtime's parser
    ../runtime/src/app_icon.cpp                  # the logo, rasterised for the window icon and the main page
)
target_include_directories(twoxy-launcher PRIVATE src)
# A window program on Windows, as mkw-recomp's mkw.exe (tools/build/build.py): started from Explorer or a shortcut
# it opens no console window of its own behind the launcher; main() stays the entry point. Its children (the game,
# the Python tools) start with no console either (launcher_proc.cpp).
if(WIN32)
    if(MSVC)
        target_link_options(twoxy-launcher PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
    else()
        target_link_options(twoxy-launcher PRIVATE -Wl,--subsystem,windows)
    endif()
endif()
target_include_directories(twoxy-launcher SYSTEM PRIVATE third_party)   # their warnings are not ours to fix
# The game's Config.toml is read and written with the runtime's own header (runtime_config.h, toml11), so the launcher
# and the game agree on every key.
target_include_directories(twoxy-launcher PRIVATE ../runtime/include)
target_include_directories(twoxy-launcher SYSTEM PRIVATE ../runtime/third_party/toml11 ../runtime/third_party/pugixml)
target_link_libraries(twoxy-launcher PRIVATE launcher_imgui SDL3::SDL3)
# The build's commit on the main page's footer and in the copied system info, only on those files so a new commit rebuilds nothing else
# (tools/build/launcher.sh configures again each build).
execute_process(COMMAND git rev-parse --short HEAD WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    OUTPUT_VARIABLE TWOXY_LAUNCHER_COMMIT OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(TWOXY_LAUNCHER_COMMIT)
    set_source_files_properties(src/launcher_home.cpp src/launcher_more_tabs.cpp PROPERTIES
        COMPILE_DEFINITIONS "TWOXY_LAUNCHER_COMMIT=\"${TWOXY_LAUNCHER_COMMIT}\"")
endif()
target_compile_definitions(twoxy-launcher PRIVATE LAUNCHER_FONT_TTF="${LAUNCHER_FONT}"
    LAUNCHER_ROBOTO_TTF="${LAUNCHER_ROBOTO}" LAUNCHER_ARABIC_TTF="${LAUNCHER_ARABIC}"
    LAUNCHER_DEVANAGARI_TTF="${LAUNCHER_DEVANAGARI}")
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(twoxy-launcher PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra>)
endif()
