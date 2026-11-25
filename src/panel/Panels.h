#pragma once

#include <RPS_UI_Framework/Framework.h>

#include <cstdint>

// The mod's two panels in RPS UI Framework: the main panel, and the keyboard panel that
// follows under it. Any thread but the render thread. The desktop preview replaces this with its own window.
namespace mod_explorer::panels
{
    // Layouts in ImGui units; RPS UI picks the textures' resolution.
    inline constexpr float kMainWidth = 1440.0f;
    inline constexpr float kMainHeight = 900.0f;
    inline constexpr float kKeyboardWidth = 2080.0f;
    inline constexpr float kKeyboardHeight = 480.0f;
    // The main panel's width in game units.
    inline constexpr float kDefaultSize = 96.0f;
    inline constexpr float kMinimumSize = 72.0f;
    inline constexpr float kMaximumSize = 180.0f;

    struct Callbacks
    {
        rpsui::api::framework::PanelSetupCallback setup{ nullptr };
        rpsui::api::framework::PanelDrawCallback draw{ nullptr };
    };

    // Registers both panels, once. False, logged, without RPS UI Framework 2.0.
    [[nodiscard]] bool install(const Callbacks& main, const Callbacks& keyboard) noexcept;
    // False, logged, when RPS UI Framework refuses it.
    [[nodiscard]] bool open(const rpsui::api::framework::PanelPose& pose) noexcept;
    // Closes the keyboard panel with the main panel.
    void close() noexcept;
    // Once per input frame: opens the keyboard panel under the main panel while wanted, moves
    // it whenever the main panel is moved or resized, and closes it otherwise.
    void syncKeyboard(bool wanted) noexcept;
    // The main panel back where it opened, at its default size. False, logged, when refused.
    [[nodiscard]] bool resetLayout() noexcept;
}
