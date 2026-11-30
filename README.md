# VR Mod Explorer

VR Mod Explorer is a Fallout 4 VR mod that lists the items of every loaded mod on a panel in the world and adds them to your inventory.

It began as the Spawner of RPS UI Framework's menu, the one RobCo PALM's Config opened, and is now a mod of its own. It needs neither that menu nor RobCo PALM: it opens from Mods Config FO4 VR.

## Features

- Every loaded plugin's weapons, armor, ammo, aid, books, misc items and keys, in load order, with one list of all ammo first. With Flying BRICKS loaded, that list holds its rounds alone.
- Search the mods and the items, with the on-screen keyboard or your own.
- Add an item in several quantities; a weapon also offers its ammo.
- Carry the panel with grip, resize it at its edges, and draw it with your RPS UI theme.

## Requirements

- Fallout 4 VR and [F4SEVR](https://f4se.silverlock.org/).
- [RPS UI Framework](https://www.nexusmods.com/fallout4/mods/108951) 2.0.2 or newer, which draws the panel.
- [Mods Config FO4 VR](https://www.nexusmods.com/fallout4/mods/110945), which opens it.

## Installing

Install the zip from [Releases](https://github.com/brunocatani/VR_Mod_Explorer/releases/latest) with your mod manager. It puts these into `Data`:

```text
F4SE/Plugins/VR_Mod_Explorer.dll
ModsConfigFO4/Config/VR_Mod_Explorer/spec.json
```

The mod has no plugin file, no settings file and nothing to set up.

## Using it

Open Mods Config FO4 VR (hold both thumbsticks pressed in) and press **Open** beside **VR Mod Explorer** in the Quick Launch section of its front page, or on VR Mod Explorer's page in its list of mods. Mods Config steps aside while the panel is open and comes back once you close it.

- The panel opens as far away, as large and as curved as Mods Config FO4 VR's menu, upright just under eye level. Tuning Mods Config's distance, curve and scale moves it too.
- A grip tap goes back: from a search, from an item, then closes the panel.
- A trigger press beside the panel closes it. The press does not reach the game.

## Troubleshooting

The log is `Documents\My Games\Fallout4VR\F4SE\VR_Mod_Explorer.log`. Without RPS UI Framework the Quick Launch button says so in place of opening the panel; without Mods Config FO4 VR nothing opens it.

## Building

The build needs CommonLibF4VR, RPS UI Framework's checkout (`RPSUI_INCLUDE_DIR`) and Dear ImGui's (`IMGUI_DIR`), vcpkg at `VCPKG_ROOT`, and your local paths in `CMakeUserPresets.json`, copied from `CMakeUserPresets.json.template`.

```powershell
cmake --preset custom-fast
cmake --build build-fast --config Release
cmake --build build-fast --config Release --target build_tests
ctest --test-dir build-fast -C Release --output-on-failure
```

`ModExplorerPreview.exe` shows the panel with sample items on the desktop, without the game. It does not validate VR input or stereo presentation.

## License

GNU General Public License version 3 or later (`GPL-3.0-or-later`). See [COPYRIGHT](COPYRIGHT) and [LICENSE](LICENSE). Third-party components retain their licenses; their notices are in [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt).
