#include "PCH.h"

#include "Host.h"
#include "ModsConfig.h"

#include <ShlObj.h>
#include <spdlog/sinks/basic_file_sink.h>

namespace
{
    void initializeLog()
    {
        PWSTR documents = nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_Documents, KF_FLAG_DEFAULT, nullptr, &documents))) {
            CoTaskMemFree(documents);
            throw std::runtime_error("Documents folder is unavailable");
        }
        const auto directory = std::filesystem::path(documents) / L"My Games" / L"Fallout4VR" / L"F4SE";
        CoTaskMemFree(documents);
        std::filesystem::create_directories(directory);
        auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>((directory / L"VR_Mod_Explorer.log").string(), true);
        auto log = std::make_shared<spdlog::logger>("VR_Mod_Explorer", std::move(sink));
        log->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
        log->flush_on(spdlog::level::info);
        spdlog::set_default_logger(std::move(log));
    }

    void F4SEAPI onMessage(F4SE::MessagingInterface::Message* message) noexcept
    {
        if (!message) {
            return;
        }
        try {
            using Messages = F4SE::MessagingInterface;
            switch (message->type) {
            case Messages::kPostLoad:
                mod_explorer::mods_config::connect();
                break;
            case Messages::kGameDataReady:
                mod_explorer::host::start();
                break;
            case Messages::kPreLoadGame:
                mod_explorer::host::setSessionReady(false);
                break;
            case Messages::kNewGame:
                mod_explorer::host::setSessionReady(true);
                break;
            case Messages::kPostLoadGame:
                // F4SEVR sends the result as the pointer value, not a pointer to a bool.
                mod_explorer::host::setSessionReady(message->data != nullptr);
                break;
            default:
                break;
            }
        } catch (const std::exception& error) {
            spdlog::error("Message handling failed: {}", error.what());
        } catch (...) {
            spdlog::error("Message handling failed: unknown exception");
        }
    }
}

// Query rejects the editor and anything but Fallout4VR.exe 1.2.72.0 (the module version, never
// QueryInterface::RuntimeVersion(), which reports F4SEVR's flat-compatibility value).
extern "C" __declspec(dllexport) bool F4SEAPI F4SEPlugin_Query(
    const F4SE::QueryInterface* query, F4SE::PluginInfo* info) noexcept
{
    try {
        if (!query || !info) {
            return false;
        }
        initializeLog();
        info->infoVersion = F4SE::PluginInfo::kVersion;
        info->name = "VR_Mod_Explorer";
        info->version = 1;
        if (query->IsEditor() || !REL::Module::IsVR() ||
            REL::Module::get().version() != F4SE::RUNTIME_VR_1_2_72) {
            spdlog::error("Fallout4VR.exe 1.2.72.0 is required");
            return false;
        }
        spdlog::info("Query complete");
        return true;
    } catch (...) {
        return false;
    }
}

extern "C" __declspec(dllexport) bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* load) noexcept
{
    try {
        if (!load) {
            return false;
        }
        F4SE::Init(load, false);
        const auto* messaging = F4SE::GetMessagingInterface();
        if (!messaging || !messaging->RegisterListener(onMessage)) {
            spdlog::error("F4SE message registration failed");
            return false;
        }
        spdlog::info("Load complete");
        return true;
    } catch (...) {
        return false;
    }
}
