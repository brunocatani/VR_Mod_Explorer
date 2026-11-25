#include "PCH.h"

#include "ModsConfig.h"

#include "Host.h"

#include <ModsConfigFO4Api.h>

namespace mod_explorer::mods_config
{
    namespace
    {
        using ::mods_config::api::FunctionResult;
        using ::mods_config::api::ModsConfigFO4Client;
        using ::mods_config::api::Params;

        FunctionResult open(const Params&)
        {
            if (const char* refused = host::requestOpen()) {
                return { .done = false, .message = refused };
            }
            ModsConfigFO4Client::get().minimizeMenu();
            return { .done = true, .message = {} };
        }
    }

    void connect() noexcept
    {
        try {
            auto& client = ModsConfigFO4Client::get();
            client.addQuickLaunch("open",
                { .text = "VR Mod Explorer", .help = "Browse the items of every loaded mod and add them to your inventory.", .buttonText = {} }, &open);
            if (const int error = client.connect("VR_Mod_Explorer"); error != 0) {
                logger::error("Mods Config FO4 VR not connected ({}): nothing can open the panel", error);
            } else {
                logger::info("Connected to Mods Config FO4 VR (API {})", client.apiVersion());
            }
        } catch (...) {
            logger::error("Connecting to Mods Config FO4 VR failed");
        }
    }

    void restoreMenu() noexcept
    {
        try {
            ModsConfigFO4Client::get().restoreMenu();
        } catch (...) {
            logger::error("Showing Mods Config FO4 VR's menu again failed");
        }
    }
}
