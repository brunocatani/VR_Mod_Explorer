#pragma once

#include <RPS_UI_Framework/ThemeStyle.h>

#include <imgui.h>

// The player's RPS UI theme as this mod's panels draw with it: its colours, its faces and
// the controls shared by every page. Render thread only.
namespace mod_explorer::style
{
    using rpsui::api::framework::FontRole;

    // Binds a callback's theme and faces for its scope. Outside one, theme() is RPS UI's
    // built-in theme and face() is ImGui's current font.
    class FrameScope
    {
    public:
        FrameScope(const rpsui::api::framework::Theme* theme, void* const* fonts) noexcept;
        ~FrameScope();
        FrameScope(const FrameScope&) = delete;
        FrameScope& operator=(const FrameScope&) = delete;
    };

    [[nodiscard]] const rpsui::api::framework::Theme& theme() noexcept;
    [[nodiscard]] ImFont* face(FontRole role) noexcept;

    [[nodiscard]] inline ImVec4 accent(float alpha = 1.0f) noexcept { return rpsui::imgui_host::color(theme().accent, alpha); }
    [[nodiscard]] inline ImVec4 text(float alpha = 1.0f) noexcept { return rpsui::imgui_host::color(theme().text, alpha); }
    [[nodiscard]] inline ImVec4 muted(float alpha = 1.0f) noexcept { return rpsui::imgui_host::color(theme().textMuted, alpha); }
    [[nodiscard]] inline ImVec4 surface(float alpha = 1.0f) noexcept { return rpsui::imgui_host::color(theme().background, alpha); }
    [[nodiscard]] inline ImVec4 border(float alpha = 1.0f) noexcept { return rpsui::imgui_host::color(theme().border, alpha); }

    // The theme's style on the context a setup callback bound, then this mod's denser layout.
    void applyToContext() noexcept;

    class Font
    {
    public:
        Font(FontRole role, float size) { ImGui::PushFont(face(role), size); }
        ~Font() { ImGui::PopFont(); }
        Font(const Font&) = delete;
        Font& operator=(const Font&) = delete;
    };

    // A hand-drawn control's box, the way every RPS UI panel shows a chosen choice
    // (rpsui::imgui_host::pushChosen): an accent tint, a thick accent outline and, for its
    // label, accent ink (inkFor). Hovered gets a lighter tint.
    void chosenBox(ImDrawList* draw, ImVec2 minimum, ImVec2 maximum, bool chosen, bool hovered);
    [[nodiscard]] inline ImVec4 inkFor(bool chosen, bool hovered) noexcept { return chosen || hovered ? accent() : muted(); }
    // ImGui's button with its label shrunk to fit.
    [[nodiscard]] bool button(const char* label, ImVec2 size = {}, bool selected = false);

    // The panel's border and its eight resize handles, with the pointer's resize cursor.
    void resizeFrame(rpsui::api::framework::ResizeHandle hovered, rpsui::api::framework::ResizeHandle active);
}
