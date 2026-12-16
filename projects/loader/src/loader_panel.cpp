#include "xpe_loader/loader_panel.h"

#include <algorithm>
#include <cwchar>

namespace xpe::loader {
namespace {

constexpr COLORREF kTransparent = RGB(0, 0, 0);
constexpr COLORREF kBackground = RGB(9, 10, 14);
constexpr COLORREF kSidebar = RGB(13, 14, 19);
constexpr COLORREF kCard = RGB(18, 20, 26);
constexpr COLORREF kCardRaised = RGB(23, 25, 32);
constexpr COLORREF kBorder = RGB(43, 45, 53);
constexpr COLORREF kAmber = RGB(238, 169, 17);
constexpr COLORREF kAmberBright = RGB(255, 190, 30);
constexpr COLORREF kAmberDim = RGB(107, 77, 14);
constexpr COLORREF kText = RGB(232, 235, 242);
constexpr COLORREF kMuted = RGB(136, 143, 157);
constexpr COLORREF kFaint = RGB(82, 88, 101);
constexpr COLORREF kGreen = RGB(85, 218, 143);
constexpr COLORREF kYellow = RGB(255, 205, 75);
constexpr COLORREF kRed = RGB(247, 92, 105);
constexpr COLORREF kBlue = RGB(93, 169, 255);

RECT MakeRect(int left, int top, int right, int bottom) {
    return RECT{ left, top, right, bottom };
}

bool InRect(int x, int y, const RECT& rect) {
    return x >= rect.left && x < rect.right &&
           y >= rect.top && y < rect.bottom;
}

void DrawTextLine(HDC dc, int x, int y, COLORREF color,
                  const wchar_t* text) {
    if (!text) return;
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    TextOutW(dc, x, y, text, static_cast<int>(std::wcslen(text)));
}

void Fill(HDC dc, const RECT& rect, COLORREF color) {
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

void Stroke(HDC dc, const RECT& rect, COLORREF color, int width = 1) {
    HPEN pen = CreatePen(PS_SOLID, width, color);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, rect.left, rect.top, rect.right - 1, rect.bottom - 1);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void RoundCard(HDC dc, const RECT& rect, COLORREF fillColor,
               COLORREF borderColor = kBorder) {
    HBRUSH brush = CreateSolidBrush(fillColor);
    HPEN pen = CreatePen(PS_SOLID, 1, borderColor);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, rect.left, rect.top, rect.right, rect.bottom, 12, 12);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
}

void DrawSectionLabel(HDC dc, int x, int y, const wchar_t* title,
                      const wchar_t* subtitle = nullptr) {
    DrawTextLine(dc, x, y, kAmberBright, title);
    if (subtitle) DrawTextLine(dc, x, y + 20, kMuted, subtitle);
}

void DrawPill(HDC dc, int x, int y, int width, const wchar_t* text,
              COLORREF color) {
    RoundCard(dc, MakeRect(x, y, x + width, y + 28),
              RGB(35, 31, 22), color);
    DrawTextLine(dc, x + 12, y + 7, color, text);
}

void DrawStateRow(HDC dc, int x, int y, int width, const wchar_t* title,
                 const wchar_t* detail, bool active, bool warning = false) {
    DrawTextLine(dc, x, y, kText, title);
    DrawTextLine(dc, x, y + 19, kMuted, detail);
    const COLORREF color = warning ? kYellow : (active ? kGreen : kFaint);
    const wchar_t* label = active ? L"READY" : L"WAIT";
    RoundCard(dc, MakeRect(x + width - 92, y + 2, x + width, y + 28),
              active ? RGB(19, 46, 34) : RGB(29, 31, 38), color);
    DrawTextLine(dc, x + width - 80, y + 8, color, label);
}

void DrawValue(HDC dc, int x, int y, const wchar_t* key,
               const std::wstring& value, COLORREF valueColor = kText) {
    DrawTextLine(dc, x, y, kMuted, key);
    DrawTextLine(dc, x + 150, y, valueColor, value.c_str());
}

const wchar_t* PageName(LoaderPanelPage page) {
    switch (page) {
        case LoaderPanelPage::Overview: return L"Loader Overview";
        case LoaderPanelPage::Target: return L"Target Validation";
        case LoaderPanelPage::Safety: return L"Safety Boundary";
        case LoaderPanelPage::About: return L"About XPE Bot";
    }
    return L"Loader Overview";
}

const wchar_t* PageSubtitle(LoaderPanelPage page) {
    switch (page) {
        case LoaderPanelPage::Overview: return L"external bootstrap and deployment status";
        case LoaderPanelPage::Target: return L"process, window and architecture checks";
        case LoaderPanelPage::Safety: return L"ownership boundaries and unload policy";
        case LoaderPanelPage::About: return L"same XPE Bot visual language, separate responsibility";
    }
    return L"external loader";
}

}  // namespace

bool LoaderPanel::Create(HINSTANCE instance) {
    instance_ = instance;

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &LoaderPanel::WindowProc;
    windowClass.hInstance = instance_;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = L"XpeLoaderNeonPanel";
    windowClass.hbrBackground = nullptr;
    classRegistered_ = RegisterClassExW(&windowClass) != 0 ||
                       GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    if (!classRegistered_) return false;

    window_ = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        windowClass.lpszClassName,
        L"XPE Bot Loader",
        WS_POPUP,
        0, 0, kWindowWidth, kWindowHeight,
        nullptr, nullptr, instance_, this);
    if (!window_) {
        if (classRegistered_) UnregisterClassW(windowClass.lpszClassName, instance_);
        classRegistered_ = false;
        return false;
    }

    closeRequested_ = false;
    CenterWindow();
    ShowWindow(window_, SW_SHOW);
    UpdateWindow(window_);
    return true;
}

void LoaderPanel::Destroy() {
    if (window_) {
        DestroyWindow(window_);
        window_ = nullptr;
    }
    if (classRegistered_ && instance_) {
        UnregisterClassW(L"XpeLoaderNeonPanel", instance_);
        classRegistered_ = false;
    }
}

bool LoaderPanel::Pump() {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        if (message.message == WM_QUIT) {
            closeRequested_ = true;
            break;
        }
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    if (window_) InvalidateRect(window_, nullptr, FALSE);
    return !closeRequested_;
}

void LoaderPanel::SetState(const LoaderPanelState& state) {
    state_ = state;
    if (window_) InvalidateRect(window_, nullptr, FALSE);
}

void LoaderPanel::CenterWindow() {
    if (!window_) return;
    const int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    const int screenHeight = GetSystemMetrics(SM_CYSCREEN);
    const int x = std::max(0, (screenWidth - kWindowWidth) / 2);
    const int y = std::max(0, (screenHeight - kWindowHeight) / 2);
    SetWindowPos(window_, HWND_TOP, x, y, kWindowWidth, kWindowHeight,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void LoaderPanel::HandleClick(int x, int y) {
    if (!window_) return;
    if (InRect(x, y, MakeRect(970, 18, 1018, 58))) {
        closeRequested_ = true;
        return;
    }
    if (x < kSidebarWidth) {
        if (InRect(x, y, MakeRect(16, 94, 178, 136))) page_ = LoaderPanelPage::Overview;
        else if (InRect(x, y, MakeRect(16, 144, 178, 186))) page_ = LoaderPanelPage::Target;
        else if (InRect(x, y, MakeRect(16, 194, 178, 236))) page_ = LoaderPanelPage::Safety;
        else if (InRect(x, y, MakeRect(16, 244, 178, 286))) page_ = LoaderPanelPage::About;
        InvalidateRect(window_, nullptr, FALSE);
    }
}

LRESULT CALLBACK LoaderPanel::WindowProc(HWND window, UINT message,
                                          WPARAM wParam, LPARAM lParam) {
    auto* panel = reinterpret_cast<LoaderPanel*>(
        GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        panel = static_cast<LoaderPanel*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(panel));
    }
    if (message == WM_PAINT && panel) {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        RECT rect{};
        GetClientRect(window, &rect);
        panel->Paint(dc, rect);
        EndPaint(window, &paint);
        return 0;
    }
    if (message == WM_LBUTTONUP && panel) {
        panel->HandleClick(static_cast<short>(LOWORD(lParam)),
                           static_cast<short>(HIWORD(lParam)));
        return 0;
    }
    if (message == WM_CLOSE && panel) {
        panel->closeRequested_ = true;
        return 0;
    }
    if (message == WM_ERASEBKGND) return 1;
    return DefWindowProcW(window, message, wParam, lParam);
}

void LoaderPanel::Paint(HDC dc, const RECT& rect) {
    Fill(dc, rect, kBackground);
    Fill(dc, MakeRect(0, 0, kSidebarWidth, rect.bottom), kSidebar);
    Stroke(dc, MakeRect(kSidebarWidth, 0, kSidebarWidth + 1, rect.bottom), kBorder);

    HFONT font = CreateFontW(15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH, L"Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, font);

    DrawTextLine(dc, 24, 24, kText, L"XPE BOT");
    DrawTextLine(dc, 24, 47, kAmberBright, L"LOADER CONTROL");
    DrawTextLine(dc, 24, 68, kFaint, L"same neon language / separate process role");

    const LoaderPanelPage pages[] = {
        LoaderPanelPage::Overview, LoaderPanelPage::Target,
        LoaderPanelPage::Safety, LoaderPanelPage::About,
    };
    const wchar_t* names[] = {
        L"Overview", L"Target", L"Safety", L"About",
    };
    const wchar_t* marks[] = { L"01", L"02", L"03", L"04" };
    for (int index = 0; index < 4; ++index) {
        const int y = 94 + index * 50;
        const bool active = page_ == pages[index];
        if (active) RoundCard(dc, MakeRect(16, y, 178, y + 42),
                              RGB(54, 40, 12), kAmberDim);
        DrawTextLine(dc, 28, y + 13, active ? kAmberBright : kFaint, marks[index]);
        DrawTextLine(dc, 61, y + 13, active ? kText : kMuted, names[index]);
    }

    DrawTextLine(dc, 24, rect.bottom - 84, kFaint, L"x64  validated target");
    DrawTextLine(dc, 24, rect.bottom - 61, kFaint, L"RPC  optional / loader-owned");
    DrawTextLine(dc, 24, rect.bottom - 38, kRed, L"close  leaves DLL lifecycle to runtime");

    RECT header = MakeRect(kSidebarWidth + 1, 0, rect.right, 78);
    Fill(dc, header, RGB(11, 12, 17));
    DrawTextLine(dc, kSidebarWidth + 30, 20, kText, PageName(page_));
    DrawTextLine(dc, kSidebarWidth + 30, 44, kMuted, PageSubtitle(page_));
    const COLORREF stateColor = state_.loaded ? kGreen : kYellow;
    DrawTextLine(dc, rect.right - 252, 22, stateColor,
                 state_.loaded ? L"● INTERNAL LOADED" : L"● LOADER WAITING");
    DrawTextLine(dc, rect.right - 252, 46, kFaint,
                 state_.targetAlive ? L"target: alive" : L"target: not confirmed");
    RoundCard(dc, MakeRect(970, 18, 1018, 58), RGB(45, 24, 26), kRed);
    DrawTextLine(dc, 987, 28, kRed, L"×");

    RECT content = MakeRect(kSidebarWidth + 30, 94, rect.right - 28,
                            rect.bottom - 26);
    switch (page_) {
        case LoaderPanelPage::Overview: PaintOverview(dc, content); break;
        case LoaderPanelPage::Target: PaintTarget(dc, content); break;
        case LoaderPanelPage::Safety: PaintSafety(dc, content); break;
        case LoaderPanelPage::About: PaintAbout(dc, content); break;
    }

    SelectObject(dc, oldFont);
    DeleteObject(font);
}

void LoaderPanel::PaintOverview(HDC dc, const RECT& content) {
    const int left = content.left;
    const int top = content.top;
    RECT session = MakeRect(left, top, left + 360, top + 218);
    RECT status = MakeRect(left + 380, top, content.right, top + 218);
    RECT details = MakeRect(left, top + 240, content.right, top + 442);
    RoundCard(dc, session, kCard);
    RoundCard(dc, status, kCard);
    RoundCard(dc, details, kCard);

    DrawSectionLabel(dc, left + 18, top + 18, L"SESSION", L"external bootstrap / no internal memory logic");
    DrawValue(dc, left + 18, top + 72, L"Target", state_.targetName,
              state_.targetFound ? kGreen : kYellow);
    DrawValue(dc, left + 18, top + 100, L"PID", state_.pid,
              state_.targetFound ? kText : kMuted);
    DrawValue(dc, left + 18, top + 128, L"DLL", state_.dllPath,
              state_.loaded ? kGreen : kMuted);
    DrawValue(dc, left + 18, top + 156, L"RPC", state_.rpcConnected ? L"connected" : L"disabled",
              state_.rpcConnected ? kBlue : kMuted);

    DrawSectionLabel(dc, left + 398, top + 18, L"LOAD STATE", L"validated before remote LoadLibraryW");
    DrawStateRow(dc, left + 398, top + 72, 330, L"Target discovered",
                 L"process image and top-level window", state_.targetFound);
    DrawStateRow(dc, left + 398, top + 122, 330, L"Architecture / access",
                 L"Windows x64 validation and process handle", state_.validated);
    DrawStateRow(dc, left + 398, top + 172, 330, L"Internal DLL",
                 L"module load reported by the target thread", state_.loaded,
                 !state_.loaded && state_.targetFound);

    DrawSectionLabel(dc, left + 18, top + 258, L"DEPLOYMENT STATUS", L"the DLL owns its in-process panel and lifecycle");
    DrawTextLine(dc, left + 18, top + 316, state_.loaded ? kGreen : kYellow,
                 state_.status.c_str());
    DrawTextLine(dc, left + 18, top + 350, kMuted, state_.detail.c_str());
    DrawTextLine(dc, left + 18, top + 394, kBlue,
                 L"Default UI: matching XPE Bot dark/amber system, separate loader code.");
}

void LoaderPanel::PaintTarget(HDC dc, const RECT& content) {
    const int left = content.left;
    const int top = content.top;
    RECT checks = MakeRect(left, top, left + 500, top + 430);
    RECT facts = MakeRect(left + 520, top, content.right, top + 430);
    RoundCard(dc, checks, kCard);
    RoundCard(dc, facts, kCard);

    DrawSectionLabel(dc, left + 18, top + 18, L"TARGET CHECKS", L"fail closed before any load attempt");
    DrawStateRow(dc, left + 18, top + 80, 450, L"Process image",
                 L"Brawlhalla.exe", state_.targetFound);
    DrawStateRow(dc, left + 18, top + 140, 450, L"Top-level window",
                 L"visible and owned by the target PID", state_.targetFound);
    DrawStateRow(dc, left + 18, top + 200, 450, L"x64 compatibility",
                 L"loader and target architecture match", state_.validated);
    DrawStateRow(dc, left + 18, top + 260, 450, L"Process permissions",
                 L"query/read/write/thread access", state_.validated);
    DrawTextLine(dc, left + 18, top + 356, kYellow,
                 L"The loader never receives Entity, AVM, ESP or combat data.");

    DrawSectionLabel(dc, left + 540, top + 18, L"TARGET FACTS", L"resolved from the external process boundary");
    DrawValue(dc, left + 540, top + 84, L"Image", state_.targetName);
    DrawValue(dc, left + 540, top + 118, L"PID", state_.pid);
    DrawValue(dc, left + 540, top + 152, L"Window", state_.targetFound ? L"top-level window found" : L"not found",
              state_.targetFound ? kGreen : kYellow);
    DrawValue(dc, left + 540, top + 186, L"DLL path", state_.dllPath);
    DrawTextLine(dc, left + 540, top + 258, kMuted,
                 L"A failed check remains visible; it does not fall through to injection.");
}

void LoaderPanel::PaintSafety(HDC dc, const RECT& content) {
    const int left = content.left;
    const int top = content.top;
    RECT ownership = MakeRect(left, top, content.right, top + 188);
    RECT lifecycle = MakeRect(left, top + 210, content.right, top + 442);
    RoundCard(dc, ownership, kCard);
    RoundCard(dc, lifecycle, kCard);

    DrawSectionLabel(dc, left + 18, top + 18, L"OWNERSHIP MAP", L"same visual system, deliberately different code boundaries");
    DrawPill(dc, left + 18, top + 72, 180, L"LOADER  ·  process", kBlue);
    DrawPill(dc, left + 214, top + 72, 190, L"DLL  ·  runtime", kAmberBright);
    DrawPill(dc, left + 420, top + 72, 190, L"RPC  ·  optional", kGreen);
    DrawTextLine(dc, left + 18, top + 134, kMuted,
                 L"Loader: target validation, DLL path, remote load and optional Discord IPC.");
    DrawTextLine(dc, left + 18, top + 158, kMuted,
                 L"DLL: Entity reads, panel, diagnostics, decisions and input guard.");

    DrawSectionLabel(dc, left + 18, top + 228, L"LIFECYCLE POLICY", L"no raw remote FreeLibrary from this executable");
    DrawTextLine(dc, left + 18, top + 286, kYellow,
                 L"F10 in the internal panel requests the DLL-owned clean self-unload path.");
    DrawTextLine(dc, left + 18, top + 318, kMuted,
                 L"Closing the loader window does not terminate the target or force-unload its workers.");
    DrawTextLine(dc, left + 18, top + 350, kMuted,
                 L"Any pause, focus loss or panic remains governed by the DLL input guard.");
    DrawTextLine(dc, left + 18, top + 394, kGreen,
                 L"Safe boundary: loader stays external; internal runtime stays read-only/fail-closed.");
}

void LoaderPanel::PaintAbout(HDC dc, const RECT& content) {
    const int left = content.left;
    const int top = content.top;
    RECT card = MakeRect(left, top, content.right, top + 442);
    RoundCard(dc, card, kCard);
    DrawSectionLabel(dc, left + 18, top + 18, L"XPE BOT", L"coordinated monorepo / separate Windows x64 projects");
    DrawTextLine(dc, left + 18, top + 88, kText,
                 L"The loader and internal DLL share the XPE Bot visual language:");
    DrawTextLine(dc, left + 18, top + 122, kAmberBright,
                 L"dark graphite cards  ·  amber controls  ·  green validated state");
    DrawTextLine(dc, left + 18, top + 168, kMuted,
                 L"The matching interface is intentional, while responsibilities remain isolated.");
    DrawTextLine(dc, left + 18, top + 216, kBlue,
                 L"projects/loader        xpe_loader.exe");
    DrawTextLine(dc, left + 18, top + 250, kAmberBright,
                 L"projects/internal_dll  xpe_internal.dll");
    DrawTextLine(dc, left + 18, top + 304, kMuted,
                 L"Artifacts are built and downloaded separately from CI.");
    DrawTextLine(dc, left + 18, top + 350, kMuted,
                 L"No legacy external project, AVM reader or raw dump belongs in this tree.");
    DrawTextLine(dc, left + 18, top + 396, kGreen,
                 L"Ready for a reviewed main-branch release.");
}

}  // namespace xpe::loader
