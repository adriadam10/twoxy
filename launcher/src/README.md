# launcher/src

The launcher's sources. Built so far (`../CMakeLists.txt`): `main.cpp` (entry point, window, main page),
`menu_look` (fonts and sizes), `launcher_renderer` (SDL's renderer, Vulkan first on Linux), `launcher_look`
(palette and ImGui style), `launcher_backdrop` (background), `launcher_logo` (logo and the page's motion),
`launcher_brand` (GitHub and Discord marks). The other files are mkw-recomp's copy, still unbuilt; the map of what
each one keeps and loses is in the project's notes, and each one joins the build as it is adapted.

| Folder | What it is |
|---|---|
| `shim/` | Small stand-ins for what the copied sources asked of mkw-recomp's runtime |
