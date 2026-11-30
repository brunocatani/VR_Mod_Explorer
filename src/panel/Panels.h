#pragma once

#include <RPS_UI_Framework/Framework.h>

#include <cstdint>
#include <optional>

// The mod's two panels in RPS UI Framework: the main panel, and the keyboard panel that
// follows under it. Any thread but the render thread. The desktop preview replaces this with its own window.
namespace mod_explorer::panels
{
    // Layouts in ImGui units; RPS UI picks the textures' resolution.
    inline constexpr float kMainWidth = 1440.0f;
    inline constexpr float kMainHeight = 900.0f;
    inline constexpr float kKeyboardWidth = 2080.0f;
    inline constexpr float kKeyboardHeight = 480.0f;
    // The main panel's width in game units. The default is its layout at the size Mods Config FO4 VR
    // shows its menu's at Mods Config's default fScale, which RPS UI's opening pose gives; the player may
    // resize it to twice that.
    inline constexpr float kDefaultSize = 180.0f;
    inline constexpr float kMinimumSize = 72.0f;
    inline constexpr float kMaximumSize = 360.0f;

    struct Callbacks
    {
        rpsui::api::framework::PanelSetupCallback setup{ nullptr };
        rpsui::api::framework::PanelDrawCallback draw{ nullptr };
    };

    // Registers both panels, once. False, logged, without RPS UI Framework 2.1.
    [[nodiscard]] bool install(const Callbacks& main, const Callbacks& keyboard) noexcept;
    // Game thread. Where Mods Config FO4 VR opens its menu, for the main panel (RPS UI's
    // getOpeningPose); nullopt while RPS UI cannot give it.
    [[nodiscard]] std::optional<rpsui::api::framework::PanelPose> openingPose() noexcept;
    // Input callback: whether the hand's UI ray is on the main panel or its keyboard (RPS UI's
    // getPointedPanel). True when RPS UI cannot tell, so an unknown answer never closes the panel.
    [[nodiscard]] bool handOnPanels(rpsui::api::framework::PhysicalHand hand) noexcept;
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
