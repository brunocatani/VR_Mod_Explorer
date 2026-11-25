#pragma once

// The button in the Quick Launch section of Mods Config FO4 VR's front page. Game thread only.
namespace mod_explorer::mods_config
{
    // From F4SE's kPostLoad on.
    void connect() noexcept;
    // Shows Mods Config's menu again. Nothing while it is not minimized, so a menu the player
    // showed or closed meanwhile is left as it is.
    void restoreMenu() noexcept;
}
