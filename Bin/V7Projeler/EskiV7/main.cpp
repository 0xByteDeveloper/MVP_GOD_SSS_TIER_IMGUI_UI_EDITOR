//== IMGOD:MAIN-SIG backend=0 theme=0 sdk=1 vs=2019 fw=15 panel=1 scene=0 kind=exe startup=Form1 forms=Form1 sizes=430x460 title=Form1
// main.cpp — IMGUI_GOD_SSSTIER üretimi (DirectX 11)
#include "Global.h"
#include "Form1.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include <d3d11.h>
#include <dxgi.h>   // v7.6: form başına ek takas zinciri (IDXGIFactory)
#include <dxgi.h>   // v7.6: form başına ek takas zinciri (IDXGIFactory)
#include <tchar.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

static ID3D11Device* g_dev = nullptr;
static ID3D11DeviceContext* g_ctx = nullptr;
static IDXGISwapChain* g_swap = nullptr;
static ID3D11RenderTargetView* g_rtv = nullptr;
static UINT g_rw = 0, g_rh = 0;
extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

static void CreateRTV() {
    ID3D11Texture2D* back = nullptr;
    g_swap->GetBuffer(0, IID_PPV_ARGS(&back));
    if (back) { g_dev->CreateRenderTargetView(back, nullptr, &g_rtv); back->Release(); }
}
static void CleanupRTV() { if (g_rtv) { g_rtv->Release(); g_rtv = nullptr; } }
static bool CreateDevice(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC scd = {};
    scd.BufferCount = 2;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;
    scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    D3D_FEATURE_LEVEL fl;
    const D3D_FEATURE_LEVEL fls[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0 };
    HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, fls, 2,
        D3D11_SDK_VERSION, &scd, &g_swap, &g_dev, &fl, &g_ctx);
    if (hr != S_OK)
        hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, fls, 2,
            D3D11_SDK_VERSION, &scd, &g_swap, &g_dev, &fl, &g_ctx);
    if (hr != S_OK) return false;
    CreateRTV();
    return true;
}
static void CleanupDevice() {
    CleanupRTV();
    if (g_swap) { g_swap->Release(); g_swap = nullptr; }
    if (g_ctx) { g_ctx->Release(); g_ctx = nullptr; }
    if (g_dev) { g_dev->Release(); g_dev = nullptr; }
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

static bool g_ownWin = false;   // true = "Panel: YOK" (formlar kendi penceresinde)
struct FormHost {
    IMOD::FormBase* form = nullptr;
    HWND hwnd = nullptr;
    DWORD style = 0;
    IDXGISwapChain* swap = nullptr;          // bu pencerenin takas zinciri
    ID3D11RenderTargetView* rtv = nullptr;
    ImGuiContext* ctx = nullptr;             // bu formun ImGui bağlamı
    UINT rw = 0, rh = 0;                     // bekleyen yeniden boyutlandırma
    int titleBarH = 29;                      // WM_NCHITTEST sürükleme şeridi
    bool dying = false;   // v7.7: pencere kapanıyor — WndProc ImGui'e dokunmaz
};
static void HostCreateRTV(FormHost& h) {
    ID3D11Texture2D* back = nullptr;
    if (h.swap) h.swap->GetBuffer(0, IID_PPV_ARGS(&back));
    if (back) { g_dev->CreateRenderTargetView(back, nullptr, &h.rtv); back->Release(); }
}
static void HostCleanupRTV(FormHost& h) { if (h.rtv) { h.rtv->Release(); h.rtv = nullptr; } }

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
    if (!g_dev || !g_ctx) return nullptr;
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
    // takas zinciri: PAYLAŞILAN D3D cihazı üzerinde ek zincir (aynı fabrika)
    DXGI_SWAP_CHAIN_DESC scd = {};
    scd.BufferCount = 2;
    scd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.OutputWindow = h->hwnd;
    scd.SampleDesc.Count = 1;
    scd.Windowed = TRUE;
    scd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    IDXGIDevice* dxgiDev = nullptr; IDXGIAdapter* ad = nullptr; IDXGIFactory* fac = nullptr;
    bool ok = false;
    if (SUCCEEDED(g_dev->QueryInterface(IID_PPV_ARGS(&dxgiDev))) &&
        SUCCEEDED(dxgiDev->GetAdapter(&ad)) &&
        SUCCEEDED(ad->GetParent(IID_PPV_ARGS(&fac))))
        ok = SUCCEEDED(fac->CreateSwapChain(g_dev, &scd, &h->swap));
    if (dxgiDev) dxgiDev->Release();
    if (ad) ad->Release();
    if (fac) fac->Release();
    if (!ok || !h->swap) { DestroyWindow(h->hwnd); delete h; return nullptr; }
    HostCreateRTV(*h);
    h->ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(h->ctx);
    IMOD::SetupFonts();                     // fonts/DejaVu*.ttf — bağlam başına
    ImGuiIO& hio = ImGui::GetIO(); (void)hio;
    hio.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    hio.IniFilename = nullptr;              // imgui.ini YOK → TASARIM boyutu
        ImGui::StyleColorsDark();
    ImGui_ImplWin32_Init(h->hwnd);
    ImGui_ImplDX11_Init(g_dev, g_ctx);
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
        else { g_rw = LOWORD(lParam); g_rh = HIWORD(lParam); }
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
        if (!g_ownWin || !hh) PostQuitMessage(0);   // konak yok edildi → çıkış
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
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
    ImGui::SetCurrentContext(h->ctx);
    if (h->rw != 0 || h->rh != 0) {         // pencere boyutlandı → arabellekler
        ImGui_ImplDX11_InvalidateDeviceObjects();
        HostCleanupRTV(*h);
        h->swap->ResizeBuffers(0, h->rw, h->rh, DXGI_FORMAT_UNKNOWN, 0);
        h->rw = h->rh = 0;
        HostCreateRTV(*h);
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (!f->Loaded) { f->OnLoad(); f->Loaded = true; }
    f->TickTimers(dt);
    f->Render();
    h->titleBarH = (int)(ImGui::GetStyle().FramePadding.y * 2.0f + ImGui::GetFontSize()) + 1;
    ImGui::Render();
    const float clear[] = { 0.08f, 0.09f, 0.12f, 1.00f };
    g_ctx->OMSetRenderTargets(1, &h->rtv, nullptr);
    g_ctx->ClearRenderTargetView(h->rtv, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    h->swap->Present(1, 0);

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
    RECT appRect = { 0, 0, 1280, 800 };
    AdjustWindowRect(&appRect, winStyle, FALSE);
    HWND hwnd = CreateWindowExW(g_ownWin ? WS_EX_APPWINDOW : 0L, wc.lpszClassName, L"IMOD — Uygulama", winStyle,
        100, 100, appRect.right - appRect.left, appRect.bottom - appRect.top, nullptr, nullptr, wc.hInstance, nullptr);
    g_mainHwnd = hwnd;
    if (!CreateDevice(hwnd)) { MessageBoxW(hwnd, L"D3D11 cihazı oluşturulamadı.", L"Hata", MB_OK | MB_ICONERROR); return 1; }
    if (!g_ownWin) { ShowWindow(hwnd, SW_SHOWDEFAULT); UpdateWindow(hwnd); }   // v7.6: Panel:YOK → konak GİZLİ kalır

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    g_mainCtx = ImGui::GetCurrentContext();   // v7.6: konak bağlamı (formlarınki ayrı)
    IMOD::SetupFonts();   // fonts/DejaVu*.ttf — Türkçe karakter desteği
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;   // v7.4: imgui.ini YOK → her açılışta TASARIM boyutu (WYSIWYG)
        ImGui::StyleColorsDark();
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_dev, g_ctx);

    IMOD::App app;
    IMOD::g_app = &app;
    app.HostFrame = g_ownWin ? HostFrameCB : nullptr;   // v7.6: her form KENDİ penceresinde çizilir
    Form1 form1;                   // açılış formu (editörde işaretlenen)
    form1.Name = "Form1";         // GotoForm/ShowForm ada göre bulur
    form1.DesignW = 430;            // tasarım boyutu (Panel:YOK pencere boyutu)
    form1.DesignH = 460;
    form1.Title = u8"Form1";      // Panel:YOK → görev çubuğu başlığı (ImGui başlığı da bu)
    app.Register(&form1);
    form1.Show();

    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessage(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;
        // v7.6 DÜZELTME: mesaj pompası (form pencereleri) ImGui bağlamını
        // değiştirmiş olabilir — ana pencerenin bağlamını HER KARE yeniden kur
        if (g_ownWin) ImGui::SetCurrentContext(g_mainCtx);
        if (g_rw != 0 && g_rh != 0) {
            ImGui_ImplDX11_InvalidateDeviceObjects();
            CleanupRTV();
            g_swap->ResizeBuffers(0, g_rw, g_rh, DXGI_FORMAT_UNKNOWN, 0);
            g_rw = g_rh = 0;
            CreateRTV();
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        if (!app.AnyVisible()) PostQuitMessage(0);
        app.Frame(io.DeltaTime);
        // v7.6 "Panel: YOK": gizlenen formların pencereleri de gizlensin
        // (HideForm/GotoForm/CloseForm + X düğmesi pencereye burada yansır) ve
        // ANA ImGui bağlamına dön (formlar kendi bağlamlarına geçmiş olabilir)
        if (g_ownWin) {
            for (auto* hh : g_hosts)
                if (!hh->form->Visible && IsWindowVisible(hh->hwnd)) ShowWindow(hh->hwnd, SW_HIDE);
            ImGui::SetCurrentContext(g_mainCtx);
        }
        ImGui::Render();
        const float clear[] = { 0.08f, 0.09f, 0.12f, 1.00f };
        g_ctx->OMSetRenderTargets(1, &g_rtv, nullptr);
        g_ctx->ClearRenderTargetView(g_rtv, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        g_swap->Present(1, 0);
    }
    // v7.7 KAPATMA ÇÖKÜŞÜ DÜZELTMESİ: pencereyi ÖNCE yok et, ImGui bağlamını
    // SONRA kapat. (v7.6'da sıra tersti: DestroyContext'ten SONRA DestroyWindow
    // mesaj gönderiyor → serbest bağlam okunuyordu → okuma erişimi ihlali.)
    if (g_ownWin) {
        for (auto* hh : g_hosts) hh->dying = true;          // WndProc: ImGui'e dokunma
        for (auto* hh : g_hosts) {
            if (hh->hwnd) { DestroyWindow(hh->hwnd); hh->hwnd = nullptr; }   // 1) PENCERE
            HostCleanupRTV(*hh);
            if (hh->swap) { hh->swap->Release(); hh->swap = nullptr; }
            ImGui::SetCurrentContext(hh->ctx);                                // 2) IMGUI BAĞLAMI
            ImGui_ImplDX11_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext(hh->ctx);
            delete hh;
        }
        g_hosts.clear();
        ImGui::SetCurrentContext(g_mainCtx);
    }
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    CleanupDevice();
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}
