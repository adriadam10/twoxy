# launcher/src

The launcher's sources. Built so far (`../CMakeLists.txt`): `main.cpp` (entry point, window, pages, Play), `launcher_home` (the main page: Play, connected controllers, menu rows, status line, GitHub link, intro; from mkw-recomp's page_main),
`menu_look` (fonts and sizes), `ui_text` and `ui_text_cat.h` (the texts by id in the launcher's language; the
catalogs are generated from `i18n/ui/`), `ui_bidi` (Arabic lines in visual order, through `../patches/imgui-bidi.patch`), `launcher_renderer` (SDL's renderer, Vulkan first on Linux), `launcher_look`
(palette and ImGui style), `launcher_backdrop` (background: the logo's star and orbit in a night sky), `launcher_logo` (the logo, `docs/images/logo.svg`, and the page's motion),
`launcher_brand` (GitHub and Discord marks), `launcher_proc` (the game as a child process), `launcher_cfg` (the game's Config.toml through the runtime's header), `launcher_settings` (the Settings page), `launcher_rows` (its rows: toggles, choices, sliders, headings), `launcher_more_tabs` (its Advanced and Hacks tabs: graphics, textures, logs, system info, reset; turbo and start in a galaxy as Config.toml's [hacks]), `launcher_keys` (its keyboard rows: Aurora's keyboard_bindings.dat, with the layout of runtime/include/keyboard_preset.h), `launcher_pad` (its gamepad rows: the Wii Remote and Nunchuk controls of runtime/include/remote_mapping.h as Config.toml expressions), `launcher_mods` (the mods in UserData/Mods, switched on in Config.toml's overlay_roots and texture_roots), `launcher_mods_page` (their page, with the installed list and GameBanana's tab), `mods_browse` (that tab, adapted from mkw-recomp), `launcher_import` (tools/mod/import.py, which installs a mod) and `launcher_tool` (the Python tools and the Python that runs them), `launcher_gpu` (the graphics card the game would use, asked once of `WiiCompiled --gpu-report`: the main page's warning when none can run it, and the Advanced tab's row). The other files are mkw-recomp's copy, still unbuilt; the map of what
each one keeps and loses is in the project's notes, and each one joins the build as it is adapted.

| Folder | What it is |
|---|---|
| `shim/` | Small stand-ins for what the copied sources asked of mkw-recomp's runtime |
