// ============================================================================
//  buildint.h — DERLEME MERKEZİ (v8.2): VS2019/MSBuild entegrasyonu
//  Kullanıcı talebi: "imgui editorde derle ye basınca = vs2019 da
//  derleyebilme, editorde derleme biti (x64, x86) ve derleme tipi (release,
//  debug) olacak seçime göre derleyecek, dx seçimi de olacak, toplu derle
//  dersem x64 x32 release debug şeklinde derlicek, mega derle ye basarsam
//  tüm dx sürümlerinde tek tek hepsini ve toplu şeklinde."
//
//    * MSBuild keşfi: vswhere (+ bilinen klasör yedeği) → yıl eşleşmeli
//      (VS2019 → 16.x MSBuild). IMOD_FAKE_MSBUILD ortam değişkeni = test kancası
//      (gerçek MSBuild yerine o komut çalışır — Wine/e2e testlerinde kullanılır).
//    * Derleme KUYRUĞU: Durum makinesi UI İŞ PARÇACIĞINDA her karede ilerletilir
//      (Tick) — ekstra thread YOK, kilit YOK, kilitlenme YOK. MSBuild kendi
//      sürecinde çalışır; çıktı borusundan her karede okunur (canlı log kuyruğu).
//    * İŞ TÜRLERİ:
//        - Derle        : seçili bit (x64/x86) × tip (Release/Debug) × DX → 1 iş
//        - Toplu Derle  : seçili DX × {x64,x86} × {Release,Debug}      → 4 iş
//        - Mega Derle   : TÜM DX × toplu                             → 20 iş
//                         (her DX grubundan önce aktif proje O DX ile
//                          yeniden senkronlanır — needSync)
//    * v8.4 MEGA ÇIKTI KLASÖRLERİ (kullanıcı tanımı):
//        Mega Derle her DX'i KENDİ klasörüne derler:
//          <sln>\Release\dx8\<Ad>.dll   (x86 — 32-bit: Metin2 enjeksiyonu)
//          <sln>\Release\dx9\<Ad>.dll ... \dx12\...
//          <sln>\Release\dx8\x64\<Ad>.dll  (x64 — alt klasör)
//          <sln>\Debug\dx8\... aynısı Debug için
//        MSBuild'e -p:OutDir="...\\" geçer (çift tersbölüştürme: Windows arg
//        ayrıştırıcısında sondaki \" tirnağı kaçırmasın diye \\ yazılır).
//        DLL mega = DX8..DX12 (5 DX); EXE mega = DX9/10/11/12/OpenGL3 (5 motor).
//        Toplu/tek derlemede OutDir VARSAYILAN (klasik MSBuild yerleşimi) kalır.
//    * ÇIKTI TESPİTİ: outDir boşsa MSBuild varsayılanı:
//        x64  → <sln>\x64\<Cfg>\<Ad>.exe|.dll
//        x86  → <sln>\<Cfg>\<Ad>.exe|.dll        (Win32 platformu)
//      outDir doluysa: <outDir><Ad>.<ext>. İş bitirilince çıktı diskte
//      aranır, bulunursa raporlanır.
//    * Taşınabilirlik: _WIN32 dışında (Linux birim testleri) süreç kısmı zarif
//      bozulur; kuyruk/etiket/çıktı-yolu/özet mantığı SAF işlevler olarak
//      test edilir (bkz. tests/test_v82_logic.cpp).
// ============================================================================
#pragma once
#include <string>
#include <vector>
#include <functional>

namespace buildint {

// ---------------------------------------------------------------------------
//  MSBuild keşfi
// ---------------------------------------------------------------------------
struct MSBuildInfo {
    std::string path;      // tam yol ("C:\...\MSBuild\Current\Bin\MSBuild.exe")
    int         year = 0;  // 2017 / 2019 / 2022 (yoldan); 0 = .NET Framework MSBuild (yedek)
    std::string note;      // "vswhere" / "klasör taraması" / "IMOD_FAKE_MSBUILD"
};

// Kurulu tüm MSBuild'leri listele (vswhere + bilinen klasörler + .NET yedeği).
// IMOD_FAKE_MSBUILD ortam değişkeni varsa TEK öğe olarak onu döndürür (test).
std::vector<MSBuildInfo> FindMSBuilds();

// Yılına göre MSBuild bul (2019 → VS2019). Bulunamazsa: en yeni kurulu;
// o da yoksa .NET Framework yedeği; hiçbiri yoksa boş.
std::string FindMSBuildForYear(int year);

// Önbellekli keşim (panelde gösterilen). force: önbelleği yenile.
std::string DetectMSBuild(int yearWanted, bool force = false);

// IMOD_FAKE_MSBUILD etkin mi? (panelde "TEST MODU" rozeti)
bool FakeMode();

// ---------------------------------------------------------------------------
//  Derleme işi
// ---------------------------------------------------------------------------
struct BuildJob {
    std::string sln;          // çözüm tam yolu
    std::string projectName;  // "DenemImgui" (çıktı adı için)
    std::string config;       // "Release" | "Debug"
    std::string platform;     // "x64" | "x86"   (çözüm platformu — EmitSln)
    int         backend = 0;  // EditorBackend (etiket + mega senkron)
    bool        dll = false;  // true → .dll ara (değilse .exe)
    bool        needSync = false;  // işten ÖNCE aktif proje bu backend ile
                                   // yeniden üretilecek (mega derleme DX geçişi)
    std::string outDir;       // v8.4: boş değilse MSBuild -p:OutDir bu klasöre
                              // çıkarır (mega: <sln>\<Cfg>\dx<N>[\x64])
};

// iş etiketi: "DX11 · x64 · Release" (panel + log adı)
std::string JobLabel(const BuildJob& j);

// kuyruk kurucuları (SAF işlevler — test edilir):
//   tek   : seçili bit/tip/dx → 1 iş
//   toplu : seçili dx × {x64,x86} × {Release,Debug} → 4 iş
//   mega  : v8.4 — TÜM DX'ler kendi klasörlerine:
//             DLL : dx8,dx9,dx10,dx11,dx12 × {Release,Debug} × {x86,x64}
//                   outDir = <sln>\<Cfg>\dx<N>\ (x86) / ...\x64\ (x64) → 20 iş
//             EXE : dx9,dx10,dx11,dx12,opengl3 × aynı düzen             → 20 iş
//           her DX grubunun İLK işi needSync=true (o DX'e geçiş senkronu)
//           (v8.2'deki "DLL'de mega 4'e iner" kısıtı KALDIRILDI — v8.4'te
//            DLL üretimi seçili DX'i kullanır; dx8 = kendi D3D8 çizimi)
std::vector<BuildJob> MakeJobsSingle(const std::string& sln, const std::string& projectName,
                                     int backend, bool x64, bool release, bool dll);
std::vector<BuildJob> MakeJobsToplu(const std::string& sln, const std::string& projectName,
                                    int backend, bool dll);
std::vector<BuildJob> MakeJobsMega(const std::string& sln, const std::string& projectName,
                                   bool dll, bool* downgraded = nullptr);
// v8.4: mega işinin çıktı klasörü (SAF — test edilir):
//   <sln>\<Cfg>\<dxKimliği>\            (x86 — kullanıcının alıntıladığı yol)
//   <sln>\<Cfg>\<dxKimliği>\x64\       (x64 — çakışmayı önleyen alt klasör)
std::string MegaOutDir(const std::string& sln, const std::string& config,
                       int backend, bool x64);

// ---------------------------------------------------------------------------
//  Çıktı yolu tahmini (SAF — test edilir)
//   outDir boşsa MSBuild varsayılanı:
//     x64  → <slnDir>/x64/<Cfg>/<Ad>.<ext>
//     x86  → <slnDir>/<Cfg>/<Ad>.<ext>            (Win32: platform klasörü yok)
//   outDir doluysa: <outDir><Ad>.<ext> (v8.4 mega klasörleri)
// ext: dll→"dll", değilse "exe". Tahmin + alternatif uzantı da kontrol edilir.
std::string PredictOutput(const std::string& slnDir, const std::string& projectName,
                          const std::string& config, const std::string& platform,
                          bool dll, const std::string& outDir = "");
// diskte gerçekten var olan çıktıyı bul (tahmin + uzantı alternatifi; yoksa boş)
std::string FindOutputOnDisk(const BuildJob& j);

// ---------------------------------------------------------------------------
//  MSBuild komut satırı (SAF — test edilir)
//  '"<msbuild>" "<sln>" -p:Configuration=Release -p:Platform=x64 -m -v:m -nologo -nr:false'
//  v8.4: j.outDir DOLUysa ek olarak  -p:OutDir="<klasör>\\"  (çift \ — Windows
//  arg ayrıştırıcısında sondaki tek \ kapanış tırnağını kaçırır)
std::string BuildCommandLine(const std::string& msbuildPath, const BuildJob& j);

// ---------------------------------------------------------------------------
//  Özet ayrıştırma (SAF — test edilir)
// ---------------------------------------------------------------------------
struct BuildSummary {
    int errors = 0;
    int warnings = 0;
    bool hasSummaryLine = false;   // "    X Uyarı" / "X Warning(s)" satırı görüldü
};
// msbuild çıktısından hata/uyarı sayar (TR/EN: "3 Hata Uyarı" / "Error(s)")
BuildSummary ParseSummary(const std::string& logText);

// ---------------------------------------------------------------------------
//  Durum makinesi (UI iş parçacığında HER KAREDE Tick çağrılır)
// ---------------------------------------------------------------------------
enum class State { Idle, NeedSync, Building, Done };
enum class JobStatus { Pending, Running, Ok, Failed, Cancelled, SyncFailed };

struct JobResult {
    JobStatus status = JobStatus::Pending;
    int       exitCode = -1;
    double    seconds = 0.0;
    std::string output;    // bulunan çıktı yolu (boş = bulunamadı)
    std::string logPath;   // build_logs/<etiket>.log
    int       errors = 0, warnings = 0;
};

// Senkron geri çağrısı: NeedSync durumunda UI katmanı bunu çağırır.
// backend = geçilecek EditorBackend; err = insan-okur hata. false → SyncFailed.
void SetSyncFn(const std::function<bool(int backend, std::string& err)>& fn);
// MSBuild bu VS yılıyla aranır (UI: g_settings.vsYear — varsayılan 2019)
void SetYearHint(int year);

// kuyruğa iş ekle + başlat (çalışırken reddeder: "zaten derleniyor")
bool Start(const std::vector<BuildJob>& jobs, std::string* err = nullptr);
// sonuçları temizle → Idle (yalnız çalışmıyorken)
void Clear();
// çalışan derlemeyi iptal et + kuyruğu boşalt
void Cancel();
void Tick();                                   // her karede (Draw başı)
bool IsRunning();
State GetState();
int  CurrentIndex();                           // -1 = boşta
const std::vector<BuildJob>& Jobs();
const std::vector<JobResult>& Results();
std::string LogTail();                         // çalışan/son işin son ~40 satırı
int OkCount();
int FailCount();
// toplam iş / tamamlanan (progress 0..1)
float Progress();
// panel durumu tek satır: "3/4 · DX11 x64 Release çalışıyor..." (boşta = "")
std::string StatusLine();

} // namespace buildint
