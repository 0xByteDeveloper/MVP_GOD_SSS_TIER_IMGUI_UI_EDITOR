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

// v7.6 "Panel: YOK" — HER FORM kendi çerçevesiz penceresinde (aşağıda FormHost)
static bool g_ownWin = __OWNWINDOW__;   // true = "Panel: YOK"
static FrameContext* g_frameCtx = nullptr;   // v7.6: bu karenin kaynağı (loop hazırlar)

bool CreateDeviceD3D(HWND hWnd) {
    // Setup swap chain
    DXGI_SWAP_CHAIN_DESC1 sd = {};
    sd.BufferCount = APP_NUM_BACK_BUFFERS;
    sd.Width = 0; sd.Height = 0;
    sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.Flags = g_ownWin ? 0 : DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;   // v7.6: Panel:YOK → gizli konak, beklenebilir nesne YOK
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
    if (g_hSwapChainWaitableObject != nullptr) g_pSwapChain->SetMaximumFrameLatency(APP_NUM_BACK_BUFFERS);   // v7.6: bayraksız zincirde YOK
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

// v7.6 "Panel: YOK" — HER FORM KENDİ ÇERÇEVESİZ PENCERESİNDE:
//   ShowForm("Form2") → Form2 YENİ bir masaüstü penceresi olarak açılır
//   (Form1 açık kalır — iki ayrı pencere, boyutlar KARIŞMAZ). Her form
//   penceresi: WS_POPUP (çerçeve yok) + kendi takas zinciri/cihazı + kendi
//   ImGui bağlamı. ImGui başlık çubuğu pencereyi TAŞIR (WM_NCHITTEST →
//   HTCAPTION), kenarlardan boyutlanır, ImGui'nin KÜÇÜK standart X düğmesi
//   formu TAM kapatır (CloseForm — durum sıfırlanır). Tüm formlar kapanınca
//   uygulama biter. "Panel: VAR" (varsayılan) → tek 'IMOD — Uygulama' konak
//   penceresi (klasik mod — bu hiçbir şey aktif değil).
static const wchar_t* g_wcName = L"IMODApp";
static HINSTANCE g_hInst = nullptr;

struct FormHost {
    IMOD::FormBase* form = nullptr;
    HWND hwnd = nullptr;
    DWORD style = 0;
    ImGuiContext* ctx = nullptr;
    UINT rw = 0, rh = 0;
    int titleBarH = 29;
    bool dying = false;   // v7.7: pencere kapanıyor — WndProc ImGui'e dokunmaz
    IDXGISwapChain3* swap = nullptr;              // bu pencerenin takas zinciri
    ID3D12DescriptorHeap* rtvHeap = nullptr;      // bu pencerenin RTV yığını
    ID3D12Resource* rtvRes[APP_NUM_BACK_BUFFERS] = {};
    D3D12_CPU_DESCRIPTOR_HANDLE rtvDesc[APP_NUM_BACK_BUFFERS] = {};
};
static void HostCreateRTV(FormHost* h) {
    if (!h->swap || !h->rtvHeap) return;
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = h->rtvHeap->GetCPUDescriptorHandleForHeapStart();
    SIZE_T inc = g_pd3dDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    for (UINT i = 0; i < APP_NUM_BACK_BUFFERS; i++) {
        h->rtvDesc[i] = rtv;
        rtv.ptr += inc;
        h->swap->GetBuffer(i, IID_PPV_ARGS(&h->rtvRes[i]));
        g_pd3dDevice->CreateRenderTargetView(h->rtvRes[i], nullptr, h->rtvDesc[i]);
    }
}
static void HostCleanupRTV(FormHost* h) {
    for (UINT i = 0; i < APP_NUM_BACK_BUFFERS; i++)
        if (h->rtvRes[i]) { h->rtvRes[i]->Release(); h->rtvRes[i] = nullptr; }
}

static std::vector<FormHost*> g_hosts;
static FormHost* HostByHwnd(HWND h) { for (auto* p : g_hosts) if (p->hwnd == h) return p; return nullptr; }
static FormHost* HostByForm(IMOD::FormBase* f) { for (auto* p : g_hosts) if (p->form == f) return p; return nullptr; }

static std::wstring HostUtf8ToWide(const char* s) {
    std::wstring o; if (!s) return o;
    while (*s) {
        unsigned char c = (unsigned char)*s++;
        unsigned cp = c; int extra = 0;
        if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
        else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
        else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
        for (int i = 0; i < extra && *s; i++) { cp = (cp << 6) | ((unsigned char)*s++ & 0x3F); }
        if (cp < 0x10000) o += (wchar_t)cp;
        else { cp -= 0x10000; o += (wchar_t)(0xD800 + (cp >> 10)); o += (wchar_t)(0xDC00 + (cp & 0x3FF)); }
    }
    return o;
}

// v7.6 — çerçevesiz hit-test (form penceresi başına): ImGui başlık şeridi =
// taşıma (HTCAPTION), kenarlar = boyutlandırma, sağ-üst köşe (ImGui'nin küçük
// X düğmesi) = istemci — tıklama ImGui'e gitsin.
static LRESULT NcHitTest(HWND hWnd, LPARAM lParam) {
    FormHost* h = HostByHwnd(hWnd);
    int tbh = h ? h->titleBarH : 29;
    POINT pt = { (SHORT)LOWORD(lParam), (SHORT)HIWORD(lParam) };
    ScreenToClient(hWnd, &pt);
    RECT rc; GetClientRect(hWnd, &rc);
    if (pt.x < rc.left || pt.x >= rc.right || pt.y < rc.top || pt.y >= rc.bottom)
        return HTNOWHERE;
    if (pt.x >= rc.right - 36 && pt.x < rc.right - 4 && pt.y >= 3 && pt.y < tbh - 4)
        return HTCLIENT;                    // X (kapat) düğmesi alanı → ImGui
    const int E = 6, G = 20;                // kenar kalınlığı / sağ-alt tutamağı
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
    if (pt.y < tbh) return HTCAPTION;       // ImGui başlık şeridi → pencereyi TAŞI
    return HTCLIENT;
}
// form penceresi oluştur (form ilk kez görünür olduğunda) — pencere + cihaz
// nesneleri + ImGui bağlamı (fontlar/tema bağlam başına uygulanır)
static FormHost* HostEnsure(IMOD::FormBase* f) {
    FormHost* e = HostByForm(f);
    if (e) return e;
    if (!g_pd3dDevice || !g_pd3dCommandQueue) return nullptr;
    FormHost* h = new FormHost();
    h->form = f;
    h->style = WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX;
    int w = f->DesignW > 0 ? f->DesignW : 430;
    int ht = f->DesignH > 0 ? f->DesignH : 460;
    RECT wr = { 0, 0, w, ht };
    AdjustWindowRect(&wr, h->style, FALSE);
    int ww = wr.right - wr.left, wh = wr.bottom - wr.top;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int idx = (int)g_hosts.size();
    int x = (sw - ww) / 2, y = (sh - wh) / 2;                            // ilk form: ortala
    if (idx > 0) { x = 60 + (idx % 12) * 36; y = 60 + (idx % 12) * 36; } // sonrakiler: basamaklı
    if (x < 0) x = 0; if (y < 0) y = 0;
    const char* t8 = (f->Title && *f->Title) ? f->Title : f->Name;
    h->hwnd = CreateWindowExW(WS_EX_APPWINDOW, g_wcName, HostUtf8ToWide(t8).c_str(), h->style,
                              x, y, ww, wh, nullptr, nullptr, g_hInst, nullptr);
    if (!h->hwnd) { delete h; return nullptr; }
    // takas zinciri: paylaşılan komut kuyruğu üzerinde (beklenebilir nesne YOK)
    IDXGIFactory4* fac = nullptr;
    bool ok = SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&fac)));
    if (ok) {
        DXGI_SWAP_CHAIN_DESC1 sd1 = {};
        sd1.BufferCount = APP_NUM_BACK_BUFFERS;
        sd1.Width = 0; sd1.Height = 0;
        sd1.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd1.Flags = 0;
        sd1.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd1.SampleDesc.Count = 1; sd1.SampleDesc.Quality = 0;
        sd1.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        sd1.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
        sd1.Scaling = DXGI_SCALING_NONE;
        sd1.Stereo = FALSE;
        ok = SUCCEEDED(fac->CreateSwapChainForHwnd(g_pd3dCommandQueue, h->hwnd, &sd1, nullptr, nullptr, (IDXGISwapChain1**)&h->swap));
        fac->Release();
    }
    if (!ok || !h->swap) { DestroyWindow(h->hwnd); delete h; return nullptr; }
    // bu pencerenin RTV yığını
    D3D12_DESCRIPTOR_HEAP_DESC hd = {};
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
    hd.NumDescriptors = APP_NUM_BACK_BUFFERS;
    hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
    hd.NodeMask = 1;
    if (g_pd3dDevice->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&h->rtvHeap)) != S_OK) {
        if (h->swap) { h->swap->Release(); h->swap = nullptr; }
        DestroyWindow(h->hwnd); delete h; return nullptr;
    }
    HostCreateRTV(h);
    h->ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(h->ctx);
    IMOD::SetupFonts();                     // fonts/DejaVu*.ttf — bağlam başına
    ImGuiIO& hio = ImGui::GetIO(); (void)hio;
    hio.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    hio.IniFilename = nullptr;              // imgui.ini YOK → TASARIM boyutu
    __THEMECALL__
    // SRV yuvası: her form kendi dilimini kullanır (0 = konak; yığın 64 yuva)
    UINT inc = g_pd3dDevice->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    int slot = 1 + (int)g_hosts.size();
    D3D12_CPU_DESCRIPTOR_HANDLE cpu = g_pd3dSrvDescHeap->GetCPUDescriptorHandleForHeapStart();
    D3D12_GPU_DESCRIPTOR_HANDLE gpu = g_pd3dSrvDescHeap->GetGPUDescriptorHandleForHeapStart();
    cpu.ptr += (SIZE_T)inc * slot;
    gpu.ptr += (UINT64)inc * slot;
    ImGui_ImplWin32_Init(h->hwnd);
    ImGui_ImplDX12_Init(g_pd3dDevice, APP_NUM_FRAMES_IN_FLIGHT, DXGI_FORMAT_R8G8B8A8_UNORM, g_pd3dSrvDescHeap, cpu, gpu);
    g_hosts.push_back(h);
    ShowWindow(h->hwnd, SW_SHOW);
    UpdateWindow(h->hwnd);
    return h;
}LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    // v7.6: her form penceresi KENDİ ImGui bağlamına konuşur — işlemden SONRA
    // önceki bağlam geri yüklenir (mesaj pompası herhangi bir bağlamdayken
    // senkron mesaj gelebilir; bağlam sızmasın diye kaydet/geri-yükle)
    FormHost* hh = HostByHwnd(hWnd);
    // v7.7 KAPATMA ÇÖKÜŞÜ DÜZELTMESİ: pencere kapanırken (dying) ImGui
    // işleyicisine ASLA girme — bağlam yok edildikten sonra gelen mesajlar
    // SERBEST belleği okur (imgui_impl_win32.cpp:641 okuma ihlali bd=0x..F7).
    ImGuiContext* _prevCtx = nullptr;
    bool _skip = (hh && hh->dying);
    if (!_skip && hh && hh->ctx) { _prevCtx = ImGui::GetCurrentContext(); ImGui::SetCurrentContext(hh->ctx); }
    bool _handled = !_skip && ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam) != 0;
    if (_prevCtx) ImGui::SetCurrentContext(_prevCtx);
    if (_handled) return true;
    switch (msg) {
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED) return 0;
        if (hh) { hh->rw = LOWORD(lParam); hh->rh = HIWORD(lParam); }
        return 0;
    case WM_GETMINMAXINFO:                  // v7.6: form penceresi aşırı küçülmesin
        if (hh) { MINMAXINFO* mmi = (MINMAXINFO*)lParam; mmi->ptMinTrackSize.x = 140; mmi->ptMinTrackSize.y = 100; return 0; }
        break;
    case WM_CLOSE:                          // v7.6: formu kapatmak = O formu TAM kapatmak
        if (hh && hh->form) { hh->form->Close(); return 0; }
        break;                              // konak pencere → varsayılan akış
    case WM_NCHITTEST:                      // v7.6 "Panel: YOK": çerçevesiz sürükle/boyutlandır
        if (g_ownWin && hh) return NcHitTest(hWnd, lParam);
        break;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        if (!g_ownWin || !hh) ::PostQuitMessage(0);   // konak yok edildi → çıkış
        return 0;
    }
    return ::DefWindowProcW(hWnd, msg, wParam, lParam);
}

IMOD::App* IMOD::g_app = nullptr;   // Global.h extern tanımı (file scope)
static HWND g_mainHwnd = nullptr;
static ImGuiContext* g_mainCtx = nullptr;   // konak pencerenin ImGui bağlamı (Panel:YOK'ta gizli)

// v7.6 "Panel: YOK": App::Frame bu işlevi çağırır — form KENDİ penceresinde
// çizilir (pencere yoksa açılır). OnLoad/Timer'lar da DOĞRU ImGui bağlamı
// aktifken burada çalışır.
static void HostFrameCB(IMOD::FormBase* f, float dt) {
    FormHost* h = HostEnsure(f);
    if (!h) return;
    if (h->rw != 0 || h->rh != 0) {         // pencere boyutlandı → arabellekler
        WaitForLastSubmittedFrame();
        HostCleanupRTV(h);
        DXGI_SWAP_CHAIN_DESC1 sd1 = {};
        h->swap->GetDesc1(&sd1);
        h->swap->ResizeBuffers(0, h->rw, h->rh, sd1.Format, 0);
        h->rw = h->rh = 0;
        HostCreateRTV(h);
    }
    ImGui::SetCurrentContext(h->ctx);
    ImGui_ImplDX12_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (!f->Loaded) { f->OnLoad(); f->Loaded = true; }
    f->TickTimers(dt);
    f->Render();
    h->titleBarH = (int)(ImGui::GetStyle().FramePadding.y * 2.0f + ImGui::GetFontSize()) + 1;
    ImGui::Render();
    // bu pencereye çiz — paylaşılan komut kuyruğu/listesi, kare kaynağı loop'ta hazırlandı
    FrameContext* frameCtx = g_frameCtx;
    if (!frameCtx) return;
    UINT bb = h->swap->GetCurrentBackBufferIndex();
    D3D12_RESOURCE_BARRIER barrier = {};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    barrier.Transition.pResource = h->rtvRes[bb];
    g_pd3dCommandList->Reset(frameCtx->CommandAllocator, nullptr);
    g_pd3dCommandList->ResourceBarrier(1, &barrier);
    const float clear_color[] = { 0.08f, 0.09f, 0.12f, 1.00f };
    g_pd3dCommandList->ClearRenderTargetView(h->rtvDesc[bb], clear_color, 0, nullptr);
    g_pd3dCommandList->OMSetRenderTargets(1, &h->rtvDesc[bb], FALSE, nullptr);
    g_pd3dCommandList->SetDescriptorHeaps(1, &g_pd3dSrvDescHeap);
    ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), g_pd3dCommandList);
    barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
    barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
    g_pd3dCommandList->ResourceBarrier(1, &barrier);
    g_pd3dCommandList->Close();
    g_pd3dCommandQueue->ExecuteCommandLists(1, (ID3D12CommandList* const*)&g_pd3dCommandList);
    h->swap->Present(1, 0);
    UINT64 fenceValue = g_fenceLastSignaledValue + 1;
    g_fenceLastSignaledValue = fenceValue;
    g_pd3dCommandQueue->Signal(g_fence, fenceValue);
    frameCtx->FenceValue = fenceValue;
}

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
    if (!g_ownWin) { ::ShowWindow(hwnd, SW_SHOWDEFAULT); ::UpdateWindow(hwnd); }   // v7.6: Panel:YOK → konak GİZLİ kalır

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    g_mainCtx = ImGui::GetCurrentContext();   // v7.6: konak bağlamı (formlarınki ayrı)

    g_mainCtx = ImGui::GetCurrentContext();   // v7.6: konak bağlamı (formlarınki ayrı)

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
    app.HostFrame = g_ownWin ? HostFrameCB : nullptr;   // v7.6: her form KENDİ penceresinde çizilir
    __STARTFORM__ __STARTVAR__;                   // açılış formu (editörde işaretlenen)
    __STARTVAR__.Name = "__STARTFORM__";         // GotoForm/ShowForm ada göre bulur
    __STARTVAR__.DesignW = __STARTW__;            // tasarım boyutu (Panel:YOK pencere boyutu)
    __STARTVAR__.DesignH = __STARTH__;
    __STARTVAR__.Title = u8"__STARTTITLE__";      // Panel:YOK → görev çubuğu başlığı (ImGui başlığı da bu)
    app.Register(&__STARTVAR__);
    __STARTVAR__.Show();

    bool done = false;
    while (!done) {
        MSG msg;
        while (::PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            ::TranslateMessage(&msg);
            ::DispatchMessage(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;
        if (g_ownWin) ImGui::SetCurrentContext(g_mainCtx);   // v7.6: bağlam sızmasını önle

        ::Sleep(0);   // thread idling

        ImGui_ImplDX12_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        {
            if (!app.AnyVisible()) PostQuitMessage(0);
            // v7.6: kare kaynağını BİR KEZ hazırla — formlar + konak aynı kareyi paylaşır
            g_frameCtx = WaitForNextFrameResources();
            g_frameCtx->CommandAllocator->Reset();
            app.Frame(io.DeltaTime);
            // v7.6 "Panel: YOK": gizlenen formların pencereleri de gizlensin
            if (g_ownWin) {
                for (auto* hh : g_hosts)
                    if (!hh->form->Visible && IsWindowVisible(hh->hwnd)) ::ShowWindow(hh->hwnd, SW_HIDE);
                ImGui::SetCurrentContext(g_mainCtx);
            }
        }
        ImGui::Render();

        g_frameIndex = g_pSwapChain->GetCurrentBackBufferIndex();
        FrameContext* frameCtx = g_frameCtx;   // v7.6: yukarıda hazırlandı (formlarla paylaşımlı)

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
    // v7.7 KAPATMA ÇÖKÜŞÜ DÜZELTMESİ: pencereyi ÖNCE yok et, ImGui bağlamını
    // SONRA kapat (v7.6 ters sıra → imgui_impl_win32.cpp:641 okuma ihlali).
    if (g_ownWin) {
        for (auto* hh : g_hosts) hh->dying = true;          // WndProc: ImGui'e dokunma
        for (auto* hh : g_hosts) {
            if (hh->hwnd) { ::DestroyWindow(hh->hwnd); hh->hwnd = nullptr; } // 1) PENCERE
            HostCleanupRTV(hh);
            if (hh->rtvHeap) { hh->rtvHeap->Release(); hh->rtvHeap = nullptr; }
            if (hh->swap) { hh->swap->Release(); hh->swap = nullptr; }
            ImGui::SetCurrentContext(hh->ctx);                                // 2) IMGUI BAĞLAMI
            ImGui_ImplDX12_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext(hh->ctx);
            delete hh;
        }
        g_hosts.clear();
        ImGui::SetCurrentContext(g_mainCtx);
    }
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