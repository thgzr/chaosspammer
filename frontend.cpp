#include <windows.h>
#include <tchar.h>
#include <d3d11.h>
#include <dxgi.h>

#include <string>
#include <vector>
#include <chrono>
#include <mutex>
#include <atomic>
#include <thread>

#include "shared_state.h"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

// UI -> later backend will read this
std::mutex g_cfgMutex;
std::string g_lookFor = "";
static std::thread g_backendThread;

void BackendMain();


// Minimal UI-facing state (backend can update these later)
struct ScannerUiState
{
    bool isRunning = false;               // automation loop running
    bool isBoundToWindow = false;         // game window detected/bound
    bool hasRoi = false;                  // ROI set
    bool hasResourcePoint = false;        // chaos orb point set
    bool hasItemPoint = false;            // item point set

    std::string boundWindowTitle = "—";
    std::string statusLine = "Idle. Press F10 to start after setting points.";
    std::string lastMatchLine = "—";

    // OCR output “feed”
    std::string ocrLastText = "—";
};

struct UiLocalState {
    char lookBuf[128] = {};   // input buffer
    bool autoScroll = true;   // OCR log autoscroll
    std::string prevOcrSafe;  // change detection
};

struct FrontendApp {
    HWND hwnd = nullptr;

    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* ctx = nullptr;
    IDXGISwapChain* swapChain = nullptr;
    ID3D11RenderTargetView* rtv = nullptr;

    bool running = true;
    ScannerUiState ui;
    UiLocalState uiLocal;
};

static void RenderHeader(const ScannerUiState& st);
static void RenderTargetInput(UiLocalState& uiLocal);
static void RenderLeftPanel(const ScannerUiState& st);
static void RenderRightPanel(const ScannerUiState& st, UiLocalState& uiLocal);
static void RenderOcrLog(const ScannerUiState& st, UiLocalState& uiLocal);

static void StartBackendThread()
{
    g_quit.store(false, std::memory_order_relaxed);
    g_backendThread = std::thread(BackendMain);
}


static void StopBackendThread()
{
    g_quit.store(true, std::memory_order_relaxed);
    if (g_backendThread.joinable())
        g_backendThread.join();
}

// Small UI helpers
static void DrawSeparatorText(const char* text)
{
    ImGui::Spacing();
    ImGui::SeparatorText(text);
}

static void DrawBulletKeyValue(const char* key, const char* value)
{
    ImGui::BulletText("%s: %s", key, value);
}

static std::string ToAsciiPrintableOrEmpty(const std::string& s)
{
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s)
    {
        // keep only normal printable ASCII, drop everything else
        if (c >= 32 && c <= 126)
            out.push_back((char)c);
    }

    // If it becomes empty, return empty (caller will show "None")
    return out;
}

static void PullFromBackend(ScannerUiState& st)
{
    std::lock_guard<std::mutex> lock(g_stateMutex);

    st.isBoundToWindow = g_state.isBoundToWindow;
    st.hasResourcePoint = g_state.hasResourcePoint;
    st.hasItemPoint = g_state.hasItemPoint;
    st.hasRoi = g_state.hasRoi;
    st.isRunning = g_state.isRunning;

    st.boundWindowTitle = g_state.boundWindowTitle;
    st.statusLine = g_state.statusLine;
    st.ocrLastText = g_state.ocrLastText;
    st.lastMatchLine = g_state.lastMatchLine;
}

static void RenderHeader(const ScannerUiState& st)
{
    ImGui::Text("Mode: %s", st.isRunning ? "RUNNING" : "IDLE");
    ImGui::SameLine();
    ImGui::TextDisabled(" | ");
    ImGui::SameLine();
    ImGui::Text("Window: %s", st.boundWindowTitle.c_str());

    ImGui::TextWrapped("%s", st.statusLine.c_str());
}

static void RenderTargetInput(UiLocalState& uiLocal)
{
    ImGui::Separator();
    ImGui::TextDisabled("Target");

    ImGui::SetNextItemWidth(260.0f);

    if (ImGui::InputTextWithHint(
        "##look_for",
        "Type affix to look for (e.g. SPIRIT)",
        uiLocal.lookBuf,
        IM_ARRAYSIZE(uiLocal.lookBuf)))
    {
        std::string cleaned = ToAsciiPrintableOrEmpty(std::string(uiLocal.lookBuf));
        strncpy_s(uiLocal.lookBuf, cleaned.c_str(), _TRUNCATE);

        std::lock_guard<std::mutex> lock(g_cfgMutex);
        g_lookFor = cleaned;
    }

    std::string targetCopy;
    {
        std::lock_guard<std::mutex> lock(g_cfgMutex);
        targetCopy = g_lookFor;
    }
    targetCopy = ToAsciiPrintableOrEmpty(targetCopy);

    ImGui::SameLine();
    ImGui::TextDisabled("Case-insensitive");

    ImGui::Text("Current: %s", targetCopy.empty() ? "None" : targetCopy.c_str());
}

static void RenderLeftPanel(const ScannerUiState& st)
{
    DrawSeparatorText("Quick Start");
    ImGui::BulletText("1) Bind game window");
    ImGui::BulletText("2) Set resource point");
    ImGui::BulletText("3) Set item point");
    ImGui::BulletText("4) Set scan zone");
    ImGui::BulletText("5) Press F10 to start. Press F10 again to stop.");

    DrawSeparatorText("Hotkeys");
    ImGui::BulletText("F5 - Bind game window");
    ImGui::BulletText("F6 - Set top left area of scan zone");
    ImGui::BulletText("F7 - Set bottom right area of scan zone");
    ImGui::BulletText("F9 - Set resource point");
    ImGui::BulletText("F9 - Set item point");
    ImGui::BulletText("F10 - Toggle automation loop (start/stop)");

    DrawSeparatorText("Setup Status");
    DrawBulletKeyValue("Bound to window", st.isBoundToWindow ? "Yes" : "No");
    DrawBulletKeyValue("Resource point", st.hasResourcePoint ? "Set" : "Not set");
    DrawBulletKeyValue("Item point", st.hasItemPoint ? "Set" : "Not set");
    DrawBulletKeyValue("ROI", st.hasRoi ? "Set" : "Not set");
}

static void RenderRightPanel(const ScannerUiState& st, UiLocalState& uiLocal)
{
    DrawSeparatorText("Live Status");
    ImGui::Text("Running: %s", st.isRunning ? "Yes" : "No");

    const std::string lastSafe = ToAsciiPrintableOrEmpty(st.lastMatchLine);
    ImGui::Text("Last match: %s", lastSafe.empty() ? "None" : lastSafe.c_str());

    DrawSeparatorText("OCR Log");
    RenderOcrLog(st, uiLocal);
}


static void RenderOcrLog(const ScannerUiState& st, UiLocalState& uiLocal)
{
    ImGui::BeginChild("##ocr_log_scroller", ImVec2(0, 0), true, ImGuiWindowFlags_None);
    ImGui::PushTextWrapPos(0.0f);

    std::string safe;
    safe.reserve(st.ocrLastText.size());
    for (unsigned char c : st.ocrLastText)
    {
        if (c == '\r') continue;
        if (c == '\n') { safe.push_back('\n'); continue; }
        if (c >= 32 && c <= 126) safe.push_back((char)c);
        else safe.push_back(' ');
    }

    if (safe.empty())
        ImGui::TextDisabled("None");
    else
        ImGui::TextUnformatted(safe.c_str());

    float scrollY = ImGui::GetScrollY();
    float scrollMaxY = ImGui::GetScrollMaxY();
    bool isAtBottom = (scrollMaxY <= 0.0f) || (scrollY >= scrollMaxY - 2.0f);

    bool changed = (safe != uiLocal.prevOcrSafe);
    if (changed)
    {
        if (uiLocal.autoScroll)
            ImGui::SetScrollHereY(1.0f);
        uiLocal.prevOcrSafe = safe;
    }

    uiLocal.autoScroll = isAtBottom;

    ImGui::PopTextWrapPos();
    ImGui::EndChild();
}


void RenderScannerUI(const ScannerUiState& st, UiLocalState& uiLocal)
{   
    ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(vp->WorkSize, ImGuiCond_Always);

    ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoTitleBar;

    ImGui::Begin("Scanner UI", nullptr, flags);

    RenderHeader(st);
    RenderTargetInput(uiLocal);

    ImGui::Separator();

    float full = ImGui::GetContentRegionAvail().x;

    ImGui::Columns(2, nullptr, false);

    ImGui::SetColumnWidth(0, full * 0.33f);

    RenderLeftPanel(st);
    ImGui::NextColumn();
    RenderRightPanel(st, uiLocal);
    ImGui::Columns(1);
    ImGui::End();
}


static void CreateRenderTarget(FrontendApp& app) {
    ID3D11Texture2D* pBackBuffer = nullptr;
    app.swapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    app.device->CreateRenderTargetView(pBackBuffer, nullptr, &app.rtv);
    pBackBuffer->Release();
}

static void CleanupRenderTarget(FrontendApp& app) {
    if (app.rtv) { app.rtv->Release(); app.rtv = nullptr; }
}

static bool CreateDeviceD3D(FrontendApp& app) {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 2;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = app.hwnd;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = {
        D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0
    };

    HRESULT res = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
        createDeviceFlags, featureLevelArray, 2,
        D3D11_SDK_VERSION, &sd,
        &app.swapChain, &app.device, &featureLevel, &app.ctx
    );

    if (FAILED(res)) return false;
    CreateRenderTarget(app);
    return true;
}

static void CleanupDeviceD3D(FrontendApp& app) {
    CleanupRenderTarget(app);
    if (app.swapChain) { app.swapChain->Release(); app.swapChain = nullptr; }
    if (app.ctx) { app.ctx->Release(); app.ctx = nullptr; }
    if (app.device) { app.device->Release(); app.device = nullptr; }
}

extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    FrontendApp* app = reinterpret_cast<FrontendApp*>(
        GetWindowLongPtr(hWnd, GWLP_USERDATA));

    switch (msg)
    {
    case WM_SIZE:
        if (app && app->swapChain && wParam != SIZE_MINIMIZED)
        {
            if (app->ctx)
                app->ctx->OMSetRenderTargets(0, nullptr, nullptr);

            CleanupRenderTarget(*app);

            HRESULT hr = app->swapChain->ResizeBuffers(
                0,
                (UINT)LOWORD(lParam),
                (UINT)HIWORD(lParam),
                DXGI_FORMAT_UNKNOWN,
                0
            );

            CreateRenderTarget(*app);
        }
        return 0;

    case WM_CLOSE:
        g_quit.store(true, std::memory_order_relaxed);
        DestroyWindow(hWnd);
        return 0;

    case WM_DESTROY:
        g_quit.store(true, std::memory_order_relaxed);
        PostQuitMessage(0);
        return 0;
    }

    // Only after we handled critical messages
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    return DefWindowProc(hWnd, msg, wParam, lParam);
}


static void ApplyCleanStyle()
{
    ImGuiStyle& s = ImGui::GetStyle();

    s.WindowRounding = 10.0f;
    s.FrameRounding = 8.0f;
    s.PopupRounding = 8.0f;
    s.ScrollbarRounding = 8.0f;
    s.GrabRounding = 8.0f;

    s.WindowPadding = ImVec2(14, 12);
    s.FramePadding = ImVec2(10, 6);
    s.ItemSpacing = ImVec2(10, 8);
    s.ItemInnerSpacing = ImVec2(8, 6);

    s.WindowBorderSize = 1.0f;
    s.FrameBorderSize = 1.0f;

    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.10f, 0.11f, 0.12f, 1.00f);
    c[ImGuiCol_TitleBg] = ImVec4(0.10f, 0.11f, 0.12f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.12f, 0.13f, 0.14f, 1.00f);
    c[ImGuiCol_Border] = ImVec4(0.20f, 0.22f, 0.25f, 1.00f);

    c[ImGuiCol_FrameBg] = ImVec4(0.16f, 0.17f, 0.19f, 1.00f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.20f, 0.21f, 0.24f, 1.00f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.23f, 0.24f, 0.27f, 1.00f);

    c[ImGuiCol_Button] = ImVec4(0.18f, 0.19f, 0.21f, 1.00f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.24f, 0.26f, 0.30f, 1.00f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.28f, 0.30f, 0.35f, 1.00f);

    c[ImGuiCol_Header] = ImVec4(0.18f, 0.19f, 0.21f, 1.00f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.24f, 0.26f, 0.30f, 1.00f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.28f, 0.30f, 0.35f, 1.00f);

    c[ImGuiCol_CheckMark] = ImVec4(0.40f, 0.75f, 0.40f, 1.00f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.40f, 0.75f, 0.40f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.45f, 0.85f, 0.45f, 1.00f);
}

int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int)
{   
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    FrontendApp app;

    const WNDCLASSEX wc = {
        sizeof(WNDCLASSEX), CS_CLASSDC, WndProc, 0L, 0L,
        GetModuleHandle(nullptr), nullptr, nullptr, nullptr, nullptr,
        _T("ScannerUI"), nullptr
    };
    RegisterClassEx(&wc);

    HWND hwnd = CreateWindow(
        wc.lpszClassName, _T("Scanner UI"),
        WS_OVERLAPPEDWINDOW, 100, 100, 1200, 750,
        nullptr, nullptr, wc.hInstance, nullptr
    );

    app.hwnd = hwnd;
    SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)&app);

    if (!CreateDeviceD3D(app)) {
        CleanupDeviceD3D(app);
        UnregisterClass(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    ImGui::StyleColorsDark();
    ApplyCleanStyle();

    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.Fonts->AddFontFromFileTTF("C:\\Windows\\Fonts\\segoeui.ttf", 18.0f);

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(app.device, app.ctx);

    StartBackendThread();

    bool done = false;
//    static ScannerUiState uiState;

    while (!done)
    {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT)
                app.running = false;
        }

        if (g_quit.load(std::memory_order_relaxed))
    app.running = false;

if (!app.running)
    break;

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        PullFromBackend(app.ui);
        RenderScannerUI(app.ui, app.uiLocal);

        ImGui::Render();

        const float clear_color[4] = { 0.1f, 0.1f, 0.1f, 1.0f };
        app.ctx->OMSetRenderTargets(1, &app.rtv, nullptr);
        app.ctx->ClearRenderTargetView(app.rtv, clear_color);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        app.swapChain->Present(1, 0);
    }

    StopBackendThread();

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    CleanupDeviceD3D(app);
    DestroyWindow(hwnd);
    UnregisterClass(wc.lpszClassName, wc.hInstance);

    return 0;
}


