# launcher/patches

Patches the launcher's CMakeLists.txt applies to what it fetches.

| File | What it is |
|---|---|
| `imgui-bidi.patch` | Dear ImGui's `imgui_draw.cpp`: right-to-left lines (Arabic) drawn in visual order through `GImFontVisualLine` (`src/ui_bidi.cpp`), and no wrap inside a number; mkw-recomp's change to its copy (MIT) |
