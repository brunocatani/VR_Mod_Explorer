#include "PCH.h"

#include "Panels.h"

#include "../RpsUi.h"

#include <RPS_UI_Framework/ImGuiBuild.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <cstdio>

namespace mod_explorer::panels
{
    namespace
    {
        namespace fw = rpsui::api::framework;

        struct State
        {
            std::mutex mutex;
            const fw::Api* api{ nullptr };
            std::uint64_t owner{ 0 };
            std::uint64_t main{ 0 };
            std::uint64_t keyboard{ 0 };
            std::uint64_t mainSequence{ 0 };
            std::uint64_t keyboardSequence{ 0 };
            std::uint64_t keyboardFollows{ 0 };  // The main panel's state sequence the keyboard's pose was built from.
            bool keyboardOpen{ false };
            bool keyboardRefused{ false };
        };

        [[nodiscard]] State& state() noexcept
        {
            static State value;
            return value;
        }

        void closeKeyboardLocked(State& s) noexcept
        {
            if (!std::exchange(s.keyboardOpen, false)) {
                return;
            }
            fw::PanelPresentation presentation{};
            presentation.sequence = ++s.keyboardSequence;
            if (const auto result = s.api->submitPanelPresentation(s.owner, s.keyboard, &presentation); result != rpsui::api::Result::Ok) {
                logger::error("Keyboard panel close refused ({})", static_cast<std::uint32_t>(result));
            }
        }
    }

    bool install(const Callbacks& main, const Callbacks& keyboard) noexcept
    {
        auto& s = state();
        std::scoped_lock lock(s.mutex);
        if (s.main) {
            return true;
        }
        if (rpsui::api::acquire(rpsUiQuery(), s.api) != rpsui::api::Result::Ok) {
            s.api = nullptr;
            logger::error("RPS UI Framework 2.1 is required");
            return false;
        }

        fw::ConsumerRegistration consumer{};
        std::snprintf(consumer.consumerId, sizeof(consumer.consumerId), "vr_mod_explorer");
        std::snprintf(consumer.displayName, sizeof(consumer.displayName), "VR Mod Explorer");
        fw::ConsumerHandle handle{};
        if (const auto result = s.api->registerConsumer(&consumer, &handle); result != rpsui::api::Result::Ok) {
            logger::error("RPS UI Framework refused the registration ({})", static_cast<std::uint32_t>(result));
            s.api = nullptr;
            return false;
        }
        s.owner = handle.ownerToken;

        fw::PanelRegistration panel{};
        std::snprintf(panel.panelId, sizeof(panel.panelId), "vr_mod_explorer.main");
        std::snprintf(panel.displayName, sizeof(panel.displayName), "VR Mod Explorer");
        panel.layoutWidth = kMainWidth;
        panel.layoutHeight = kMainHeight;
        panel.defaultPhysicalWidth = kDefaultSize;
        panel.minimumPhysicalWidth = kMinimumSize;
        panel.maximumPhysicalWidth = kMaximumSize;
        panel.sortOrder = 310;
        // Grip held on the panel carries it; the keyboard follows it. Both curve as Mods Config's menu does.
        panel.flags = static_cast<std::uint32_t>(fw::PanelFlag::ConfigNavigation) | static_cast<std::uint32_t>(fw::PanelFlag::Movable) |
            static_cast<std::uint32_t>(fw::PanelFlag::Curved);
        panel.imgui = RPSUI_IMGUI_BUILD();
        panel.setupCallback = main.setup;
        panel.drawCallback = main.draw;
        if (const auto result = s.api->registerPanel(s.owner, &panel, &s.main); result != rpsui::api::Result::Ok) {
            logger::error("RPS UI Framework refused the panel ({})", static_cast<std::uint32_t>(result));
            (void)s.api->unregisterConsumer(s.owner);
            s.api = nullptr;
            s.main = 0;
            return false;
        }

        // Fixed size: it takes the main panel's width and follows its resizes instead.
        std::snprintf(panel.panelId, sizeof(panel.panelId), "vr_mod_explorer.keyboard");
        std::snprintf(panel.displayName, sizeof(panel.displayName), "VR Mod Explorer keyboard");
        panel.layoutWidth = kKeyboardWidth;
        panel.layoutHeight = kKeyboardHeight;
        panel.sortOrder = 311;
        panel.flags = static_cast<std::uint32_t>(fw::PanelFlag::ConfigNavigation) | static_cast<std::uint32_t>(fw::PanelFlag::FixedSize) |
            static_cast<std::uint32_t>(fw::PanelFlag::Curved);
        panel.setupCallback = keyboard.setup;
        panel.drawCallback = keyboard.draw;
        if (const auto result = s.api->registerPanel(s.owner, &panel, &s.keyboard); result != rpsui::api::Result::Ok) {
            s.keyboard = 0;
            logger::error("RPS UI Framework refused the keyboard panel ({}); only the physical keyboard types", static_cast<std::uint32_t>(result));
        }
        logger::info("Panels registered with RPS UI Framework");
        return true;
    }

    std::optional<fw::PanelPose> openingPose() noexcept
    {
        auto& s = state();
        std::scoped_lock lock(s.mutex);
        fw::PanelPose pose;
        if (!s.main || s.api->getOpeningPose(s.owner, s.main, &pose) != rpsui::api::Result::Ok) {
            return std::nullopt;
        }
        return pose;
    }

    bool handOnPanels(fw::PhysicalHand hand) noexcept
    {
        auto& s = state();
        std::scoped_lock lock(s.mutex);
        std::uint64_t pointed{ 0 };
        if (!s.main || s.api->getPointedPanel(s.owner, hand, &pointed) != rpsui::api::Result::Ok) {
            return true;
        }
        return pointed != 0 && (pointed == s.main || pointed == s.keyboard);
    }

    bool open(const fw::PanelPose& pose) noexcept
    {
        auto& s = state();
        std::scoped_lock lock(s.mutex);
        if (!s.main || !s.api->isFrameworkReady()) {
            return false;
        }
        fw::PanelPresentation presentation{};
        presentation.sequence = ++s.mainSequence;
        presentation.open = 1;
        presentation.pose = pose;
        if (const auto result = s.api->submitPanelPresentation(s.owner, s.main, &presentation); result != rpsui::api::Result::Ok) {
            logger::error("RPS UI Framework refused to open the panel ({})", static_cast<std::uint32_t>(result));
            return false;
        }
        return true;
    }

    void close() noexcept
    {
        auto& s = state();
        std::scoped_lock lock(s.mutex);
        if (!s.main) {
            return;
        }
        closeKeyboardLocked(s);
        fw::PanelPresentation presentation{};
        presentation.sequence = ++s.mainSequence;
        if (const auto result = s.api->submitPanelPresentation(s.owner, s.main, &presentation); result != rpsui::api::Result::Ok) {
            logger::error("RPS UI Framework refused to close the panel ({})", static_cast<std::uint32_t>(result));
        }
    }

    void syncKeyboard(bool wanted) noexcept
    {
        auto& s = state();
        std::scoped_lock lock(s.mutex);
        if (!s.keyboard) {
            return;
        }
        fw::PanelState main;
        if (!wanted || s.api->getPanelState(s.owner, s.main, &main) != rpsui::api::Result::Ok || !main.open) {
            closeKeyboardLocked(s);
            return;
        }
        if (s.keyboardOpen && s.keyboardFollows == main.sequence) {
            return;
        }

        // The main panel's own axes, one gap below its bottom edge.
        fw::PanelPresentation presentation{};
        presentation.sequence = ++s.keyboardSequence;
        presentation.open = 1;
        auto& pose = presentation.pose;
        pose = main.pose;
        pose.physicalHeight = pose.physicalWidth * kKeyboardHeight / kKeyboardWidth;
        const float drop = main.pose.physicalHeight * 0.5f + main.pose.physicalWidth * 0.02f + pose.physicalHeight * 0.5f;
        for (std::size_t axis = 0; axis < 3; ++axis) {
            pose.center[axis] = main.pose.center[axis] - main.pose.up[axis] * drop;
        }
        if (const auto result = s.api->submitPanelPresentation(s.owner, s.keyboard, &presentation); result != rpsui::api::Result::Ok) {
            if (!std::exchange(s.keyboardRefused, true)) {
                logger::error("RPS UI Framework refused to open the keyboard panel ({}); only the physical keyboard types", static_cast<std::uint32_t>(result));
            }
            return;
        }
        s.keyboardOpen = true;
        s.keyboardFollows = main.sequence;
    }

    bool resetLayout() noexcept
    {
        auto& s = state();
        std::scoped_lock lock(s.mutex);
        if (s.main && s.api->resetPanelLayout(s.owner, s.main) == rpsui::api::Result::Ok) {
            return true;
        }
        logger::warn("RPS UI Framework refused to reset the panel's layout");
        return false;
    }
}
