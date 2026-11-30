# VR Mod Explorer

VR Mod Explorer is a Fallout 4 VR mod that lists the items of every loaded mod on a panel in the world and adds them to your inventory.

It began as the Spawner of RobCo PALM's menu and is now an independent mod. It no longer needs RobCo PALM: it opens from Mods Config FO4 VR.

## Features

- Every loaded plugin's weapons, armor, ammo, aid, books, misc items and keys, in load order, with one list of all ammo first. With Flying BRICKS loaded, that list holds its rounds alone.
- Search the mods and the items, with the on-screen keyboard or your own.
- Add an item in several quantities; a weapon also offers its ammo.
- Carry the panel with grip, resize it at its edges, and draw it with your RPS UI theme.

## Requirements

Fallout 4 VR, F4SEVR, [RPS UI Framework](https://github.com/brunocatani/RPS_UI_Framework) 2.0 or newer, and [Mods Config FO4 VR](https://github.com/ArthurHub/F4VR-Mods-Config), which opens it.

## Using it

Open Mods Config FO4 VR and press **Open** beside **VR Mod Explorer** in the Quick Launch section of its front page, or on VR Mod Explorer's page in its list of mods. Mods Config steps aside while the panel is open and comes back once you close it. A grip tap goes back: from a search, from an item, then closes the panel.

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
