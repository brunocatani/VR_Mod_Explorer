#include "PCH.h"

#include "Host.h"

#include "ModsConfig.h"
#include "RpsUi.h"
#include "panel/ExplorerPanel.h"

#include <RPS_UI_Framework/Input.h>

namespace mod_explorer::host
{
    namespace
    {
        namespace input = rpsui::api::input;

        // In front of the headset, a little under eye height, in game units.
        constexpr float kOpenDistance = 58.0f;
        constexpr float kOpenDrop = 10.0f;
        // Mods Config's menu minimizes on its next frame, and RPS UI then has its input back.
        constexpr double kOpenWithinSeconds = 2.0;
        // After the press that closed the panel, so that it does not press Mods Config's menu.
        constexpr double kRestoreAfterSeconds = 0.3;

        struct State
        {
            const input::Api* input{ nullptr };
            std::uint64_t token{ 0 };
            std::atomic_bool sessionReady{ false };
            std::atomic<double> openUntil{ 0.0 };  // 0 while nothing is asked.
            double restoreAt{ 0.0 };               // Input callback only: 0 while Mods Config's menu is not waiting for the panel.
        };

        [[nodiscard]] State& state() noexcept
        {
            static State value;
            return value;
        }

        [[nodiscard]] double seconds() noexcept
        {
            return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }

        // The headset's position and its forward direction flattened onto the floor.
        [[nodiscard]] std::optional<rpsui::api::framework::PanelPose> poseInFrontOfHeadset() noexcept
        {
            const auto* player = RE::PlayerCharacter::GetSingleton();
            const auto* hmd = player ? player->vrNodes.hmdNode : nullptr;
            if (!hmd) {
                return std::nullopt;
            }
            const auto& world = hmd->world;
            // A node's forward is its local +Y in world space.
            float x = world.rotate.entry[1].x, y = world.rotate.entry[1].y;
            const float length = std::hypot(x, y);
            if (!std::isfinite(length) || length < 0.05f || !std::isfinite(world.translate.x) || !std::isfinite(world.translate.y) ||
                !std::isfinite(world.translate.z)) {
                return std::nullopt;
            }
            x /= length;
            y /= length;
            rpsui::api::framework::PanelPose pose;
            pose.center[0] = world.translate.x + x * kOpenDistance;
            pose.center[1] = world.translate.y + y * kOpenDistance;
            pose.center[2] = world.translate.z - kOpenDrop;
            pose.right[0] = y;  // forward x up
            pose.right[1] = -x;
            pose.right[2] = 0.0f;
            pose.front[0] = -x;
            pose.front[1] = -y;
            pose.front[2] = 0.0f;
            return pose;
        }

        void serviceOpenRequest(State& s, bool usable, double now)
        {
            const double until = s.openUntil;
            if (until <= 0.0) {
                return;
            }
            const auto pose = usable ? poseInFrontOfHeadset() : std::nullopt;
            if (pose && panel::open(*pose)) {
                s.openUntil = 0.0;
                s.restoreAt = 0.0;
                logger::info("Opened from Mods Config FO4 VR");
            } else if (now > until) {
                s.openUntil = 0.0;
                logger::warn("Not opened: RPS UI Framework's input, the headset's pose or the panel was not available");
                mods_config::restoreMenu();
            }
        }

        // Mods Config's menu again once the player closed the panel.
        void serviceRestore(State& s, double now)
        {
            if (panel::takeClosedByPlayer()) {
                s.restoreAt = now + kRestoreAfterSeconds;
            }
            if (!s.sessionReady) {
                s.restoreAt = 0.0;
            }
            if (s.restoreAt > 0.0 && now >= s.restoreAt) {
                s.restoreAt = 0.0;
                mods_config::restoreMenu();
            }
        }

        // The physical keyboard is asked for only while the panel's keyboard is up, so its
        // capture lapses by itself otherwise.
        void serviceKeyboard(const State& s)
        {
            input::KeyboardRead read;
            std::array<panel::KeyEvent, input::kKeyboardEventCapacity> keys{};
            const bool held = panel::keyboardWanted() && s.input->captureKeyboard(s.token, &read);
            const std::uint32_t count = held ? (std::min)(read.count, input::kKeyboardEventCapacity) : 0;
            for (std::uint32_t i = 0; i < count; ++i) {
                keys[i] = { read.events[i].kind == input::KeyboardEventKind::Character, read.events[i].code };
            }
            panel::service(std::span<const panel::KeyEvent>(keys.data(), count));
        }

        void RPSUI_CALL onInput(const input::Frame* frame, void*) noexcept
        {
            try {
                auto& s = state();
                const bool usable = frame && frame->ready && s.sessionReady;
                const double now = seconds();
                if (!usable) {
                    panel::close();
                }
                serviceOpenRequest(s, usable, now);
                serviceRestore(s, now);
                if (usable) {
                    serviceKeyboard(s);
                }
            } catch (...) {
                static bool logged = false;
                if (!std::exchange(logged, true)) {
                    logger::error("Input frame failed");
                }
            }
        }
    }

    void start()
    {
        auto& s = state();
        if (s.token) {
            return;
        }
        if (!panels::install(panel::mainCallbacks(), panel::keyboardCallbacks())) {
            return;
        }
        if (rpsui::api::acquire(rpsUiQuery(), s.input) != rpsui::api::Result::Ok) {
            logger::error("RPS UI Framework's input is not available");
            return;
        }
        s.token = s.input->subscribe(&onInput, nullptr);
        if (!s.token) {
            logger::error("RPS UI Framework refused the input subscription");
            return;
        }
        panel::buildIndex();
        logger::info("Ready");
    }

    void setSessionReady(bool ready) noexcept
    {
        auto& s = state();
        s.sessionReady = ready;
        if (!ready) {
            s.openUntil = 0.0;
            panel::close();
        }
    }

    const char* requestOpen() noexcept
    {
        auto& s = state();
        if (!s.token) {
            return "VR Mod Explorer needs RPS UI Framework 2.0.";
        }
        if (!s.sessionReady) {
            return "VR Mod Explorer opens only in a loaded game.";
        }
        s.openUntil = seconds() + kOpenWithinSeconds;
        return nullptr;
    }
}
