/*
 * ModExplorerPreview.exe: the explorer's panel on the desktop, without the game. The panel's own
 * callbacks run in a LocalPanelHost with RPS UI's default theme, as RPS UI runs them in the
 * headset. It lists sample items, and adding one changes no game.
 *
 * Mouse: the pointer and trigger. Right click: Back (a grip tap). Wheel: the stick's scroll.
 * Keyboard: typing in a search.
 * --capture <folder> writes the panel and its keyboard to PNG instead of opening the window.
 */
#include "PCH.h"

#include "panel/ExplorerPanel.h"

#include <RPS_UI_Framework/ImGuiPanelHost.h>
#include <RPS_UI_Framework/ThemeDefaults.h>

#include <ShlObj.h>
#include <d3d11.h>
#include <dxgi.h>
#include <shellapi.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <fstream>
#include <iterator>

namespace fs = std::filesystem;
namespace fw = rpsui::api::framework;
namespace explorer = mod_explorer;
using Microsoft::WRL::ComPtr;

// The window shows the panel; nothing registers with RPS UI.
namespace mod_explorer::panels
{
    bool install(const Callbacks&, const Callbacks&) noexcept { return true; }
    bool open(const fw::PanelPose&) noexcept { return true; }
    void close() noexcept {}
    void syncKeyboard(bool) noexcept {}
    bool resetLayout() noexcept { return true; }
}

namespace
{
    ComPtr<ID3D11Device> g_device;
    ComPtr<ID3D11DeviceContext> g_context;

    void check(HRESULT result, const char* what)
    {
        if (FAILED(result)) {
            throw std::runtime_error(std::string(what) + " failed");
        }
    }

    [[nodiscard]] fs::path knownFolder(const KNOWNFOLDERID& id)
    {
        PWSTR raw = nullptr;
        fs::path result;
        if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &raw))) {
            result = raw;
        }
        CoTaskMemFree(raw);
        return result;
    }

    // RPS UI's default faces, from Windows' fonts.
    struct Faces
    {
        std::array<std::vector<char>, fw::kFontRoleCount> bytes;

        void load()
        {
            const auto folder = knownFolder(FOLDERID_Fonts);
            for (std::size_t role = 0; role < bytes.size(); ++role) {
                std::ifstream file(folder / std::string(rpsui::theme_defaults::kFonts[role].file), std::ios::binary);
                bytes[role].assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
            }
        }

        [[nodiscard]] rpsui::imgui_host::FaceSet set() const
        {
            rpsui::imgui_host::FaceSet faces{};
            for (std::size_t role = 0; role < bytes.size(); ++role) {
                faces[role] = { bytes[role].data(), bytes[role].size() };
            }
            return faces;
        }
    };

    [[nodiscard]] fw::PanelRegistration registration(const explorer::panels::Callbacks& callbacks, float width, float height)
    {
        fw::PanelRegistration panel{};
        panel.layoutWidth = width;
        panel.layoutHeight = height;
        panel.setupCallback = callbacks.setup;
        panel.drawCallback = callbacks.draw;
        return panel;
    }

    [[nodiscard]] fw::PanelRegistration mainRegistration()
    {
        return registration(explorer::panel::mainCallbacks(), explorer::panels::kMainWidth, explorer::panels::kMainHeight);
    }

    [[nodiscard]] fw::PanelRegistration keyboardRegistration()
    {
        return registration(explorer::panel::keyboardCallbacks(), explorer::panels::kKeyboardWidth, explorer::panels::kKeyboardHeight);
    }

    void writePng(ID3D11Texture2D* texture, const fs::path& file)
    {
        D3D11_TEXTURE2D_DESC desc{};
        texture->GetDesc(&desc);
        desc.BindFlags = 0;
        desc.Usage = D3D11_USAGE_STAGING;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> staging;
        check(g_device->CreateTexture2D(&desc, nullptr, &staging), "Staging texture");
        g_context->CopyResource(staging.Get(), texture);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check(g_context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Texture map");
        ComPtr<IWICImagingFactory> factory;
        check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)), "WIC");
        ComPtr<IWICStream> stream;
        check(factory->CreateStream(&stream), "WIC stream");
        check(stream->InitializeFromFilename(file.c_str(), GENERIC_WRITE), "PNG file");
        ComPtr<IWICBitmapEncoder> encoder;
        check(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "PNG encoder");
        check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "PNG encoder");
        ComPtr<IWICBitmapFrameEncode> frame;
        check(encoder->CreateNewFrame(&frame, nullptr), "PNG frame");
        check(frame->Initialize(nullptr), "PNG frame");
        check(frame->SetSize(desc.Width, desc.Height), "PNG size");
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
        check(frame->SetPixelFormat(&format), "PNG format");
        check(frame->WritePixels(desc.Height, mapped.RowPitch, mapped.RowPitch * desc.Height, static_cast<BYTE*>(mapped.pData)), "PNG pixels");
        check(frame->Commit(), "PNG frame");
        check(encoder->Commit(), "PNG file");
        g_context->Unmap(staging.Get(), 0);
    }

    // A panel drawn into a texture. A point given is pressed and released first.
    struct CapturedPanel
    {
        rpsui::imgui_host::LocalPanelHost host;
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<ID3D11RenderTargetView> view;
        UINT width, height;

        CapturedPanel(const fw::PanelRegistration& panel, const Faces& faces) :
            host(g_device.Get(), g_context.Get(), panel, faces.set()), width(static_cast<UINT>(panel.layoutWidth)), height(static_cast<UINT>(panel.layoutHeight))
        {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = width;
            desc.Height = height;
            desc.MipLevels = desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BindFlags = D3D11_BIND_RENDER_TARGET;
            check(g_device->CreateTexture2D(&desc, nullptr, &texture), "Panel texture");
            check(g_device->CreateRenderTargetView(texture.Get(), nullptr, &view), "Panel target");
        }

        void frames(int count, std::optional<std::pair<float, float>> press = std::nullopt)
        {
            for (int i = 0; i < count; ++i) {
                const float clear[4]{ 0, 0, 0, 0 };
                g_context->ClearRenderTargetView(view.Get(), clear);
                rpsui::imgui_host::PanelInput input{};
                input.pixelWidth = width;
                input.pixelHeight = height;
                input.pointerValid = press.has_value();
                if (press) {
                    input.pointerX = press->first;
                    input.pointerY = press->second;
                    input.primaryDown = i == count / 2;
                }
                host.frame(view.Get(), input);
                explorer::panel::applyPreviewActions();
            }
        }
    };

    int capture(const fs::path& folder, const Faces& faces)
    {
        fs::create_directories(folder);
        if (!explorer::panel::open({})) {
            throw std::runtime_error("The panel did not open");
        }
        CapturedPanel main(mainRegistration(), faces);
        CapturedPanel keyboard(keyboardRegistration(), faces);
        main.frames(8);
        main.frames(12, std::pair{ 140.0f, 306.0f });  // The second item source.
        writePng(main.texture.Get(), folder / "01-items.png");
        main.frames(12, std::pair{ 700.0f, 282.0f });  // The item search.
        explorer::panel::service(std::array{ explorer::panel::KeyEvent{ true, L'p' }, explorer::panel::KeyEvent{ true, L'i' } });
        main.frames(4);
        writePng(main.texture.Get(), folder / "02-search.png");
        keyboard.frames(8);
        writePng(keyboard.texture.Get(), folder / "03-keyboard.png");
        main.frames(12, std::pair{ 400.0f, 378.0f });  // The first item.
        main.frames(4);
        writePng(main.texture.Get(), folder / "04-item.png");
        return 0;
    }

    // ---- the window ------------------------------------------------------------------------

    std::vector<explorer::panel::KeyEvent> g_keys;
    float g_wheel = 0.0f;
    bool g_back = false;
    UINT g_resizeWidth = 0, g_resizeHeight = 0;

    LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
    {
        switch (message) {
        case WM_CHAR:
            if (wparam >= 32) {
                g_keys.push_back({ true, static_cast<std::uint32_t>(wparam) });
            }
            return 0;
        case WM_KEYDOWN:
            g_keys.push_back({ false, static_cast<std::uint32_t>(wparam) });
            return 0;
        case WM_MOUSEWHEEL:
            g_wheel += static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam)) / WHEEL_DELTA;
            return 0;
        case WM_RBUTTONUP:
            g_back = true;
            return 0;
        case WM_SIZE:
            if (wparam != SIZE_MINIMIZED) {
                g_resizeWidth = LOWORD(lparam);
                g_resizeHeight = HIWORD(lparam);
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, message, wparam, lparam);
        }
    }

    int run(HINSTANCE instance, const Faces& faces)
    {
        WNDCLASSEXW windowClass{ sizeof(windowClass), CS_CLASSDC, windowProc, 0, 0, instance, nullptr, LoadCursorW(nullptr, IDC_ARROW), nullptr, nullptr,
            L"ModExplorerPreview", nullptr };
        RegisterClassExW(&windowClass);
        RECT frame{ 0, 0, static_cast<LONG>(explorer::panels::kMainWidth), static_cast<LONG>(explorer::panels::kMainHeight) };
        AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW, FALSE);
        HWND hwnd = CreateWindowW(windowClass.lpszClassName, L"VR Mod Explorer preview", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
            frame.right - frame.left, frame.bottom - frame.top, nullptr, nullptr, instance, nullptr);

        DXGI_SWAP_CHAIN_DESC desc{};
        desc.BufferCount = 2;
        desc.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.OutputWindow = hwnd;
        desc.SampleDesc.Count = 1;
        desc.Windowed = TRUE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        ComPtr<IDXGISwapChain> swap;
        check(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &desc, &swap, &g_device,
                  nullptr, &g_context),
            "Direct3D 11 device");
        ComPtr<ID3D11RenderTargetView> backBuffer;
        const auto createBackBuffer = [&] {
            ComPtr<ID3D11Texture2D> buffer;
            check(swap->GetBuffer(0, IID_PPV_ARGS(&buffer)), "Back buffer");
            check(g_device->CreateRenderTargetView(buffer.Get(), nullptr, &backBuffer), "Back buffer target");
        };
        createBackBuffer();
        std::optional<rpsui::imgui_host::LocalPanelHost> host;
        host.emplace(g_device.Get(), g_context.Get(), mainRegistration(), faces.set());
        ShowWindow(hwnd, SW_SHOWDEFAULT);

        LARGE_INTEGER frequency{}, last{};
        QueryPerformanceFrequency(&frequency);
        QueryPerformanceCounter(&last);
        for (bool done = false; !done;) {
            MSG message{};
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
                done |= message.message == WM_QUIT;
            }
            if (done) {
                break;
            }
            if (g_resizeWidth && g_resizeHeight) {
                backBuffer.Reset();
                check(swap->ResizeBuffers(0, g_resizeWidth, g_resizeHeight, DXGI_FORMAT_UNKNOWN, 0), "Resize");
                createBackBuffer();
                g_resizeWidth = g_resizeHeight = 0;
            }
            RECT client{};
            GetClientRect(hwnd, &client);
            const auto width = static_cast<float>((std::max)(client.right, 1L));
            const auto height = static_cast<float>((std::max)(client.bottom, 1L));
            LARGE_INTEGER now{};
            QueryPerformanceCounter(&now);
            const float delta = static_cast<float>(now.QuadPart - last.QuadPart) / static_cast<float>(frequency.QuadPart);
            last = now;

            POINT cursor{};
            GetCursorPos(&cursor);
            ScreenToClient(hwnd, &cursor);
            rpsui::imgui_host::PanelInput input{};
            input.pixelWidth = static_cast<std::uint32_t>(width);
            input.pixelHeight = static_cast<std::uint32_t>(height);
            input.deltaSeconds = delta;
            input.pointerValid = GetForegroundWindow() == hwnd && cursor.x >= 0 && cursor.y >= 0 && cursor.x < client.right && cursor.y < client.bottom;
            input.pointerX = static_cast<float>(cursor.x) * explorer::panels::kMainWidth / width;
            input.pointerY = static_cast<float>(cursor.y) * explorer::panels::kMainHeight / height;
            input.primaryDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            // The host turns a stick's deflection into scroll over the frame; one wheel notch is one step.
            input.scrollAxisY = g_wheel / (rpsui::imgui_host::kWheelUnitsPerSecond * std::clamp(delta, 1.0f / 240.0f, 0.1f));
            g_wheel = 0.0f;

            const float clear[4]{ 0.02f, 0.03f, 0.02f, 1.0f };
            g_context->ClearRenderTargetView(backBuffer.Get(), clear);
            (void)explorer::panel::open({});  // Closing in the preview reopens the panel.
            host->frame(backBuffer.Get(), input, fw::PhysicalHand::Right, std::exchange(g_back, false));
            explorer::panel::service(std::exchange(g_keys, {}));
            explorer::panel::applyPreviewActions();
            swap->Present(1, 0);
        }
        host.reset();
        DestroyWindow(hwnd);
        return 0;
    }
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    try {
        check(CoInitializeEx(nullptr, COINIT_MULTITHREADED), "COM");
        Faces faces;
        faces.load();
        if (argc == 3 && std::wstring_view(argv[1]) == L"--capture") {
            check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &g_device, nullptr, &g_context),
                "Direct3D 11 WARP device");
            return capture(fs::absolute(argv[2]), faces);
        }
        return run(instance, faces);
    } catch (const std::exception& error) {
        MessageBoxA(nullptr, error.what(), "VR Mod Explorer preview", MB_ICONERROR);
        return 1;
    }
}
