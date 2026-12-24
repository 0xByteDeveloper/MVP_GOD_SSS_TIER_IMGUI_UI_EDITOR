R"MAINDX12(// main.cpp — IMGUI_GOD_SSSTIER üretimi (DirectX 12)
// imgui example_win32_directx12'den GOD uyarlaması: IMOD form runtime + tema.
#include "Global.h"
#include "__STARTFORM__.h"
#include "imgui/backends/imgui_impl_win32.h"
#include "imgui/backends/imgui_impl_dx12.h"
#include <d3d12.h>
#include <dxgi1_4.h>
#include <tchar.h>
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

#ifdef _DEBUG
#define DX12_ENABLE_DEBUG_LAYER
#endif
#ifdef DX12_ENABLE_DEBUG_LAYER
#include <dxgidebug.h>
#pragma comment(lib, "dxguid.lib")
#endif

static const int APP_NUM_FRAMES_IN_FLIGHT = 2;
static const int APP_NUM_BACK_BUFFERS = 2;
static const int APP_SRV_HEAP_SIZE = 64;

struct FrameContext { ID3D12CommandAllocator* CommandAllocator; UINT64 FenceValue; };


static FrameContext                 g_frameContext[APP_NUM_FRAMES_IN_FLIGHT] = {};
static UINT                         g_frameIndex = 0;
static ID3D12Device*                g_pd3dDevice = nullptr;
static ID3D12DescriptorHeap*        g_pd3dRtvDescHeap = nullptr;
static ID3D12DescriptorHeap*        g_pd3dSrvDescHeap = nullptr;
static ID3D12CommandQueue*          g_pd3dCommandQueue = nullptr;
static ID3D12GraphicsCommandList*   g_pd3dCommandList = nullptr;
static ID3D12Fence*                 g_fence = nullptr;
static HANDLE                       g_fenceEvent = nullptr;
static UINT64                       g_fenceLastSignaledValue = 0;
static IDXGISwapChain3*             g_pSwapChain = nullptr;
static bool                         g_SwapChainOccluded = false;
static HANDLE                       g_hSwapChainWaitableObject = nullptr;
static ID3D12Resource*              g_mainRenderTargetResource[APP_NUM_BACK_BUFFERS] = {};
static D3D12_CPU_DESCRIPTOR_HANDLE  g_mainRenderTargetDescriptor[APP_NUM_BACK_BUFFERS] = {};

bool CreateDeviceD3D(HWND hWnd);
void CleanupDeviceD3D();
void CreateRenderTarget();
void CleanupRenderTarget();
void WaitForLastSubmittedFrame();
FrameContext* WaitForNextFrameResources();
extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

bool CreateDeviceD3D(HWND hWnd) {
    // Setup swap chain
    DXGI_SWAP_CHAIN_DESC1 sd = {};
    sd.BufferCount = APP_NUM_BACK_BUFFERS;
    sd.Width = 0; sd.Height = 0;
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.SampleDesc.Count = 1; sd.SampleDesc.Quality = 0;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
    sd.Scaling = DXGI_SCALING_NONE;
    sd.Stereo = FALSE;

    // [DEBUG] Enable debug interface (get the SDK one from the SDK)
#ifdef DX12_ENABLE_DEBUG_LAYER
    ID3D12Debug* pdx12Debug = nullptr;
    if (D3D12GetDebugInterface(IID_PPV_ARGS(&pdx12Debug)) == S_OK) {
        pdx12Debug->EnableDebugLayer();
        pdx12Debug->Release();
    }
#endif

    // Create device
    D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;
    if (D3D12CreateDevice(nullptr, featureLevel, IID_PPV_ARGS(&g_pd3dDevice)) != S_OK)
        return false;

    {
        D3D12_COMMAND_QUEUE_DESC desc = {};
        desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        desc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        desc.NodeMask = 1;
        if (g_pd3dDevice->CreateCommandQueue(&desc, IID_PPV_ARGS(&g_pd3dCommandQueue)) != S_OK)
            return false;
    }

    {
        D3D12_DESCRIPTOR_HEAP_DESC desc = {};
        desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
        desc.NumDescriptors = APP_NUM_BACK_BUFFERS;
        desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        desc.NodeMask = 1;
        if (g_pd3dDevice->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&g_pd3dRtvDescHeap)) != S_OK)
            return false;
        SIZE_T rtvDescriptorSize = g_pd3dDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = g_pd3dRtvDescHeap->GetCPUDescriptorHandleForHeapStart();
        for (UINT i = 0; i < APP_NUM_BACK_BUFFERS; i++) {
            g_mainRenderTargetDescriptor[i] = rtvHandle;
            rtvHandle.ptr += rtvDescriptorSize;
        }
    }

    {
        D3D12_DESCRIPTOR_HEAP_DESC desc = {};
        desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        desc.NumDescriptors = APP_SRV_HEAP_SIZE;
        desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if (g_pd3dDevice->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&g_pd3dSrvDescHeap)) != S_OK)
            return false;
    }

    {
        for (UINT i = 0; i < APP_NUM_FRAMES_IN_FLIGHT; i++)
            if (g_pd3dDevice->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_frameContext[i].CommandAllocator)) != S_OK)
                return false;
    }

    if (g_pd3dDevice->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_frameContext[0].CommandAllocator, nullptr, IID_PPV_ARGS(&g_pd3dCommandList)) != S_OK ||
        g_pd3dCommandList->Close() != S_OK)
        return false;

    if (g_pd3dDevice->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence)) != S_OK)
        return false;
    g_fenceEvent = ::CreateEvent(nullptr, FALSE, FALSE, nullptr);
    if (g_fenceEvent == nullptr)
        return false;

    {
        IDXGIFactory4* pFactory = nullptr;
        if (CreateDXGIFactory1(IID_PPV_ARGS(&pFactory)) != S_OK)
            return false;
        if (pFactory->CreateSwapChainForHwnd(g_pd3dCommandQueue, hWnd, &sd, nullptr, nullptr, (IDXGISwapChain1**)&g_pSwapChain) != S_OK)
            return false;
        pFactory->Release();
    }

    g_hSwapChainWaitableObject = g_pSwapChain->GetFrameLatencyWaitableObject();
    g_pSwapChain->SetMaximumFrameLatency(APP_NUM_BACK_BUFFERS);
    CreateRenderTarget();
    return true;
}

void CleanupDeviceD3D() {
    WaitForLastSubmittedFrame();
    ::CloseHandle(g_fenceEvent);
    g_fence->Release();
    g_pd3dCommandQueue->Release();
    g_pd3dCommandList->Release();
    g_pd3dSrvDescHeap->Release();
    g_pd3dRtvDescHeap->Release();
    for (UINT i = 0; i < APP_NUM_FRAMES_IN_FLIGHT; i++) {
        if (g_frameContext[i].CommandAllocator) g_frameContext[i].CommandAllocator->Release();
        g_frameContext[i].CommandAllocator = nullptr;
    }
    g_pd3dDevice->Release();
    if (g_hSwapChainWaitableObject != nullptr) ::CloseHandle(g_hSwapChainWaitableObject);
    g_pSwapChain->Release();
}

void CreateRenderTarget() {
    for (UINT i = 0; i < APP_NUM_BACK_BUFFERS; i++) {
        D3D12_CPU_DESCRIPTOR_HANDLE rtvHandle = g_mainRenderTargetDescriptor[i];
        g_pSwapChain->GetBuffer(i, IID_PPV_ARGS(&g_mainRenderTargetResource[i]));
        g_pd3dDevice->CreateRenderTargetView(g_mainRenderTargetResource[i], nullptr, rtvHandle);
    }
}

void CleanupRenderTarget() {
    WaitForLastSubmittedFrame();
    for (UINT i = 0; i < APP_NUM_BACK_BUFFERS; i++)
        if (g_mainRenderTargetResource[i]) { g_mainRenderTargetResource[i]->Release(); g_mainRenderTargetResource[i] = nullptr; }
}

void WaitForLastSubmittedFrame() {
    FrameContext* frameCtx = &g_frameContext[g_frameIndex % APP_NUM_FRAMES_IN_FLIGHT];
    UINT64 fenceValue = frameCtx->FenceValue;
    if (fenceValue == 0)
        return;
    frameCtx->FenceValue = 0;
    g_fence->SetEventOnCompletion(fenceValue, g_fenceEvent);
    ::WaitForSingleObject(g_fenceEvent, INFINITE);
}

FrameContext* WaitForNextFrameResources() {
    FrameContext* frameCtx = &g_frameContext[g_frameIndex % APP_NUM_FRAMES_IN_FLIGHT];
    UINT64 fenceValue = frameCtx->FenceValue;
    if (fenceValue != 0) {
        g_fence->SetEventOnCompletion(fenceValue, g_fenceEvent);
        ::WaitForSingleObject(g_fenceEvent, INFINITE);
    }
    HANDLE swapChainWaitObject = g_pSwapChain->GetFrameLatencyWaitableObject();
    if (swapChainWaitObject != nullptr)
        ::WaitForSingleObject(swapChainWaitObject, INFINITE);
    return frameCtx;
}

// v7.5 "Panel: YOK" — çerçevesiz pencere hit-testi: ImGui başlık şeridi =
// taşıma (HTCAPTION), kenarlar = boyutlandırma, sağ-üst X düğmesi = ImGui'de.
// "Panel: VAR" (konak pencere) modunda hiçbiri aktif değil (varsayılan akış).
static bool g_ownWin = __OWNWINDOW__;   // true = "Panel: YOK" (form kendi penceresi)
static int  g_titleBarH = 29;           // her karede ImGui stilinden güncellenir
static LRESULT NcHitTest(HWND hWnd, LPARAM lParam) {
    POINT pt = { (SHORT)LOWORD(lParam), (SHORT)HIWORD(lParam) };
    ScreenToClient(hWnd, &pt);
    RECT rc; GetClientRect(hWnd, &rc);
    if (pt.x < rc.left || pt.x >= rc.right || pt.y < rc.top || pt.y >= rc.bottom)
        return HTNOWHERE;
    // X (kapat) düğmesi alanı — ImGui overlay penceresi tıklamayı alsın
    if (pt.x >= rc.right - 36 && pt.x < rc.right - 4 && pt.y >= 3 && pt.y < g_titleBarH - 4)
        return HTCLIENT;
    const int E = 6, G = 20;            // kenar kalınlığı / sağ-alt köşe tutamağı
    if (pt.x >= rc.right - G && pt.y >= rc.bottom - G) return HTBOTTOMRIGHT;
    bool l = pt.x < rc.left + E, r = pt.x >= rc.right - E;
    bool t = pt.y < rc.top + E,  b = pt.y >= rc.bottom - E;
    if (l || r || t || b) {
        if (t && l) return HTTOPLEFT;
        if (t && r) return HTTOPRIGHT;
        if (b && l) return HTBOTTOMLEFT;
        if (b && r) return HTBOTTOMRIGHT;
        if (t) return HTTOP;
        if (b) return HTBOTTOM;
        return l ? HTLEFT : HTRIGHT;
    }
    if (pt.y < g_titleBarH) return HTCAPTION;   // ImGui başlık şeridi → pencereyi TAŞI
    return HTCLIENT;
}
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;
    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        return 0;
    case WM_NCHITTEST:   // v7.5 "Panel: YOK": çerçevesiz sürükle/boyutlandır
        if (g_ownWin) return NcHitTest(hWnd, lParam);
        break;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        ::PostQuitMessage(0);
        return 0;
    }
    return ::DefWindowProcW(hWnd, msg, wParam, lParam);
}

IMOD::App* IMOD::g_app = nullptr;   // Global.h extern tanımı (file scope)
static HWND g_mainHwnd = nullptr;
// v7.5 "Panel: YOK": GotoForm/ShowForm geçişinde çerçevesiz pencereyi formun
// TASARIM boyutuna uyarlar; başlık = formun Text'i (görev çubuğu)
static void HostResizeCB(int w, int h) {
    if (!g_mainHwnd || w <= 0 || h <= 0) return;
    RECT wr = { 0, 0, w, h };
    AdjustWindowRect(&wr, (DWORD)GetWindowLongPtrW(g_mainHwnd, GWL_STYLE), FALSE);
    ::SetWindowPos(g_mainHwnd, nullptr, 0, 0, wr.right - wr.left, wr.bottom - wr.top,
                 SWP_NOMOVE | SWP_NOZORDER);
}
static void HostTitleCB(const char* t) { if (g_mainHwnd && t && *t) ::SetWindowTextA(g_mainHwnd, t); }

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int) {
    WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, hInst, nullptr, nullptr, nullptr, nullptr, L"IMODApp", nullptr };
    RegisterClassExW(&wc);
    // v7.5 pencere modu:
    //   "Panel: VAR" → 'IMOD — Uygulama' KONAK penceresi (1280x800, çerçeveli —
    //                   formlar panel İÇİNDE yüzen ImGui pencereleridir)
    //   "Panel: YOK" → çerçeve YOK (WS_POPUP): açılış formunun ImGui başlık
    //                   çubuğu pencerenin kendisidir; istemci alanı = TASARIM
    //                   boyutu. Masaüstünde serbest taşınır/boyutlanır.
    const DWORD winStyle = g_ownWin ? (DWORD)(WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX)
                                    : (DWORD)WS_OVERLAPPEDWINDOW;
    RECT appRect = { 0, 0, __APPW__, __APPH__ };
    AdjustWindowRect(&appRect, winStyle, FALSE);
    HWND hwnd = CreateWindowExW(g_ownWin ? WS_EX_APPWINDOW : 0L, wc.lpszClassName, L"IMOD — Uygulama", winStyle,
        100, 100, appRect.right - appRect.left, appRect.bottom - appRect.top, nullptr, nullptr, wc.hInstance, nullptr);
    g_mainHwnd = hwnd;
    if (!CreateDeviceD3D(hwnd)) {
        CleanupDeviceD3D();
        ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }
    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    IMOD::SetupFonts();   // fonts/DejaVu*.ttf — Türkçe karakter desteği
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;   // v7.4: imgui.ini YOK → her açılışta TASARIM boyutu (WYSIWYG)
    __THEMECALL__
    ImGui_ImplWin32_Init(hwnd);
    // v7.4: ImGui 1.91.8 API — Init artık CPU/GPU descriptor handle alır
    // (eski ExampleDescriptorHeapAllocator imzası 1.91.4'te kaldırıldı)
    ImGui_ImplDX12_Init(g_pd3dDevice, APP_NUM_FRAMES_IN_FLIGHT, DXGI_FORMAT_R8G8B8A8_UNORM, g_pd3dSrvDescHeap,
        g_pd3dSrvDescHeap->GetCPUDescriptorHandleForHeapStart(), g_pd3dSrvDescHeap->GetGPUDescriptorHandleForHeapStart());

    IMOD::App app;
    IMOD::g_app = &app;
    app.OwnWindow = __OWNWINDOW__;      // v7.5 "Panel: YOK" → form KENDİ çerçevesiz penceresinde
    app.HostResize = HostResizeCB;      // geçişte pencereyi form boyutuna/başlığına uyarla
    app.HostTitle = HostTitleCB;
    __STARTFORM__ __STARTVAR__;                   // açılış formu (editörde işaretlenen)
    __STARTVAR__.Name = "__STARTFORM__";         // GotoForm/ShowForm ada göre bulur
    __STARTVAR__.DesignW = __STARTW__;            // tasarım boyutu (Panel:YOK pencere boyutu)
    __STARTVAR__.DesignH = __STARTH__;
    __STARTVAR__.Title = u8"__STARTTITLE__";      // Panel:YOK → görev çubuğu başlığı (ImGui başlığı da bu)
    app.Register(&__STARTVAR__);
    __STARTVAR__.Show();
    if (app.OwnWindow) app.SyncHost(&__STARTVAR__);

    bool done = false;
    while (!done) {
        MSG msg;
        while (::PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;

        ::Sleep(0);   // thread idling

        ImGui_ImplDX12_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        {
            if (!app.AnyVisible()) PostQuitMessage(0);
            app.Frame(io.DeltaTime);
            // v7.5 "Panel: YOK": başlık şeridi yüksekliğini önbellekle (WM_NCHITTEST
            // sürükleme bölgesi) ve çerçevesiz pencereye küçük bir KAPAT (X) düğmesi çiz.
            if (g_ownWin) {
                g_titleBarH = (int)(ImGui::GetStyle().FramePadding.y * 2.0f + ImGui::GetFontSize()) + 1;
                ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 36.0f, 3.0f), ImGuiCond_Always);
                ImGui::SetNextWindowSize(ImVec2(32.0f, (float)g_titleBarH - 7.0f), ImGuiCond_Always);
                ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));   // X düğmesi pencereyi doldursun
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 0.95f));
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.78f, 0.16f, 0.20f, 0.90f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.92f, 0.24f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.60f, 0.10f, 0.14f, 1.0f));
                ImGui::Begin("##imod_kapat", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
                if (ImGui::Button("X", ImVec2(-1.0f, -1.0f)))
                    PostMessageW(g_mainHwnd, WM_CLOSE, 0, 0);   // WM_CLOSE → temiz kapanış
                ImGui::End();
                ImGui::PopStyleColor(4);
                ImGui::PopStyleVar(1);
            }
        }
        ImGui::Render();

        g_frameIndex = g_pSwapChain->GetCurrentBackBufferIndex();
        FrameContext* frameCtx = WaitForNextFrameResources();
        frameCtx->CommandAllocator->Reset();

        D3D12_RESOURCE_BARRIER barrier = {};
        barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        barrier.Transition.pResource = g_mainRenderTargetResource[g_frameIndex];
        g_pd3dCommandList->Reset(frameCtx->CommandAllocator, nullptr);
        g_pd3dCommandList->ResourceBarrier(1, &barrier);

        const float clear_color[] = { 0.08f, 0.09f, 0.12f, 1.00f };
        g_pd3dCommandList->ClearRenderTargetView(g_mainRenderTargetDescriptor[g_frameIndex], clear_color, 0, nullptr);
        g_pd3dCommandList->OMSetRenderTargets(1, &g_mainRenderTargetDescriptor[g_frameIndex], FALSE, nullptr);
        g_pd3dCommandList->SetDescriptorHeaps(1, &g_pd3dSrvDescHeap);
        ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), g_pd3dCommandList);
        barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
        barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        g_pd3dCommandList->ResourceBarrier(1, &barrier);
        g_pd3dCommandList->Close();
        g_pd3dCommandQueue->ExecuteCommandLists(1, (ID3D12CommandList* const*)&g_pd3dCommandList);

        g_pSwapChain->Present(1, 0);

        UINT64 fenceValue = g_fenceLastSignaledValue + 1;
        g_fenceLastSignaledValue = fenceValue;
        g_pd3dCommandQueue->Signal(g_fence, fenceValue);
        frameCtx->FenceValue = fenceValue;
    }

    WaitForLastSubmittedFrame();
    ImGui_ImplDX12_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDeviceD3D();
    ::CloseHandle(g_fenceEvent);
    CleanupRenderTarget();
    ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}
)MAINDX12"