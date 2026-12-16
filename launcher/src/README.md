# launcher/src

The launcher's sources. Built so far (`../CMakeLists.txt`): `main.cpp` (entry point, window, main page, Play),
`menu_look` (fonts and sizes), `launcher_renderer` (SDL's renderer, Vulkan first on Linux), `launcher_look`
(palette and ImGui style), `launcher_backdrop` (background: the logo's star and orbit in a night sky), `launcher_logo` (the logo, `docs/images/logo.svg`, and the page's motion),
`launcher_brand` (GitHub and Discord marks), `launcher_proc` (the game as a child process), `launcher_cfg` (the game's Config.toml through the runtime's header), `launcher_settings` (the Settings page), `launcher_keys` (its keyboard rows: Aurora's keyboard_bindings.dat, with the layout of runtime/include/keyboard_preset.h), `launcher_mods` (the mods in UserData/Mods, switched on in Config.toml's overlay_roots and texture_roots) and `launcher_mods_page` (their page). The other files are mkw-recomp's copy, still unbuilt; the map of what
each one keeps and loses is in the project's notes, and each one joins the build as it is adapted.

| Folder | What it is |
|---|---|
| `shim/` | Small stand-ins for what the copied sources asked of mkw-recomp's runtime |
