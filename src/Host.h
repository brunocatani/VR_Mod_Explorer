#pragma once

// Opens and closes the panel: RPS UI's input, the game session, the headset's pose and the
// return to Mods Config.
namespace mod_explorer::host
{
    // Once the game's data is loaded: registers the panels and subscribes to RPS UI's input.
    void start();
    // Whether a game is loaded; a load closes the panel.
    void setSessionReady(bool ready) noexcept;
    // Asks for the panel as Mods Config's menu minimizes. Null when asked, else why not, for the player.
    [[nodiscard]] const char* requestOpen() noexcept;
}
