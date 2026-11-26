# AGENTS.md — VR Mod Explorer

VR Mod Explorer lists the items of every loaded plugin on an RPS UI panel and adds them to the player's inventory. It opens from a Quick Launch button of Mods Config FO4 VR, or the Open button of its own page there (`data/mod/ModsConfigFO4/Config/VR_Mod_Explorer/spec.json`, deployed with the DLL); both run the client function `open`.

## Layout

- `src/game/`: the item index, the searches and adding items (`SpawnBrowser`). It draws nothing and includes no UI code, so another UI can be put over it.
- `src/panel/`: the panel. `ExplorerPanel` draws and queues what was clicked; `Panels` registers with RPS UI Framework; `OnScreenKeyboard` and `TextLine` are the searches' keyboard and text; `Style` is the RPS UI theme.
- `src/Host.*`: opening and closing, from RPS UI's input callback. `src/ModsConfig.*`: the Quick Launch entry and its function `open`.
- `preview/`: `ModExplorerPreview.exe`, the panel with sample items on the desktop; `--capture <folder>` saves it as PNG.
- `external/ModsConfigFO4/`: Mods Config FO4 VR's client header, copied as is and never edited (`ORIGIN.txt`).
- `tests/`: targeted tests.

## Build and tests

- Build and deploy: `cmake --preset custom-fast`, then `cmake --build build-fast --config Release`. Deploys `VR_Mod_Explorer.dll` and its PDB to `F4SE/Plugins` under the mod folder set by `COPY_PLUGIN_BASE_PATH` in `CMakeUserPresets.json`.
- Tests: `cmake --build build-fast --config Release --target build_tests`, then `ctest --test-dir build-fast -C Release --output-on-failure`.
- Runtime identity: DLL and F4SE registration `VR_Mod_Explorer`; Mods Config client name `VR_Mod_Explorer`; log `Documents\My Games\Fallout4VR\F4SE\VR_Mod_Explorer.log`. It has no settings.

## What it does not own

RPS UI Framework owns the panels' rendering, the pointer, the theme and keyboard capture; this mod uses its public headers only. Mods Config FO4 VR owns its menu.

## Invariants

- The index holds names and FormIDs only, never engine pointers. A form is looked up again when its item is added.
- Game data is touched on the game thread. The render thread draws and queues actions; an F4SE task applies them.
- Load order comes from the engine's file list, never from FormIDs, whose full and light indices cannot encode it.
- The panel opens only inside an RPS UI input callback whose frame is ready, so it is never asked for while Mods Config's menu still has the controllers. Mods Config is shown again only after the player closed the panel, or when the panel did not open; `restoreMenu` does nothing to a menu that is not minimized.
- Without RPS UI Framework the Quick Launch button says so; without Mods Config FO4 VR nothing opens the panel.
