//== IMGOD:MAIN-SIG backend=4 theme=0 sdk=1 vs=2022 fw=15 panel=1 scene=0 kind=exe startup=Form1 forms=Form1 sizes=430x520 title=Form1
// main.cpp — IMGUI_GOD_SSSTIER üretimi (OpenGL 3)
#include "Global.h"
#include "Form1.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_opengl3.h"
#include <tchar.h>
#include <windows.h>
#include <GL/gl.h>   // v7.4: glViewport/glClearColor için (eski şablonda eksikti)
#pragma comment(lib, "opengl32.lib")

extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static HDC g_hdc; static HGLRC g_hrc;
static bool CreateGL(HWND hwnd) {
    g_hdc = GetDC(hwnd);
    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof pfd;
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DOUBLEBUFFER | PFD_SUPPORT_OPENGL | PFD_DRAW_TO_WINDOW;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    int fmt = ChoosePixelFormat(g_hdc, &pfd);
    if (!fmt) return false;
    if (!SetPixelFormat(g_hdc, fmt, &pfd)) return false;
    g_hrc = wglCreateContext(g_hdc);
    if (!g_hrc) return false;
    if (!wglMakeCurrent(g_hdc, g_hrc)) return false;
    return true;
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
    HDC hdc = nullptr;                        // bu pencerenin GL yüzeyi
    HGLRC hrc = nullptr;                      // bu pencerenin GL bağlamı
    ImGuiContext* ctx = nullptr;
    UINT rw = 0, rh = 0;
    int titleBarH = 29;
    bool dying = false;   // v7.7: pencere kapanıyor — WndProc ImGui'e dokunmaz
};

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
    // bu pencereye özgü OpenGL bağlamı (piksel biçimi pencere başına)
    h->hdc = GetDC(h->hwnd);
    PIXELFORMATDESCRIPTOR pfd = {};
    pfd.nSize = sizeof pfd;
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DOUBLEBUFFER | PFD_SUPPORT_OPENGL | PFD_DRAW_TO_WINDOW;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    int fmt = ChoosePixelFormat(h->hdc, &pfd);
    bool ok = fmt && SetPixelFormat(h->hdc, fmt, &pfd);
    if (ok) { h->hrc = wglCreateContext(h->hdc); ok = h->hrc && wglMakeCurrent(h->hdc, h->hrc); }
    if (!ok) {
        if (h->hrc) wglDeleteContext(h->hrc);
        if (h->hdc) ReleaseDC(h->hwnd, h->hdc);
        DestroyWindow(h->hwnd); delete h; return nullptr;
    }
    h->ctx = ImGui::CreateContext();
    ImGui::SetCurrentContext(h->ctx);
    IMOD::SetupFonts();                     // fonts/DejaVu*.ttf — bağlam başına
    ImGuiIO& hio = ImGui::GetIO(); (void)hio;
    hio.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    hio.IniFilename = nullptr;              // imgui.ini YOK → TASARIM boyutu
        ImGui::StyleColorsDark();
    ImGui_ImplWin32_InitForOpenGL(h->hwnd);
    ImGui_ImplOpenGL3_Init();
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
        if (hh) { hh->rw = LOWORD(lParam); hh->rh = HIWORD(lParam); return 0; }
        break;                              // konak → varsayılan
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
    if (!wglMakeCurrent(h->hdc, h->hrc)) return;
    h->rw = h->rh = 0;                       // GL viewport her kare istemciden okunur

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (!f->Loaded) { f->OnLoad(); f->Loaded = true; }
    f->TickTimers(dt);
    f->Render();
    h->titleBarH = (int)(ImGui::GetStyle().FramePadding.y * 2.0f + ImGui::GetFontSize()) + 1;
    ImGui::Render();
    int vw, vh; RECT vr; GetClientRect(h->hwnd, &vr); vw = vr.right; vh = vr.bottom;
    glViewport(0, 0, vw, vh);
    glClearColor(0.08f, 0.09f, 0.12f, 1.00f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SwapBuffers(h->hdc);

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
    if (!CreateGL(hwnd)) { MessageBoxW(hwnd, L"OpenGL bağlamı oluşturulamadı.", L"Hata", MB_OK | MB_ICONERROR); return 1; }
    if (!g_ownWin) { ShowWindow(hwnd, SW_SHOWDEFAULT); UpdateWindow(hwnd); }   // v7.6: Panel:YOK → konak GİZLİ kalır

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    g_mainCtx = ImGui::GetCurrentContext();   // v7.6: konak bağlamı (formlarınki ayrı)
    IMOD::SetupFonts();   // fonts/DejaVu*.ttf — Türkçe karakter desteği
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;   // v7.4: imgui.ini YOK → her açılışta TASARIM boyutu (WYSIWYG)
        ImGui::StyleColorsDark();
    ImGui_ImplWin32_InitForOpenGL(hwnd);
    ImGui_ImplOpenGL3_Init();

    IMOD::App app;
    IMOD::g_app = &app;
    app.HostFrame = g_ownWin ? HostFrameCB : nullptr;   // v7.6: her form KENDİ penceresinde çizilir
    Form1 form1;                   // açılış formu (editörde işaretlenen)
    form1.Name = "Form1";         // GotoForm/ShowForm ada göre bulur
    form1.DesignW = 430;            // tasarım boyutu (Panel:YOK pencere boyutu)
    form1.DesignH = 520;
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
        // v7.6: konak GL + ImGui bağlamını HER KARE yeniden kur (form pencereleri
        // mesaj pompasında bağlamları değiştirmiş olabilir)
        if (g_ownWin) { wglMakeCurrent(g_hdc, g_hrc); ImGui::SetCurrentContext(g_mainCtx); }
        ImGui_ImplOpenGL3_NewFrame();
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
            wglMakeCurrent(g_hdc, g_hrc);
        }
        ImGui::Render();
        int w, h; RECT r; GetClientRect(hwnd, &r); w = r.right; h = r.bottom;
        glViewport(0, 0, w, h);
        glClearColor(0.08f, 0.09f, 0.12f, 1.00f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        SwapBuffers(g_hdc);
    }
        wglMakeCurrent(g_hdc, g_hrc);
    // v7.7 KAPATMA ÇÖKÜŞÜ DÜZELTMESİ: GL yüzeyini + pencereyi ÖNCE yok et,
    // ImGui bağlamını SONRA kapat (v7.6 ters sıra → imgui_impl_win32.cpp:641 AV).
    if (g_ownWin) {
        for (auto* hh : g_hosts) hh->dying = true;          // WndProc: ImGui'e dokunma
        for (auto* hh : g_hosts) {
            wglMakeCurrent(nullptr, nullptr);                                 // 1) GL + PENCERE
            if (hh->hrc) { wglDeleteContext(hh->hrc); hh->hrc = nullptr; }
            if (hh->hdc) { ReleaseDC(hh->hwnd, hh->hdc); hh->hdc = nullptr; }
            if (hh->hwnd) { DestroyWindow(hh->hwnd); hh->hwnd = nullptr; }
            ImGui::SetCurrentContext(hh->ctx);                                // 2) IMGUI BAĞLAMI
            ImGui_ImplOpenGL3_Shutdown();
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext(hh->ctx);
            delete hh;
        }
        g_hosts.clear();
        ImGui::SetCurrentContext(g_mainCtx);
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    wglMakeCurrent(nullptr, nullptr);
    if (g_hrc) wglDeleteContext(g_hrc);
    if (g_hdc) ReleaseDC(hwnd, g_hdc);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return 0;
}
