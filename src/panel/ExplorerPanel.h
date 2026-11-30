#pragma once

#include "Panels.h"

#include <RPS_UI_Framework/Framework.h>

#include <cstdint>
#include <span>

/**
 * The explorer's panel: the item sources on its rail, the items beside them, each item's add
 * actions, and the two searches with their on-screen keyboard. It draws on the render thread
 * and queues what was clicked; the game thread applies it, so game data is only touched there.
 */
namespace mod_explorer::panel
{
    struct KeyEvent
    {
        bool character{ false };  // code is a UTF-16 unit; otherwise a virtual key.
        std::uint32_t code{ 0 };
    };

    [[nodiscard]] panels::Callbacks mainCallbacks() noexcept;
    [[nodiscard]] panels::Callbacks keyboardCallbacks() noexcept;

    // Game thread, once the game's data is loaded: builds the item index ahead of the first opening.
    void buildIndex();
    // Game thread. The pose's size is replaced by the one the panel was last left at.
    [[nodiscard]] bool open(rpsui::api::framework::PanelPose pose);
    void close() noexcept;
    [[nodiscard]] bool isOpen() noexcept;
    // Game thread: closes the panel as the player's close does, so Mods Config's menu comes back.
    void closeByPlayer() noexcept;
    // True once after the player closed the panel.
    [[nodiscard]] bool takeClosedByPlayer() noexcept;
    // True while a search is being typed, which is also when the physical keyboard is captured.
    [[nodiscard]] bool keyboardWanted() noexcept;
    // Game thread, once per input frame: the keyboard panel and the physical keyboard's input.
    void service(std::span<const KeyEvent> keys);

#ifdef MOD_EXPLORER_PREVIEW
    // Applies what was clicked; the game does it in an F4SE task.
    void applyPreviewActions();
#endif
}
