#include "PCH.h"

#include "Host.h"

#include "ModsConfig.h"
#include "RpsUi.h"
#include "panel/ExplorerPanel.h"
#include "panel/Panels.h"

#include <RPS_UI_Framework/Input.h>

namespace mod_explorer::host
{
    namespace
    {
        namespace input = rpsui::api::input;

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
            double restoreAt{ 0.0 };
            // Input callback only. Each hand's trigger last frame, held as down while the panel is closed so the
            // press that opened it never counts, and a trigger whose press closed the panel, kept from the game
            // until it is released.
            std::array<bool, 2> triggerDown{ true, true };
            std::array<bool, 2> triggerDrain{};               // Input callback only: 0 while Mods Config's menu is not waiting for the panel.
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

        void serviceOpenRequest(State& s, bool usable, double now)
        {
            const double until = s.openUntil;
            if (until <= 0.0) {
                return;
            }
            // Where Mods Config's menu opens, so going from one to the other does not move the view.
            const auto pose = usable ? panels::openingPose() : std::nullopt;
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

        // A trigger pressed with the hand's ray off the panel and its keyboard closes the panel, as a press beside
        // a menu does. While the panel is open, and until that press is released, the trigger is kept from the game.
        void serviceOutsidePress(State& s, const input::Frame& frame)
        {
            constexpr std::uint64_t kTrigger = std::uint64_t{ 1 } << 33;
            input::Capture capture;
            for (unsigned hand = 0; hand < 2; ++hand) {
                const bool open = panel::isOpen();
                const bool down = (frame.hands[hand].pressed & kTrigger) != 0;
                const bool rising = down && !s.triggerDown[hand];
                s.triggerDown[hand] = down || !open;
                if (!down) {
                    s.triggerDrain[hand] = false;
                }
                if (rising && open && frame.hands[hand].valid &&
                    !panels::handOnPanels(hand ? rpsui::api::framework::PhysicalHand::Right : rpsui::api::framework::PhysicalHand::Left)) {
                    s.triggerDrain[hand] = true;
                    panel::closeByPlayer();
                    logger::info("Closed by a trigger off the panel ({} hand)", hand ? "right" : "left");
                }
                if (panel::isOpen() || s.triggerDrain[hand]) {
                    capture.buttons[hand] = kTrigger;
                }
            }
            (void)s.input->capture(s.token, &capture);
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
                    serviceOutsidePress(s, *frame);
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
            return "VR Mod Explorer needs RPS UI Framework 2.1.";
        }
        if (!s.sessionReady) {
            return "VR Mod Explorer opens only in a loaded game.";
        }
        s.openUntil = seconds() + kOpenWithinSeconds;
        return nullptr;
    }
}
