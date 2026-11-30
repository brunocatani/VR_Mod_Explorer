#include "PCH.h"

#include "ExplorerPanel.h"

#include "../game/SpawnBrowser.h"
#include "OnScreenKeyboard.h"
#include "Style.h"

#include <RPS_UI_Framework/ImGuiBuild.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <cctype>
#include <cfloat>
#include <limits>

namespace mod_explorer::panel
{
    namespace
    {
        namespace fw = rpsui::api::framework;
        using style::Font;
        using style::FontRole;

        // Which search the keyboard panel types into; None hides it.
        enum class SearchField : std::uint8_t
        {
            None,
            Sources,
            Items,
        };

        enum class ActionKind : std::uint8_t
        {
            Close,
            Back,
            ResetLayout,
            SelectSource,
            SelectCategory,
            OpenItem,
            AddItem,
            ItemList,
            EditSearch,
            ClearSearch,
        };

        struct Action
        {
            ActionKind kind{ ActionKind::Close };
            std::size_t index{ 0 };
            std::uint32_t formId{ 0 };
        };

        // The panel mutex: the browser, the search lines and the keyboard.
        std::mutex s_mutex;
        SpawnBrowser s_browser;
        TextLine s_sourceSearch;
        TextLine s_itemSearch;
        float s_sourceScroll = 0.0f;
        float s_itemScroll = 0.0f;
        OnScreenKeyboard s_keyboard;

        // Read lock-free by the game thread to decide whether the keyboard panel is up.
        std::atomic<SearchField> s_search{ SearchField::None };
        std::atomic_bool s_open{ false };
        std::atomic_bool s_closedByPlayer{ false };
        // The player's width, kept while the game runs; 0 until the panel was first shown, so it first
        // opens at the opening pose's width.
        std::atomic<float> s_size{ 0.0f };

        constexpr std::size_t kActionLimit = 32;
        std::mutex s_actionMutex;
        std::vector<Action> s_actions;
        bool s_applyScheduled = false;

        // Back presses that met a busy panel mutex. Render thread only.
        bool s_mainBack = false;
        bool s_keyboardBack = false;

        [[nodiscard]] ImU32 packed(const ImVec4& color) noexcept { return ImGui::ColorConvertFloat4ToU32(color); }

        [[nodiscard]] TextLine* searchLine(SearchField field) noexcept
        {
            switch (field) {
            case SearchField::Sources: return &s_sourceSearch;
            case SearchField::Items: return &s_itemSearch;
            case SearchField::None: break;
            }
            return nullptr;
        }

        void applySearchesLocked()
        {
            s_browser.setPluginSearch(s_sourceSearch.text());
            s_browser.setItemSearch(s_itemSearch.text());
        }

        void closedByPlayer()
        {
            if (isOpen()) {
                close();
                s_closedByPlayer.store(true, std::memory_order_release);
            }
        }

        void applyLocked(const Action& action)
        {
            switch (action.kind) {
            case ActionKind::Close:
                closedByPlayer();
                break;
            case ActionKind::Back:
                // The search's keyboard first, then the item's actions, then the panel.
                if (s_search.exchange(SearchField::None, std::memory_order_acq_rel) == SearchField::None && !s_browser.back()) {
                    closedByPlayer();
                }
                break;
            case ActionKind::ResetLayout:
                if (panels::resetLayout()) {
                    s_size.store(panels::kDefaultSize, std::memory_order_release);
                }
                break;
            case ActionKind::SelectSource:
                (void)s_browser.selectPlugin(action.index);
                break;
            case ActionKind::SelectCategory:
                (void)s_browser.selectCategory(action.index);
                break;
            case ActionKind::OpenItem:
                if (s_browser.openItem(action.formId)) {
                    s_search.store(SearchField::None, std::memory_order_release);
                }
                break;
            case ActionKind::AddItem:
                (void)s_browser.activateMenuAction(action.index, action.formId);
                break;
            case ActionKind::ItemList:
                (void)s_browser.back();
                break;
            case ActionKind::EditSearch: {
                const auto field = static_cast<SearchField>(action.index);
                s_search.store(s_search.load(std::memory_order_acquire) == field ? SearchField::None : field, std::memory_order_release);
                break;
            }
            case ActionKind::ClearSearch:
                if (auto* line = searchLine(static_cast<SearchField>(action.index))) {
                    line->clear();
                    applySearchesLocked();
                }
                break;
            }
        }

        // Game thread.
        void applyActions()
        {
            std::vector<Action> actions;
            {
                std::scoped_lock lock(s_actionMutex);
                actions.swap(s_actions);
                s_applyScheduled = false;
            }
            std::scoped_lock lock(s_mutex);
            for (const auto& action : actions) {
                if (isOpen()) {
                    applyLocked(action);
                }
            }
        }

        void queue(Action action)
        {
            std::scoped_lock lock(s_actionMutex);
            if (s_actions.size() >= kActionLimit) {
                return;
            }
            s_actions.push_back(action);
#ifndef MOD_EXPLORER_PREVIEW
            if (s_applyScheduled) {
                return;
            }
            if (const auto* tasks = F4SE::GetTaskInterface()) {
                s_applyScheduled = true;
                tasks->AddTask([] { applyActions(); });
            }
#endif
        }

        void queue(ActionKind kind, std::size_t index = 0, std::uint32_t formId = 0) { queue(Action{ kind, index, formId }); }

        // ---- controls ------------------------------------------------------------------------

        // "SomeMod_Patch.esp" as "Some Mod Patch.esp".
        [[nodiscard]] std::string readableName(std::string_view name)
        {
            const auto upper = [](char c) { return std::isupper(static_cast<unsigned char>(c)) != 0; };
            const auto lower = [](char c) { return std::islower(static_cast<unsigned char>(c)) != 0; };
            std::string text;
            for (std::size_t i = 0; i < name.size(); ++i) {
                if (i > 0 && upper(name[i]) && (lower(name[i - 1]) || (upper(name[i - 1]) && i + 1 < name.size() && lower(name[i + 1])))) {
                    text.push_back(' ');
                }
                text.push_back(name[i] == '_' ? ' ' : name[i]);
            }
            return text;
        }

        // Size at which wrapped text fits its box, stepping down from `largest` so a long name
        // stays readable in full. Text still too tall at `smallest` is left to the clip rect.
        [[nodiscard]] float fitWrappedSize(ImFont* font, const char* text, float wrap, float height, float largest, float smallest)
        {
            float size = largest;
            while (size > smallest && font->CalcTextSizeA(size, FLT_MAX, wrap, text).y > height) {
                size -= 1.0f;
            }
            return (std::max)(size, smallest);
        }

        void caption(const char* label)
        {
            Font font(FontRole::Interface, 18);
            ImGui::TextColored(style::muted(), "%s", label);
        }

        void heading(const char* title, const char* subtitle)
        {
            {
                Font font(FontRole::Strong, 40);
                ImGui::TextUnformatted(title);
            }
            // Always one line of one height, so a changed subtitle never moves the rows under the pointer.
            Font font(FontRole::Interface, 24);
            const float lineHeight = ImGui::GetTextLineHeightWithSpacing();
            const float natural = ImGui::CalcTextSize(subtitle).x;
            const float available = ImGui::GetContentRegionAvail().x;
            const float top = ImGui::GetCursorPosY();
            {
                Font fitted(FontRole::Interface, natural > available ? 24 * available / natural : 24);
                ImGui::TextColored(style::muted(), "%s", subtitle);
            }
            ImGui::SetCursorPosY(top + lineHeight);
            ImGui::Dummy({ 0, 12 });
        }

        // A rail row: the source's name and how many items it has.
        [[nodiscard]] bool sourceRow(const char* label, std::size_t count, bool selected)
        {
            constexpr float kHeight = 58.0f;
            std::array<char, 24> badge{};
            std::snprintf(badge.data(), badge.size(), "%zu", count);
            const auto minimum = ImGui::GetCursorScreenPos();
            const float width = ImGui::GetContentRegionAvail().x;
            const bool clicked = ImGui::InvisibleButton(label, { width, kHeight });
            const bool hovered = ImGui::IsItemHovered();
            auto* draw = ImGui::GetWindowDrawList();
            style::chosenBox(draw, minimum, { minimum.x + width, minimum.y + kHeight }, selected, hovered);

            const auto ink = packed(style::inkFor(selected, hovered));
            auto* font = style::face(FontRole::Interface);
            const float right = minimum.x + width - 12 - font->CalcTextSizeA(16, FLT_MAX, 0, badge.data()).x - 8;
            const float wrap = right - minimum.x - 16;
            const auto name = readableName(label);
            const float size = fitWrappedSize(font, name.c_str(), wrap, kHeight - 6, 20.0f, 14.0f);
            const auto extent = font->CalcTextSizeA(size, FLT_MAX, wrap, name.c_str());
            draw->PushClipRect({ minimum.x + 16, minimum.y }, { right, minimum.y + kHeight }, true);
            draw->AddText(font, size, { minimum.x + 16, minimum.y + (std::max)(5.0f, (kHeight - extent.y) * 0.5f) }, ink, name.c_str(), nullptr, wrap);
            draw->PopClipRect();
            draw->AddText(font, 16, { right + 8, minimum.y + 21 }, ink, badge.data());
            if (hovered) {
                ImGui::SetTooltip("%s", label);
            }
            return clicked;
        }

        // A search line. Clicking it opens the keyboard panel, or closes it again; the X beside
        // it clears the search.
        void searchField(const char* id, const char* placeholder, SearchField field, float& scroll)
        {
            constexpr float kHeight = 44.0f;
            const auto& line = *searchLine(field);
            const bool hasText = !line.text().empty();
            const float width = ImGui::GetContentRegionAvail().x - (hasText ? kHeight + 6.0f : 0.0f);
            ImGui::PushID(id);
            const ImVec2 start = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("field", { width, kHeight })) {
                queue(ActionKind::EditSearch, static_cast<std::size_t>(field));
            }
            ImGui::SetCursorScreenPos(start);
            drawLineField(line, width, kHeight, 22.0f, placeholder, scroll, s_search.load(std::memory_order_acquire) == field);
            if (hasText) {
                ImGui::SameLine(0, 6);
                Font font(FontRole::Interface, 20);
                if (style::button("X", { kHeight, kHeight })) {
                    queue(ActionKind::ClearSearch, static_cast<std::size_t>(field));
                }
            }
            ImGui::PopID();
        }

        // ---- pages ---------------------------------------------------------------------------

        void drawTopBar()
        {
            const auto origin = ImGui::GetWindowPos();
            const float width = ImGui::GetWindowWidth();
            ImGui::GetWindowDrawList()->AddLine({ origin.x, origin.y + 94 }, { origin.x + width, origin.y + 94 }, packed(style::muted(0.24f)));
            ImGui::SetCursorPos({ 28, 30 });
            {
                Font font(FontRole::Strong, 30);
                ImGui::TextUnformatted("VR Mod Explorer");
            }
            ImGui::SetCursorPos({ width - 322, 20 });
            {
                Font font(FontRole::Interface, 24);
                if (style::button("< Back", { 100, 54 })) {
                    queue(ActionKind::Back);
                }
            }
            ImGui::SameLine(0, 10);
            {
                // The panel's size, and a reset of its size and place (grip held moves it).
                Font font(FontRole::Interface, 18);
                std::array<char, 32> label{};
                std::snprintf(label.data(), label.size(), "RESET %.0f%%", s_size.load(std::memory_order_acquire) / panels::kDefaultSize * 100);
                if (style::button(label.data(), { 126, 54 })) {
                    queue(ActionKind::ResetLayout);
                }
            }
            ImGui::SameLine(0, 10);
            if (style::button("X##close", { 52, 54 })) {
                queue(ActionKind::Close);
            }
        }

        void drawSources()
        {
            caption("ITEM SOURCES");
            ImGui::Dummy({ 0, 12 });
            if (!s_browser.indexBuilt()) {
                ImGui::TextWrapped("%s", s_browser.lastResult().c_str());
                return;
            }
            searchField("source-search", "Search mods", SearchField::Sources, s_sourceScroll);
            ImGui::Dummy({ 0, 8 });
            // The search stays in view while the source list scrolls under it.
            ImGui::BeginChild("sources", { 0, 0 });
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(s_browser.visiblePluginCount()));
            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    const auto index = s_browser.visiblePluginAt(static_cast<std::size_t>(row));
                    const auto* plugin = s_browser.pluginAt(index);
                    if (!plugin) {
                        continue;
                    }
                    ImGui::PushID(static_cast<int>(index));
                    if (sourceRow(plugin->name.c_str(), plugin->items.size(), index == s_browser.pluginCursor())) {
                        queue(ActionKind::SelectSource, index);
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();
        }

        void drawItems()
        {
            const auto* plugin = s_browser.pluginAt(s_browser.pluginCursor());
            heading("Items", plugin ? plugin->name.c_str() : "No item source");
            const auto categories = s_browser.categoryCount();
            constexpr float kGap = 6.0f;
            const float categoryWidth =
                (ImGui::GetContentRegionAvail().x - static_cast<float>(categories - 1) * kGap) / static_cast<float>(categories);
            for (std::size_t i = 0; i < categories; ++i) {
                if (i) {
                    ImGui::SameLine(0, kGap);
                }
                ImGui::PushID(static_cast<int>(i));
                Font font(FontRole::Interface, 18);
                if (style::button(s_browser.categoryName(i).data(), { categoryWidth, 36 }, i == s_browser.categoryCursor())) {
                    queue(ActionKind::SelectCategory, i);
                }
                ImGui::PopID();
            }
            ImGui::Dummy({ 0, 10 });
            searchField("item-search", "Search items", SearchField::Items, s_itemScroll);
            ImGui::Dummy({ 0, 10 });

            constexpr auto kFlags = ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersInnerH;
            if (!ImGui::BeginTable("items", 3, kFlags, { 0, 0 })) {
                return;
            }
            ImGui::TableSetupColumn("ITEM", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("TYPE", ImGuiTableColumnFlags_WidthFixed, 130);
            ImGui::TableSetupColumn("FORM ID", ImGuiTableColumnFlags_WidthFixed, 120);
            {
                Font font(FontRole::Interface, 18);
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableNextRow(ImGuiTableRowFlags_Headers, 34);
                for (int column = 0; const char* name : { "ITEM", "TYPE", "FORM ID" }) {
                    ImGui::TableSetColumnIndex(column++);
                    ImGui::TableHeader(name);
                }
            }
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(s_browser.filteredItemCount()));
            while (clipper.Step()) {
                for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                    const auto index = static_cast<std::size_t>(row);
                    const auto* item = s_browser.filteredItemAt(index);
                    if (!item) {
                        continue;
                    }
                    ImGui::PushID(row);
                    ImGui::TableNextRow(0, 46);
                    ImGui::TableSetColumnIndex(0);
                    if (ImGui::Selectable(item->name.c_str(), index == s_browser.itemCursor(), ImGuiSelectableFlags_SpanAllColumns, { 0, 30 })) {
                        queue(ActionKind::OpenItem, 0, item->formId);
                    }
                    ImGui::TableSetColumnIndex(1);
                    {
                        Font font(FontRole::Interface, 17);
                        ImGui::TextColored(style::muted(), "%s", s_browser.categoryName(item->category).data());
                    }
                    ImGui::TableSetColumnIndex(2);
                    {
                        Font font(FontRole::Mono, 16);
                        ImGui::TextColored(style::muted(), "%08X", item->formId);
                    }
                    ImGui::PopID();
                }
            }
            ImGui::EndTable();
        }

        void drawItemActions()
        {
            const auto* item = s_browser.currentItem();
            ImGui::BeginChild("item-head", { 0, 104 }, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoScrollbar);
            heading(item ? item->name.c_str() : "Selected item", "Add this item to your inventory.");
            {
                Font font(FontRole::Mono, 15);
                ImGui::TextColored(style::muted(), "%08X  /  %s", s_browser.menuFormId(), item ? s_browser.categoryName(item->category).data() : "");
            }
            ImGui::EndChild();
            ImGui::Dummy({ 0, 18 });
            caption("QUANTITY & ACTIONS");
            ImGui::Dummy({ 0, 12 });
            const float width = (std::min)(320.0f, (ImGui::GetContentRegionAvail().x - 16) / 2);
            for (std::size_t i = 0; i < s_browser.menuActionCount(); ++i) {
                const auto* action = s_browser.menuActionAt(i);
                if (!action) {
                    continue;
                }
                if (i % 2) {
                    ImGui::SameLine(0, 16);
                }
                ImGui::PushID(static_cast<int>(i));
                {
                    Font font(FontRole::Interface, 28);
                    if (style::button(action->label.c_str(), { width, 76 }, i == 0)) {
                        queue(ActionKind::AddItem, i, s_browser.menuFormId());
                    }
                }
                ImGui::PopID();
                if (i % 2) {
                    ImGui::Dummy({ 0, 8 });
                }
            }
            ImGui::Dummy({ 0, 20 });
            {
                Font font(FontRole::Interface, 16);
                ImGui::TextColored(style::muted(), "%s", s_browser.lastResult().c_str());
            }
            ImGui::Dummy({ 0, 16 });
            if (style::button("< Item list", { 160, 44 })) {
                queue(ActionKind::ItemList);
            }
        }

        void drawBody()
        {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { 18.0f, 24.0f });
            ImGui::PushStyleColor(ImGuiCol_Border, style::border());
            ImGui::PushStyleColor(ImGuiCol_ChildBg, style::surface(0.7f));
            const float rail = std::clamp(ImGui::GetContentRegionAvail().x * 0.17f, 280.0f, 320.0f);
            ImGui::BeginChild("rail", { rail, 0.0f }, ImGuiChildFlags_AlwaysUseWindowPadding);
            drawSources();
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::SameLine(0, 0);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
            ImGui::BeginChild("workspace", { 0.0f, 0.0f }, ImGuiChildFlags_AlwaysUseWindowPadding);
            if (!s_browser.indexBuilt()) {
                ImGui::TextWrapped("%s", s_browser.lastResult().c_str());
            } else if (s_browser.view() == SpawnView::ItemMenu) {
                drawItemActions();
            } else {
                drawItems();
            }
            ImGui::EndChild();
            ImGui::PopStyleColor(2);
            ImGui::PopStyleVar();
        }

        constexpr ImGuiWindowFlags kWindowFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus;

        // The panel's one window, filling it. Always paired with endWindow().
        void beginWindow(const char* name, const fw::PanelDrawFrame& frame)
        {
            ImGui::SetNextWindowPos({ 0, 0 }, ImGuiCond_Always);
            ImGui::SetNextWindowSize({ frame.layoutWidth, frame.layoutHeight }, ImGuiCond_Always);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::Begin(name, nullptr, kWindowFlags);
            const auto minimum = ImGui::GetWindowPos();
            ImGui::GetWindowDrawList()->AddRectFilled(minimum, { minimum.x + frame.layoutWidth, minimum.y + frame.layoutHeight }, packed(style::surface()));
        }

        void endWindow()
        {
            ImGui::End();
            ImGui::PopStyleVar();
        }

        void logOnce(std::atomic_bool& logged, const char* what) noexcept
        {
            if (!logged.exchange(true, std::memory_order_relaxed)) {
                logger::error("{} failed", what);
            }
        }

        // ---- RPS UI's callbacks (render thread) -------------------------------------------------

        void setUp(const fw::PanelSetup* setup, float cursorScale) noexcept
        {
            if (!setup || setup->size < sizeof(*setup)) {
                return;
            }
            RPSUI_IMGUI_BIND(setup->imgui);
            style::FrameScope scope(setup->theme, setup->fonts);
            style::applyToContext();
            ImGui::GetStyle().MouseCursorScale = cursorScale;
        }

        void RPSUI_CALL setUpMain(const fw::PanelSetup* setup, void*) noexcept { setUp(setup, 1.0f); }

        // The keyboard panel has more layout units per metre; its cursor stays the main panel's size.
        void RPSUI_CALL setUpKeyboard(const fw::PanelSetup* setup, void*) noexcept { setUp(setup, panels::kKeyboardWidth / panels::kMainWidth); }

        void RPSUI_CALL drawMain(const fw::PanelDrawFrame* frame, void*) noexcept
        {
            if (!frame || frame->size < sizeof(*frame)) {
                return;
            }
            s_mainBack |= frame->backPressed != 0;
            if (std::isfinite(frame->physicalWidth)) {
                s_size.store(std::clamp(frame->physicalWidth, panels::kMinimumSize, panels::kMaximumSize), std::memory_order_release);
            }
            std::unique_lock lock(s_mutex, std::try_to_lock);
            if (!lock.owns_lock() || !isOpen()) {
                return;
            }
            try {
                RPSUI_IMGUI_BIND(frame->imgui);
                style::FrameScope scope(frame->theme, frame->fonts);
                Font font(FontRole::Interface, 26);
                beginWindow("Explorer##root", *frame);
                if (std::exchange(s_mainBack, false)) {
                    queue(ActionKind::Back);
                }
                drawTopBar();
                constexpr float kBodyTop = 94.0f;
                ImGui::SetCursorPos({ 0.0f, kBodyTop });
                ImGui::BeginChild("body", { frame->layoutWidth, frame->layoutHeight - kBodyTop }, ImGuiChildFlags_None);
                drawBody();
                ImGui::EndChild();
                style::resizeFrame(frame->hoveredResizeHandle, frame->activeResizeHandle);
                endWindow();
            } catch (...) {
                static std::atomic_bool logged{ false };
                logOnce(logged, "Drawing the panel");
            }
        }

        void RPSUI_CALL drawKeyboard(const fw::PanelDrawFrame* frame, void*) noexcept
        {
            if (!frame || frame->size < sizeof(*frame)) {
                return;
            }
            s_keyboardBack |= frame->backPressed != 0;
            std::unique_lock lock(s_mutex, std::try_to_lock);
            auto* line = lock.owns_lock() && isOpen() ? searchLine(s_search.load(std::memory_order_acquire)) : nullptr;
            if (!line) {
                return;
            }
            try {
                RPSUI_IMGUI_BIND(frame->imgui);
                style::FrameScope scope(frame->theme, frame->fonts);
                beginWindow("Keyboard##root", *frame);
                const auto minimum = ImGui::GetWindowPos();
                ImGui::GetWindowDrawList()->AddRect({ minimum.x + 3.0f, minimum.y + 3.0f },
                    { minimum.x + frame->layoutWidth - 3.0f, minimum.y + frame->layoutHeight - 3.0f }, packed(style::accent(0.24f)));
                if (std::exchange(s_keyboardBack, false)) {
                    queue(ActionKind::Back);
                }
                if (s_keyboard.draw(*line)) {
                    s_search.store(SearchField::None, std::memory_order_release);
                }
                applySearchesLocked();
                endWindow();
            } catch (...) {
                static std::atomic_bool logged{ false };
                logOnce(logged, "Drawing the keyboard");
            }
        }
    }

    panels::Callbacks mainCallbacks() noexcept { return { &setUpMain, &drawMain }; }
    panels::Callbacks keyboardCallbacks() noexcept { return { &setUpKeyboard, &drawKeyboard }; }

    void buildIndex()
    {
        std::scoped_lock lock(s_mutex);
        (void)s_browser.ensureIndexBuilt();
    }

    bool open(fw::PanelPose pose)
    {
        if (isOpen()) {
            return true;
        }
        buildIndex();
        if (const float size = s_size.load(std::memory_order_acquire); size > 0.0f) {
            pose.physicalWidth = size;
        }
        pose.physicalHeight = pose.physicalWidth * panels::kMainHeight / panels::kMainWidth;
        if (!panels::open(pose)) {
            return false;
        }
        s_open.store(true, std::memory_order_release);
        return true;
    }

    void close() noexcept
    {
        if (!s_open.exchange(false, std::memory_order_acq_rel)) {
            return;
        }
        s_search.store(SearchField::None, std::memory_order_release);
        panels::close();
        std::scoped_lock lock(s_actionMutex);
        s_actions.clear();
    }

    bool isOpen() noexcept { return s_open.load(std::memory_order_acquire); }

    void closeByPlayer() noexcept { closedByPlayer(); }

    bool takeClosedByPlayer() noexcept { return s_closedByPlayer.exchange(false, std::memory_order_acq_rel); }

    bool keyboardWanted() noexcept { return isOpen() && s_search.load(std::memory_order_acquire) != SearchField::None; }

    void service(std::span<const KeyEvent> keys)
    {
        panels::syncKeyboard(keyboardWanted());
        if (keys.empty()) {
            return;
        }
        std::scoped_lock lock(s_mutex);
        auto* line = searchLine(s_search.load(std::memory_order_acquire));
        if (!line) {
            return;
        }
        for (const auto& key : keys) {
            if (key.character) {
                typeCharacter(*line, key.code);
            } else if (key.code == VK_RETURN) {
                s_search.store(SearchField::None, std::memory_order_release);
            } else {
                (void)applyEditKey(*line, key.code);
            }
        }
        applySearchesLocked();
    }

#ifdef MOD_EXPLORER_PREVIEW
    void applyPreviewActions() { applyActions(); }
#endif
}
