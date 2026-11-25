#include "PCH.h"

#include "Style.h"

#include <RPS_UI_Framework/ThemeDefaults.h>

#include <algorithm>
#include <cfloat>
#include <cstring>

namespace mod_explorer::style
{
    namespace
    {
        const rpsui::api::framework::Theme* s_theme{ nullptr };
        void* const* s_fonts{ nullptr };

        [[nodiscard]] ImU32 packed(const ImVec4& color) noexcept { return ImGui::ColorConvertFloat4ToU32(color); }
    }

    FrameScope::FrameScope(const rpsui::api::framework::Theme* theme, void* const* fonts) noexcept
    {
        s_theme = theme;
        s_fonts = fonts;
    }

    FrameScope::~FrameScope()
    {
        s_theme = nullptr;
        s_fonts = nullptr;
    }

    const rpsui::api::framework::Theme& theme() noexcept
    {
        static const auto builtIn = rpsui::theme_defaults::defaultTheme();
        return s_theme ? *s_theme : builtIn;
    }

    ImFont* face(FontRole role) noexcept
    {
        auto* font = s_fonts ? static_cast<ImFont*>(s_fonts[static_cast<std::size_t>(role)]) : nullptr;
        return font ? font : ImGui::GetFont();
    }

    void applyToContext() noexcept
    {
        rpsui::imgui_host::applyTheme(theme());
        auto& style = ImGui::GetStyle();
        style.FontSizeBase = theme().fontSize;
        style.FontScaleMain = 1.0f;
        style.WindowPadding = { 0.0f, 0.0f };
        style.FramePadding = { 10.0f, 6.0f };
        style.CellPadding = { 18.0f, 8.0f };
        style.ItemSpacing = { 8.0f, 4.0f };
        style.ItemInnerSpacing = { 8.0f, 7.0f };
        style.ScrollbarSize = 18.0f;
        style.GrabMinSize = 20.0f;
        style.SeparatorTextPadding = { 18.0f, 5.0f };
        auto& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.FontDefault = face(FontRole::Interface);
    }

    void chosenBox(ImDrawList* draw, ImVec2 minimum, ImVec2 maximum, bool chosen, bool hovered)
    {
        if (chosen || hovered) {
            draw->AddRectFilled(minimum, maximum, packed(accent(chosen ? 0.20f : 0.12f)), theme().rounding);
        }
        draw->AddRect(minimum, maximum, packed(chosen ? accent() : border()), theme().rounding,
            chosen ? theme().borderWidth * 2.0f : theme().borderWidth);
    }

    bool button(const char* label, ImVec2 size, bool selected)
    {
        // ImGui's button keeps the input and the ID; the label is drawn below, fitted to it.
        if (selected) {
            rpsui::imgui_host::pushChosen(theme());
        }
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0, 0, 0, 0));
        const bool clicked = ImGui::Button(label, size);
        ImGui::PopStyleColor();
        if (selected) {
            rpsui::imgui_host::popChosen();
        }
        const auto minimum = ImGui::GetItemRectMin(), maximum = ImGui::GetItemRectMax();
        const char* end = std::strstr(label, "##");
        auto* font = ImGui::GetFont();
        float fontSize = ImGui::GetFontSize();
        auto extent = font->CalcTextSizeA(fontSize, FLT_MAX, 0, label, end);
        const float available = (std::max)(1.0f, maximum.x - minimum.x - 2 * ImGui::GetStyle().FramePadding.x);
        if (extent.x > available) {
            fontSize *= available / extent.x;
            extent = font->CalcTextSizeA(fontSize, FLT_MAX, 0, label, end);
        }
        const auto align = ImGui::GetStyle().ButtonTextAlign;
        auto* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(minimum, maximum, true);
        draw->AddText(font, fontSize,
            { minimum.x + (maximum.x - minimum.x - extent.x) * align.x, minimum.y + (maximum.y - minimum.y - extent.y) * align.y },
            ImGui::GetColorU32(selected || ImGui::IsItemHovered() ? accent() : text()), label, end);
        draw->PopClipRect();
        return clicked;
    }

    void resizeFrame(rpsui::api::framework::ResizeHandle hovered, rpsui::api::framework::ResizeHandle active)
    {
        using Handle = rpsui::api::framework::ResizeHandle;
        switch (active != Handle::None ? active : hovered) {
        case Handle::Left:
        case Handle::Right:
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            break;
        case Handle::Top:
        case Handle::Bottom:
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
            break;
        case Handle::TopLeft:
        case Handle::BottomRight:
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
            break;
        case Handle::TopRight:
        case Handle::BottomLeft:
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNESW);
            break;
        case Handle::None:
            break;
        }

        const ImVec2 minimum = ImGui::GetWindowPos();
        const ImVec2 maximum{ minimum.x + ImGui::GetWindowWidth(), minimum.y + ImGui::GetWindowHeight() };
        auto* draw = ImGui::GetWindowDrawList();
        const bool resizing = active != Handle::None;
        draw->AddRect({ minimum.x + 3.0f, minimum.y + 3.0f }, { maximum.x - 3.0f, maximum.y - 3.0f },
            packed(accent(resizing ? 0.72f : 0.24f)), 0.0f, resizing ? 3.0f : 1.0f);

        constexpr float kInset = 7.0f;
        constexpr float kCorner = 38.0f;
        constexpr float kEdge = 52.0f;
        const float left = minimum.x + kInset;
        const float right = maximum.x - kInset;
        const float top = minimum.y + kInset;
        const float bottom = maximum.y - kInset;
        const float middleX = (left + right) * 0.5f;
        const float middleY = (top + bottom) * 0.5f;
        const auto line = [&](ImVec2 from, ImVec2 to, Handle handle) {
            const float alpha = handle == active ? 1.0f : handle == hovered ? 0.92f : 0.10f;
            draw->AddLine(from, to, packed(accent(alpha)), handle == active ? 5.0f : handle == hovered ? 4.0f : 2.0f);
        };
        line({ left, top }, { left + kCorner, top }, Handle::TopLeft);
        line({ left, top }, { left, top + kCorner }, Handle::TopLeft);
        line({ right - kCorner, top }, { right, top }, Handle::TopRight);
        line({ right, top }, { right, top + kCorner }, Handle::TopRight);
        line({ left, bottom }, { left + kCorner, bottom }, Handle::BottomLeft);
        line({ left, bottom - kCorner }, { left, bottom }, Handle::BottomLeft);
        line({ right - kCorner, bottom }, { right, bottom }, Handle::BottomRight);
        line({ right, bottom - kCorner }, { right, bottom }, Handle::BottomRight);
        line({ left, middleY - kEdge * 0.5f }, { left, middleY + kEdge * 0.5f }, Handle::Left);
        line({ right, middleY - kEdge * 0.5f }, { right, middleY + kEdge * 0.5f }, Handle::Right);
        line({ middleX - kEdge * 0.5f, top }, { middleX + kEdge * 0.5f, top }, Handle::Top);
        line({ middleX - kEdge * 0.5f, bottom }, { middleX + kEdge * 0.5f, bottom }, Handle::Bottom);
    }
}
