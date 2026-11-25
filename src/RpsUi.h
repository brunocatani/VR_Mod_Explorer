#pragma once

#include <RPS_UI_Framework/Client.h>

#include <Windows.h>

namespace mod_explorer
{
    // RPS UI Framework's discovery export; null while it is not loaded, or older than 2.0.
    [[nodiscard]] inline rpsui::api::QueryInterfaceV1 rpsUiQuery() noexcept
    {
        const auto module = GetModuleHandleW(rpsui::api::kModuleName);
        return module ? reinterpret_cast<rpsui::api::QueryInterfaceV1>(GetProcAddress(module, rpsui::api::kQueryExportName)) : nullptr;
    }
}
