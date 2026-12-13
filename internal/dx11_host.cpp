#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11_1.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <array>
#include <atomic>
#include <mutex>
#include <utility>
#include "MinHook.h"
#include "imgui.h"
#include "backends/imgui_impl_win32.h"
#include "backends/imgui_impl_dx11.h"
#include "skeet_menu.h"
#include "cs2_overlay.h"
#include "cs2_features.h"
#include "dx11_host.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace dx11_host {
namespace {
using Microsoft::WRL::ComPtr;
using Present = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using ResizeBuffers = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
Present original_present = nullptr;
ResizeBuffers original_resize = nullptr;
void* present_target = nullptr;
void* resize_target = nullptr;
std::atomic<Status> status{Status::starting};
std::atomic<bool> stop_requested{false};
// Rendering, window messages, and cleanup serialize access to this DLL's own
// ImGui context. The recursive lock also handles synchronous Win32 callbacks
// produced by the Win32 backend (e.g. SetCapture/ReleaseCapture).
std::recursive_mutex ui_mutex;
ComPtr<IDXGISwapChain> selected_chain;
ComPtr<ID3D11Device> device;
ComPtr<ID3D11DeviceContext> context;
ComPtr<ID3D11RenderTargetView> target_view;
ImGuiContext* menu_context = nullptr;
HWND target_window = nullptr;
WNDPROC previous_proc = nullptr;
bool win32_ready = false;
bool dx11_ready = false;
bool menu_open = true;
bool resizing = false;
bool swallow_insert_release = false;
thread_local bool inside_present = false;

struct ContextScope {
    ImGuiContext* previous;
    explicit ContextScope(ImGuiContext* current)
        : previous(ImGui::GetCurrentContext()) { ImGui::SetCurrentContext(current); }
    ~ContextScope() { ImGui::SetCurrentContext(previous); }
};

template<class T> void Release(T*& pointer) {
    if (pointer) { pointer->Release(); pointer = nullptr; }
}

// The stock Dear ImGui D3D11 backend preserves its documented pipeline state,
// but it clears HS/DS/CS shaders and does not restore the output target that
// callers bind themselves. Preserve those additional pieces here as well.
struct AdditionalPipelineState {
    ID3D11DeviceContext* ctx;
    std::array<ID3D11RenderTargetView*, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> rtvs{};
    ID3D11DepthStencilView* dsv = nullptr;
    std::array<ID3D11UnorderedAccessView*, D3D11_1_UAV_SLOT_COUNT> uavs{};
    UINT uav_slots = D3D11_PS_CS_UAV_REGISTER_COUNT;
    ID3D11HullShader* hs = nullptr;
    ID3D11DomainShader* ds = nullptr;
    ID3D11ComputeShader* cs = nullptr;
    std::array<ID3D11ClassInstance*, 256> hs_instances{}, ds_instances{}, cs_instances{};
    UINT hs_count = 256, ds_count = 256, cs_count = 256;
    explicit AdditionalPipelineState(ID3D11DeviceContext* current) : ctx(current) {
        if (device->GetFeatureLevel() >= D3D_FEATURE_LEVEL_11_1)
            uav_slots = D3D11_1_UAV_SLOT_COUNT;
        ctx->OMGetRenderTargets(static_cast<UINT>(rtvs.size()), rtvs.data(), &dsv);
        ctx->OMGetRenderTargetsAndUnorderedAccessViews(0, nullptr, nullptr, 0, uav_slots, uavs.data());
        ctx->HSGetShader(&hs, hs_instances.data(), &hs_count);
        ctx->DSGetShader(&ds, ds_instances.data(), &ds_count);
        ctx->CSGetShader(&cs, cs_instances.data(), &cs_count);
    }
    ~AdditionalPipelineState() {
        UINT rtv_count = 0;
        for (UINT i = 0; i < rtvs.size(); ++i) if (rtvs[i]) rtv_count = i + 1;
        ctx->OMSetRenderTargetsAndUnorderedAccessViews(
            rtv_count, rtvs.data(), dsv, rtv_count, uav_slots - rtv_count,
            uavs.data() + rtv_count, nullptr); // Null counts preserve append counters.
        ctx->HSSetShader(hs, hs_instances.data(), hs_count);
        ctx->DSSetShader(ds, ds_instances.data(), ds_count);
        ctx->CSSetShader(cs, cs_instances.data(), cs_count);
        for (auto*& view : rtvs) Release(view);
        for (auto*& view : uavs) Release(view);
        Release(dsv); Release(hs); Release(ds); Release(cs);
        for (auto*& instance : hs_instances) Release(instance);
        for (auto*& instance : ds_instances) Release(instance);
        for (auto*& instance : cs_instances) Release(instance);
    }
};

LRESULT CALLBACK OverlayWindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

// Must run from a hooked Present (or failed initialization on that same
// thread), while ui_mutex is held. Never destroy renderer state on the worker.
void CleanupOverlay() {
    cs2_features::Shutdown();
    if (target_window && previous_proc) {
        const auto current = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(target_window, GWLP_WNDPROC));
        if (current == OverlayWindowProc)
            SetWindowLongPtrW(target_window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(previous_proc));
        // If another component subclassed us, leave that chain intact. The
        // dormant procedure remains mapped and only forwards to previous_proc.
    }
    if (menu_context) {
        ContextScope scope(menu_context);
        if (dx11_ready) ImGui_ImplDX11_Shutdown();
        if (win32_ready) ImGui_ImplWin32_Shutdown();
        dx11_ready = win32_ready = false;
        ImGui::DestroyContext(menu_context);
        if (scope.previous == menu_context) scope.previous = nullptr;
        menu_context = nullptr;
    }
    target_view.Reset();
    context.Reset();
    device.Reset();
    selected_chain.Reset();
    resizing = false;
    // Preserve previous_proc/target_window for any subclass that still chains
    // into OverlayWindowProc. They are not dereferenced for renderer access.
}

bool CreateTargetView(IDXGISwapChain* chain) {
    ComPtr<ID3D11Texture2D> buffer;
    if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(buffer.GetAddressOf())))) return false;
    return SUCCEEDED(device->CreateRenderTargetView(buffer.Get(), nullptr, target_view.ReleaseAndGetAddressOf()));
}

// The pinned DX11 backend assumes one framebuffer pixel per ImGui unit.
// Win32 input and ESP projection use logical client units; stretch the final
// geometry into the real backbuffer so the game and overlay share a viewport.
void FitDrawDataToBackbuffer(ImDrawData* data) {
    if (!data || data->DisplaySize.x <= 0 || data->DisplaySize.y <= 0) return;
    ComPtr<ID3D11Resource> resource;
    target_view->GetResource(resource.GetAddressOf());
    ComPtr<ID3D11Texture2D> texture;
    if (FAILED(resource.As(&texture))) return;
    D3D11_TEXTURE2D_DESC desc{}; texture->GetDesc(&desc);
    if (!desc.Width || !desc.Height) return;
    const float scale_x = static_cast<float>(desc.Width) / data->DisplaySize.x;
    const float scale_y = static_cast<float>(desc.Height) / data->DisplaySize.y;
    if (scale_x != 1.f || scale_y != 1.f) {
        for (ImDrawList* list : data->CmdLists) {
            for (auto& vertex : list->VtxBuffer) {
                vertex.pos.x *= scale_x; vertex.pos.y *= scale_y;
            }
            for (auto& command : list->CmdBuffer) {
                command.ClipRect.x *= scale_x; command.ClipRect.z *= scale_x;
                command.ClipRect.y *= scale_y; command.ClipRect.w *= scale_y;
            }
        }
        data->DisplayPos.x *= scale_x; data->DisplayPos.y *= scale_y;
        data->DisplaySize = ImVec2(static_cast<float>(desc.Width),static_cast<float>(desc.Height));
    }
    data->FramebufferScale = ImVec2(1,1);
}

bool InitializeOverlay(IDXGISwapChain* chain) {
    DXGI_SWAP_CHAIN_DESC desc{};
    if (FAILED(chain->GetDesc(&desc)) || !IsWindow(desc.OutputWindow) || !IsWindowVisible(desc.OutputWindow))
        return false;
    // Keep the original subclass chain associated with its original window.
    if (target_window && desc.OutputWindow != target_window) return false;
    if (previous_proc && reinterpret_cast<WNDPROC>(GetWindowLongPtrW(desc.OutputWindow, GWLP_WNDPROC))
            != previous_proc) return false;
    DWORD owner = 0;
    GetWindowThreadProcessId(desc.OutputWindow, &owner);
    RECT client{};
    if (owner != GetCurrentProcessId() || !GetClientRect(desc.OutputWindow, &client) ||
        client.right - client.left < 64 || client.bottom - client.top < 64)
        return false;
    // A DXGI method address may be shared by D3D10/D3D12 swap chains. Accept
    // only a D3D11 device and retain the selected chain until device loss.
    if (FAILED(chain->GetDevice(IID_PPV_ARGS(device.ReleaseAndGetAddressOf())))) return false;
    device->GetImmediateContext(context.ReleaseAndGetAddressOf());
    selected_chain = chain;
    target_window = desc.OutputWindow;
    if (!CreateTargetView(chain)) { CleanupOverlay(); return false; }
    ImGuiContext* previous = ImGui::GetCurrentContext();
    IMGUI_CHECKVERSION();
    menu_context = ImGui::CreateContext();
    ImGui::SetCurrentContext(menu_context);
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    // No game/OS relative-mouse internals, ClipCursor changes, or cursor warps.
    io.MouseDrawCursor = menu_open;
    ImGui::StyleColorsDark();
    skeet::InitializeFonts();
    wchar_t config_root[32768]{};
    const DWORD config_size = GetEnvironmentVariableW(L"LOCALAPPDATA", config_root, 32768);
    if (config_size > 0 && config_size < 32768)
        skeet::SetConfigDirectory(std::filesystem::path(config_root) / L"skeet.vip" / L"configs");
    win32_ready = ImGui_ImplWin32_Init(target_window);
    dx11_ready = win32_ready && ImGui_ImplDX11_Init(device.Get(), context.Get());
    if (dx11_ready) {
        SetLastError(0);
        const auto old = SetWindowLongPtrW(target_window, GWLP_WNDPROC,
                                          reinterpret_cast<LONG_PTR>(OverlayWindowProc));
        if (old != 0) previous_proc = reinterpret_cast<WNDPROC>(old);
        else dx11_ready = false;
    }
    ImGui::SetCurrentContext(previous);
    if (!dx11_ready) {
        // A backend may have initialized successfully before subclass failure.
        ContextScope scope(menu_context);
        dx11_ready = ImGui::GetIO().BackendRendererUserData != nullptr;
        CleanupOverlay();
        return false;
    }
    return true;
}

bool IsKeyboardMessage(UINT message) {
    return message == WM_KEYDOWN || message == WM_KEYUP || message == WM_SYSKEYDOWN ||
           message == WM_SYSKEYUP || message == WM_CHAR || message == WM_SYSCHAR || message == WM_UNICHAR;
}
bool IsMouseMessage(UINT message) {
    return message >= WM_MOUSEFIRST && message <= WM_MOUSELAST;
}

LRESULT CALLBACK OverlayWindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    WNDPROC forward = nullptr;
    {
        std::lock_guard<std::recursive_mutex> guard(ui_mutex);
        forward = previous_proc;
        if (menu_context && window == target_window && !stop_requested.load(std::memory_order_acquire)) {
            ContextScope scope(menu_context);
            ImGuiIO& io = ImGui::GetIO();
            if (message == WM_KEYDOWN || message == WM_KEYUP)
                cs2_features::OnWindowKeyboard(static_cast<unsigned>(wparam),
                    message == WM_KEYDOWN, static_cast<std::uintptr_t>(GetMessageExtraInfo()));
            if (message == WM_INPUT) {
                RAWINPUT raw{}; UINT size = sizeof(raw);
                if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lparam), RID_INPUT, &raw,
                        &size, sizeof(RAWINPUTHEADER)) != UINT(-1) &&
                    raw.header.dwType == RIM_TYPEKEYBOARD && raw.header.hDevice)
                    cs2_features::OnRawKeyboard(raw.data.keyboard.VKey,
                        (raw.data.keyboard.Flags & RI_KEY_BREAK) == 0);
            }
            if (message == WM_KEYDOWN && wparam == VK_INSERT && (lparam & (1LL << 30)) == 0 &&
                !skeet::IsBindingKey()) {
                menu_open = !menu_open;
                io.MouseDrawCursor = menu_open;
                // Prevent stale held buttons/keys when the menu closes.
                io.AddFocusEvent(menu_open);
                swallow_insert_release = true;
                return 0;
            }
            if (message == WM_KEYUP && wparam == VK_INSERT && swallow_insert_release) {
                swallow_insert_release = false;
                return 0;
            }
            const LRESULT handled = ImGui_ImplWin32_WndProcHandler(window, message, wparam, lparam);
            if (menu_open) {
                if (message == WM_INPUT) {
                    // DefWindowProc must release foreground raw-input storage.
                    // This only consumes Win32 input, never engine input state.
                    return DefWindowProcW(window, message, wparam, lparam);
                }
                if (IsKeyboardMessage(message) || IsMouseMessage(message)) return 0;
                if (message == WM_SETCURSOR && handled) return handled;
            }
        }
    }
    return forward ? CallWindowProcW(forward, window, message, wparam, lparam)
                   : DefWindowProcW(window, message, wparam, lparam);
}

HRESULT STDMETHODCALLTYPE PresentHook(IDXGISwapChain* chain, UINT sync_interval, UINT flags) {
    if (inside_present || (flags & DXGI_PRESENT_TEST))
        return original_present(chain, sync_interval, flags);
    struct ReentryGuard {
        ReentryGuard() { inside_present = true; }
        ~ReentryGuard() { inside_present = false; }
    } reentry;
    {
        std::lock_guard<std::recursive_mutex> guard(ui_mutex);
        try {
            if (stop_requested.load(std::memory_order_acquire)) {
                if (selected_chain.Get() == chain) CleanupOverlay();
            } else {
                if (!selected_chain) InitializeOverlay(chain);
                if (menu_context && selected_chain.Get() == chain && !resizing) {
                    ContextScope scope(menu_context);
                    if (!target_view) CreateTargetView(chain);
                    if (target_view) {
                        ImGui::GetIO().MouseDrawCursor = menu_open;
                        ImGui_ImplDX11_NewFrame();
                        ImGui_ImplWin32_NewFrame();
                        ImGui::NewFrame();
                        cs2_features::Tick(menu_open, GetForegroundWindow() == target_window);
                        cs2_overlay::Render();
                        if (menu_open) {
                            skeet::Render(&menu_open);
                            ImGui::SetNextWindowPos(ImVec2(12,12), ImGuiCond_Always);
                            ImGui::SetNextWindowBgAlpha(.85f);
                            constexpr auto diagnostic_flags = ImGuiWindowFlags_NoDecoration |
                                ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs |
                                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing;
                            if (ImGui::Begin("##skeet_vip_status", nullptr, diagnostic_flags)) {
                                ImGui::TextColored(ImVec4(.61f,.75f,.22f,1), "skeet.vip 0.2");
                                ImGui::TextUnformatted(cs2_overlay::StatusText());
                                ImGui::TextUnformatted(cs2_features::StatusText());
                                ImGui::TextDisabled("Insert: menu | Visuals: ESP");
                            }
                            ImGui::End();
                        }
                        ImGui::Render();
                        FitDrawDataToBackbuffer(ImGui::GetDrawData());
                        AdditionalPipelineState state(context.Get());
                        ID3D11RenderTargetView* view = target_view.Get();
                        context->OMSetRenderTargets(1, &view, nullptr);
                        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
                        if (!stop_requested.load(std::memory_order_acquire))
                            status.store(Status::rendering, std::memory_order_release);
                    }
                }
            }
        } catch (...) {
            CleanupOverlay();
            stop_requested.store(true, std::memory_order_release);
            status.store(Status::failed, std::memory_order_release);
            OutputDebugStringA("skeet-menu: UI initialization/rendering failed; shutdown requested.\n");
        }
    }
    const HRESULT result = original_present(chain, sync_interval, flags);
    if (result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET) {
        std::lock_guard<std::recursive_mutex> guard(ui_mutex);
        if (selected_chain.Get() == chain) {
            CleanupOverlay();
            if (!stop_requested.load(std::memory_order_acquire))
                status.store(Status::hooks_installed, std::memory_order_release);
        }
    }
    return result;
}

HRESULT STDMETHODCALLTYPE ResizeHook(IDXGISwapChain* chain, UINT count, UINT width, UINT height,
                                     DXGI_FORMAT format, UINT flags) {
    {
        std::lock_guard<std::recursive_mutex> guard(ui_mutex);
        if (selected_chain.Get() == chain) {
            resizing = true;
            target_view.Reset();
        }
    }
    const HRESULT result = original_resize(chain, count, width, height, format, flags);
    {
        std::lock_guard<std::recursive_mutex> guard(ui_mutex);
        if (selected_chain.Get() == chain) resizing = false;
    }
    return result;
}

bool DiscoverMethods(HINSTANCE module) {
    constexpr wchar_t class_name[] = L"SkeetMenuD3D11Bootstrap";
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = module;
    wc.lpszClassName = class_name;
    if (!RegisterClassExW(&wc)) return false;
    HWND dummy = CreateWindowExW(0, class_name, L"", WS_OVERLAPPED, 0, 0, 2, 2,
                                 nullptr, nullptr, module, nullptr);
    if (!dummy) { UnregisterClassW(class_name, module); return false; }
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 1;
    desc.BufferDesc.Width = desc.BufferDesc.Height = 2;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = dummy;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    ComPtr<IDXGISwapChain> chain;
    ComPtr<ID3D11Device> dummy_device;
    ComPtr<ID3D11DeviceContext> dummy_context;
    HRESULT result = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE,
        nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &desc, chain.GetAddressOf(),
        dummy_device.GetAddressOf(), nullptr, dummy_context.GetAddressOf());
    if (FAILED(result))
        result = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP,
            nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &desc, chain.ReleaseAndGetAddressOf(),
            dummy_device.ReleaseAndGetAddressOf(), nullptr, dummy_context.ReleaseAndGetAddressOf());
    if (SUCCEEDED(result)) {
        auto** methods = *reinterpret_cast<void***>(chain.Get());
        present_target = methods[8];
        resize_target = methods[13];
    }
    dummy_context.Reset(); dummy_device.Reset(); chain.Reset();
    DestroyWindow(dummy);
    UnregisterClassW(class_name, module);
    return SUCCEEDED(result);
}

bool InstallHooks(HINSTANCE module) {
    if (!DiscoverMethods(module)) return false;
    const auto init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) return false;
    if (MH_CreateHook(present_target, reinterpret_cast<void*>(PresentHook),
                      reinterpret_cast<void**>(&original_present)) != MH_OK)
        return false;
    if (MH_CreateHook(resize_target, reinterpret_cast<void*>(ResizeHook),
                      reinterpret_cast<void**>(&original_resize)) != MH_OK) {
        MH_RemoveHook(present_target); // Not enabled; no callback can exist yet.
        return false;
    }
    if (MH_EnableHook(resize_target) != MH_OK) {
        MH_RemoveHook(present_target); MH_RemoveHook(resize_target);
        return false;
    }
    if (MH_EnableHook(present_target) != MH_OK) {
        MH_DisableHook(resize_target);
        // Retain the resize trampoline; a callback may already be running.
        return false;
    }
    return true;
}
} // namespace

void RequestShutdown() noexcept {
    stop_requested.store(true, std::memory_order_release);
}
Status GetStatus() noexcept { return status.load(std::memory_order_acquire); }

void Run(void* module) noexcept {
    try {
        if (!InstallHooks(static_cast<HINSTANCE>(module))) {
            status.store(Status::failed, std::memory_order_release);
            OutputDebugStringA("skeet-menu: D3D11 hook initialization failed.\n");
            return;
        }
        status.store(Status::hooks_installed, std::memory_order_release);
        while (!stop_requested.load(std::memory_order_acquire)) Sleep(50);
        const bool failed = status.load(std::memory_order_acquire) == Status::failed;
        status.store(Status::shutdown_requested, std::memory_order_release);
        for (;;) {
            {
                std::lock_guard<std::recursive_mutex> guard(ui_mutex);
                if (!menu_context) break;
            }
            // No forced teardown if the game is minimized/stopped presenting.
            // Cleanup resumes on its next target Present; the DLL stays mapped.
            Sleep(50);
        }
        const auto present = MH_DisableHook(present_target);
        const auto resize = MH_DisableHook(resize_target);
        const bool disabled = (present == MH_OK || present == MH_ERROR_DISABLED) &&
                              (resize == MH_OK || resize == MH_ERROR_DISABLED);
        // Never free trampolines or call MH_Uninitialize while a callback can
        // still be returning through them. Keep this DLL mapped until exit.
        status.store(disabled && !failed ? Status::inactive : Status::failed, std::memory_order_release);
    } catch (...) {
        status.store(Status::failed, std::memory_order_release);
        stop_requested.store(true, std::memory_order_release);
        OutputDebugStringA("skeet-menu: host worker failed; module remains mapped.\n");
    }
}
} // namespace dx11_host
