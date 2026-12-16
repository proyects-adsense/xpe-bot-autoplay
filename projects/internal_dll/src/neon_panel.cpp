#include "xpe_internal/neon_panel.h"
#include "xpe_internal/schema_cache.h"
#include "xpe_internal/schema_resolver.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>

namespace xpe::internal {
namespace {

constexpr int kSidebarWidth = 190;
constexpr int kWindowWidth = 1040;
constexpr int kWindowHeight = 720;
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
    return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
}

void DrawTextLine(HDC dc, int x, int y, COLORREF color, const char* text) {
    if (!text) return;
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    TextOutA(dc, x, y, text, static_cast<int>(std::strlen(text)));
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

void DrawSectionLabel(HDC dc, int x, int y, const char* title,
                      const char* subtitle = nullptr) {
    DrawTextLine(dc, x, y, kAmberBright, title);
    if (subtitle) DrawTextLine(dc, x, y + 19, kMuted, subtitle);
}

void DrawToggle(HDC dc, int x, int y, bool enabled, bool warning = false) {
    const COLORREF track = enabled ? kAmber : RGB(54, 58, 67);
    const COLORREF outline = warning ? kRed : (enabled ? kAmberBright : kBorder);
    HBRUSH brush = CreateSolidBrush(track);
    HPEN pen = CreatePen(PS_SOLID, 1, outline);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    RoundRect(dc, x, y, x + 44, y + 22, 11, 11);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);

    HBRUSH knobBrush = CreateSolidBrush(enabled ? RGB(255, 249, 232) : kMuted);
    HGDIOBJ old = SelectObject(dc, knobBrush);
    Ellipse(dc, enabled ? x + 25 : x + 3, y + 3,
            enabled ? x + 41 : x + 19, y + 19);
    SelectObject(dc, old);
    DeleteObject(knobBrush);
}

void DrawSlider(HDC dc, int x, int y, int width, int value) {
    value = std::clamp(value, 0, 100);
    RECT track = MakeRect(x, y + 7, x + width, y + 11);
    Fill(dc, track, RGB(58, 61, 70));
    RECT active = MakeRect(x, y + 7, x + width * value / 100, y + 11);
    Fill(dc, active, kAmber);
    HBRUSH knob = CreateSolidBrush(kAmberBright);
    HGDIOBJ old = SelectObject(dc, knob);
    const int knobX = x + width * value / 100;
    Ellipse(dc, knobX - 6, y + 1, knobX + 6, y + 17);
    SelectObject(dc, old);
    DeleteObject(knob);
}

void DrawChip(HDC dc, int x, int y, int width, const char* text,
              bool selected, COLORREF selectedColor = kAmber) {
    RECT chip = MakeRect(x, y, x + width, y + 30);
    RoundCard(dc, chip, selected ? RGB(65, 47, 10) : kCardRaised,
              selected ? selectedColor : kBorder);
    DrawTextLine(dc, x + 12, y + 8, selected ? kAmberBright : kMuted, text);
}

void DrawRow(HDC dc, int x, int y, int width, const char* title,
             const char* subtitle, bool enabled, bool warning = false) {
    DrawTextLine(dc, x, y, kText, title);
    if (subtitle) DrawTextLine(dc, x, y + 18, kMuted, subtitle);
    DrawToggle(dc, x + width - 44, y + 2, enabled, warning);
}

void DrawValue(HDC dc, int x, int y, const char* key, const char* value,
               COLORREF valueColor = kText) {
    DrawTextLine(dc, x, y, kMuted, key);
    DrawTextLine(dc, x + 125, y, valueColor, value);
}

void DrawButtonCentered(HDC dc, const RECT& rect, COLORREF fillColor,
                        COLORREF borderColor, COLORREF textColor,
                        const char* text) {
    RoundCard(dc, rect, fillColor, borderColor);
    SetTextColor(dc, textColor);
    SetBkMode(dc, TRANSPARENT);
    RECT inner = rect;
    DrawTextA(dc, text, -1, &inner, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

const char* PageName(PanelPage page) {
    switch (page) {
        case PanelPage::Dashboard: return "Dashboard";
        case PanelPage::Playstyles: return "Playstyles & AI";
        case PanelPage::Combat: return "Combat / Offstage";
        case PanelPage::Visuals: return "ESP / Visuals";
        case PanelPage::Settings: return "Settings / Slots";
    }
    return "Dashboard";
}

const char* PageSubtitle(PanelPage page) {
    switch (page) {
        case PanelPage::Dashboard: return "Live runtime state and guarded controls";
        case PanelPage::Playstyles: return "Decision profile and reaction parameters";
        case PanelPage::Combat: return "Counter, recovery and offstage policy";
        case PanelPage::Visuals: return "Read-only overlays and visual diagnostics";
        case PanelPage::Settings: return "Profiles, hotkeys, offsets and diagnostics";
    }
    return "Internal control panel";
}

const char* OnOff(bool value) {
    return value ? "ON" : "OFF";
}

const char* KnownInt(int value, bool known, char* buffer, std::size_t size) {
    if (!known) {
        std::snprintf(buffer, size, "n/a");
    } else {
        std::snprintf(buffer, size, "%d", value);
    }
    return buffer;
}

// --- Schema helpers ---

schema::UiSnapshot CurrentSchemaUi() {
    return schema::Cache::Instance().Snapshot();
}

bool SchemaBusy() {
    return schema::Resolver::Instance().Busy();
}

struct SchemaVisual {
    const char* label;
    COLORREF color;
};

SchemaVisual SchemaStatusVisual(schema::Status status) {
    switch (status) {
        case schema::Status::NotRun:   return { "NOT RUN",  kMuted  };
        case schema::Status::Scanning: return { "SCANNING", kYellow };
        case schema::Status::Ready:    return { "READY",    kGreen  };
        case schema::Status::Stale:    return { "STALE",    kRed    };
        case schema::Status::Failed:   return { "FAILED",   kRed    };
        case schema::Status::Partial:  return { "PARTIAL",  kYellow };
    }
    return { "UNKNOWN", kMuted };
}

void DrawActorCard(HDC dc, const RECT& rect, const char* title,
                   const Actor& actor, bool present, COLORREF accent) {
    RoundCard(dc, rect, kCard, accent);
    DrawSectionLabel(dc, rect.left + 16, rect.top + 16, title,
                     present ? "validated Entity actor" : "not identified");
    if (!present) {
        DrawTextLine(dc, rect.left + 16, rect.top + 68, kMuted,
                     "Waiting for a conclusive local/enemy pair.");
        return;
    }

    char line[160]{};
    std::snprintf(line, sizeof(line), "position  X %.1f   Y %.1f",
                  actor.position.x, actor.position.y);
    DrawTextLine(dc, rect.left + 16, rect.top + 68, kText, line);
    std::snprintf(line, sizeof(line), "damage    %.1f%s",
                  actor.damage, actor.damageKnown ? "" : " (candidate)");
    DrawTextLine(dc, rect.left + 16, rect.top + 92, kText, line);
    std::snprintf(line, sizeof(line), "weapon    %s%d",
                  actor.weaponKnown ? "confirmed #" : "unknown #", actor.weaponTypeId);
    DrawTextLine(dc, rect.left + 16, rect.top + 116, actor.weaponKnown ? kGreen : kMuted, line);
    char air[16]{}, dash[16]{}, stun[16]{};
    KnownInt(actor.airborne, actor.airborneKnown, air, sizeof(air));
    KnownInt(actor.dashing, actor.dashingKnown, dash, sizeof(dash));
    KnownInt(actor.stun, actor.stunKnown, stun, sizeof(stun));
    std::snprintf(line, sizeof(line), "air %s  dash %s  stun %s", air, dash, stun);
    DrawTextLine(dc, rect.left + 16, rect.top + 140, kMuted, line);
    char stocks[16]{}, recovery[16]{};
    KnownInt(actor.stocks, actor.stocksKnown, stocks, sizeof(stocks));
    KnownInt(actor.recoveryOptions, actor.recoveryOptionsKnown, recovery, sizeof(recovery));
    std::snprintf(line, sizeof(line), "stocks %s  recovery options %s", stocks, recovery);
    DrawTextLine(dc, rect.left + 16, rect.top + 164, kMuted, line);
    // PowerID indicator (currently always 0 — confirmed later)
    const char* attackIdStr = actor.attackIdKnown ? "confirmed" : "not-confirmed";
    std::snprintf(line, sizeof(line), "attackId  %d (%s)",
                  actor.attackId, attackIdStr);
    DrawTextLine(dc, rect.left + 16, rect.top + 188,
                 actor.attackIdKnown ? kGreen : kFaint, line);
}

}  // namespace

bool NeonPanel::Create(HINSTANCE instance, HWND gameWindow) {
    instance_ = instance;
    gameWindow_ = gameWindow;
    config_.LoadFromDisk();

    WNDCLASSEXA wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &NeonPanel::WindowProc;
    wc.hInstance = instance_;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = "XpeInternalNeonPanel";
    wc.hbrBackground = nullptr;
    classRegistered_ = RegisterClassExA(&wc) != 0 ||
                       GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
    if (!classRegistered_) return false;

    window_ = CreateWindowExA(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
        wc.lpszClassName,
        "XPE Bot Internal",
        WS_POPUP,
        0, 0, kWindowWidth, kWindowHeight,
        nullptr, nullptr, instance_, this);
    if (!window_) {
        if (classRegistered_) UnregisterClassA(wc.lpszClassName, instance_);
        classRegistered_ = false;
        return false;
    }

    SetLayeredWindowAttributes(window_, kTransparent, 0, LWA_COLORKEY);
    ShowWindow(window_, SW_HIDE);
    visible_ = false;
    return true;
}

void NeonPanel::Destroy() {
    if (window_) {
        DestroyWindow(window_);
        window_ = nullptr;
    }
    if (classRegistered_ && instance_) {
        UnregisterClassA("XpeInternalNeonPanel", instance_);
        classRegistered_ = false;
    }
    visible_ = false;
}

void NeonPanel::Toggle() {
    visible_ = !visible_;
    if (window_) ShowWindow(window_, visible_ ? SW_SHOWNA : SW_HIDE);
}

bool NeonPanel::Visible() const noexcept {
    return visible_;
}

UiConfig NeonPanel::Config() const {
    return config_.Snapshot();
}

void NeonPanel::DisableAutomation() {
    config_.DisableAutomation();
}

void NeonPanel::SetState(const RuntimeSnapshot& snapshot,
                         const DecisionState& decision) {
    std::lock_guard lock(stateMutex_);
    snapshot_ = snapshot;
    decision_ = decision;
}

PanelAction NeonPanel::PollHotkeys() {
    const UiConfig config = Config();
    auto edge = [](int key, bool& wasDown) {
        const bool down = key > 0 && (GetAsyncKeyState(key) & 0x8000) != 0;
        const bool pressed = down && !wasDown;
        wasDown = down;
        return pressed;
    };

    if (edge(config.menuHotkey, insertDown_)) return PanelAction::TogglePanel;
    if (edge(VK_F1, f1Down_)) {
        config_.Apply([](UiConfig& value) { value.autoPlayEnabled = !value.autoPlayEnabled; });
    }
    if (edge(VK_F2, f2Down_)) {
        config_.Apply([](UiConfig& value) { value.espEnabled = !value.espEnabled; });
    }
    if (edge(VK_F3, f3Down_)) return PanelAction::ConfirmOffsets;
    if (edge(VK_F4, f4Down_)) return PanelAction::RefreshSchema;
    if (edge(VK_F10, f10Down_)) return PanelAction::RequestUnload;
    if (edge(config.panicHotkey, panicDown_)) {
        DisableAutomation();
        return PanelAction::Panic;
    }
    return PanelAction::None;
}

void NeonPanel::HandleClick(int x, int y) {
    if (!window_) return;

    if (x < kSidebarWidth) {
        if (InRect(x, y, MakeRect(16, 94, 178, 136))) page_ = PanelPage::Dashboard;
        else if (InRect(x, y, MakeRect(16, 144, 178, 186))) page_ = PanelPage::Playstyles;
        else if (InRect(x, y, MakeRect(16, 194, 178, 236))) page_ = PanelPage::Combat;
        else if (InRect(x, y, MakeRect(16, 244, 178, 286))) page_ = PanelPage::Visuals;
        else if (InRect(x, y, MakeRect(16, 294, 178, 336))) page_ = PanelPage::Settings;
        InvalidateRect(window_, nullptr, FALSE);
        return;
    }

    switch (page_) {
        case PanelPage::Dashboard:
            if (InRect(x, y, MakeRect(950, 164, 994, 186))) {
                config_.Apply([](UiConfig& value) { value.autoPlayEnabled = !value.autoPlayEnabled; });
            } else if (InRect(x, y, MakeRect(950, 220, 994, 242))) {
                config_.Apply([](UiConfig& value) { value.espEnabled = !value.espEnabled; });
            }
            break;
        case PanelPage::Playstyles:
            if (InRect(x, y, MakeRect(238, 150, 388, 180))) {
                config_.Apply([](UiConfig& value) { value.playstyle = Playstyle::Passive; });
            } else if (InRect(x, y, MakeRect(400, 150, 550, 180))) {
                config_.Apply([](UiConfig& value) { value.playstyle = Playstyle::Balanced; });
            } else if (InRect(x, y, MakeRect(562, 150, 712, 180))) {
                config_.Apply([](UiConfig& value) { value.playstyle = Playstyle::Aggressive; });
            } else if (InRect(x, y, MakeRect(724, 150, 874, 180))) {
                config_.Apply([](UiConfig& value) { value.playstyle = Playstyle::Custom; });
            } else if (InRect(x, y, MakeRect(480, 285, 740, 315))) {
                config_.Apply([&](UiConfig& value) { value.spacing = (x - 480) * 100 / 260; });
            } else if (InRect(x, y, MakeRect(480, 340, 740, 370))) {
                config_.Apply([&](UiConfig& value) { value.reactionProbability = (x - 480) * 100 / 260; });
            } else if (InRect(x, y, MakeRect(480, 395, 740, 425))) {
                config_.Apply([&](UiConfig& value) { value.pickupPriority = (x - 480) * 100 / 260; });
            } else if (InRect(x, y, MakeRect(480, 450, 740, 480))) {
                config_.Apply([&](UiConfig& value) { value.antiPattern = (x - 480) * 100 / 260; });
            }
            break;
        case PanelPage::Combat:
            if (InRect(x, y, MakeRect(644, 172, 688, 194))) {
                config_.Apply([](UiConfig& value) { value.autoCounter = !value.autoCounter; });
            } else if (InRect(x, y, MakeRect(644, 222, 688, 244))) {
                config_.Apply([](UiConfig& value) { value.autoDodge = !value.autoDodge; });
            } else if (InRect(x, y, MakeRect(644, 272, 688, 294))) {
                config_.Apply([](UiConfig& value) { value.recoveryAssist = !value.recoveryAssist; });
            } else if (InRect(x, y, MakeRect(644, 322, 688, 344))) {
                config_.Apply([](UiConfig& value) { value.edgeGuard = !value.edgeGuard; });
            } else if (InRect(x, y, MakeRect(644, 372, 688, 394))) {
                config_.Apply([](UiConfig& value) { value.weaponPickup = !value.weaponPickup; });
            }
            break;
        case PanelPage::Visuals:
            if (InRect(x, y, MakeRect(644, 170, 688, 192))) {
                config_.Apply([](UiConfig& value) { value.espPlayers = !value.espPlayers; });
            } else if (InRect(x, y, MakeRect(644, 220, 688, 242))) {
                config_.Apply([](UiConfig& value) { value.espBoxes = !value.espBoxes; });
            } else if (InRect(x, y, MakeRect(644, 270, 688, 292))) {
                config_.Apply([](UiConfig& value) { value.espOutlines = !value.espOutlines; });
            } else if (InRect(x, y, MakeRect(644, 320, 688, 342))) {
                config_.Apply([](UiConfig& value) { value.espHitboxes = !value.espHitboxes; });
            } else if (InRect(x, y, MakeRect(644, 370, 688, 392))) {
                config_.Apply([](UiConfig& value) { value.espWeapons = !value.espWeapons; });
            } else if (InRect(x, y, MakeRect(644, 420, 688, 442))) {
                config_.Apply([](UiConfig& value) { value.espState = !value.espState; });
            } else if (InRect(x, y, MakeRect(644, 470, 688, 492))) {
                config_.Apply([](UiConfig& value) { value.espLines = !value.espLines; });
            } else if (InRect(x, y, MakeRect(644, 520, 688, 542))) {
                config_.Apply([](UiConfig& value) { value.espRadar = !value.espRadar; });
            }
            break;
        case PanelPage::Settings:
            if (InRect(x, y, MakeRect(238, 150, 408, 222))) selectedSlot_ = 0;
            else if (InRect(x, y, MakeRect(428, 150, 598, 222))) selectedSlot_ = 1;
            else if (InRect(x, y, MakeRect(618, 150, 788, 222))) selectedSlot_ = 2;
            else if (InRect(x, y, MakeRect(238, 239, 450, 282))) config_.SaveSlot(selectedSlot_);
            else if (InRect(x, y, MakeRect(465, 239, 695, 282))) config_.LoadSlot(selectedSlot_);
            else if (InRect(x, y, MakeRect(710, 239, 940, 282))) config_.ResetCurrent();
            else if (InRect(x, y, MakeRect(644, 391, 688, 413))) {
                config_.Apply([](UiConfig& value) { value.streamerMode = !value.streamerMode; });
            }
            // Refresh Schema button — direct call to resolver
            else if (InRect(x, y, MakeRect(760, 490, 940, 520))) {
                schema::Resolver::Instance().RequestRefresh();
            }
            break;
    }
    InvalidateRect(window_, nullptr, FALSE);
}

void NeonPanel::Pump() {
    MSG message{};
    while (PeekMessageA(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }

    if (visible_ && window_ && gameWindow_ && IsWindow(gameWindow_)) {
        RECT client{};
        GetClientRect(gameWindow_, &client);
        const int x = std::max(12, static_cast<int>(client.right) - kWindowWidth - 18);
        const int y = 18;
        SetWindowPos(window_, HWND_TOPMOST, x, y, kWindowWidth, kWindowHeight,
                     SWP_NOACTIVATE | SWP_SHOWWINDOW);
        InvalidateRect(window_, nullptr, FALSE);
    }
}

LRESULT CALLBACK NeonPanel::WindowProc(HWND window, UINT message,
                                       WPARAM wParam, LPARAM lParam) {
    auto* panel = reinterpret_cast<NeonPanel*>(GetWindowLongPtrA(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        auto* create = reinterpret_cast<CREATESTRUCTA*>(lParam);
        panel = static_cast<NeonPanel*>(create->lpCreateParams);
        SetWindowLongPtrA(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(panel));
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
        const int x = static_cast<short>(LOWORD(lParam));
        const int y = static_cast<short>(HIWORD(lParam));
        panel->HandleClick(x, y);
        return 0;
    }
    if (message == WM_ERASEBKGND) return 1;
    return DefWindowProcA(window, message, wParam, lParam);
}

void NeonPanel::Paint(HDC dc, const RECT& rect) {
    RuntimeSnapshot snapshot;
    DecisionState decision;
    {
        std::lock_guard lock(stateMutex_);
        snapshot = snapshot_;
        decision = decision_;
    }
    const UiConfig config = Config();
    const auto schemaUi = CurrentSchemaUi();
    const auto schemaVis = SchemaStatusVisual(schemaUi.status);

    Fill(dc, rect, kTransparent);
    RECT body = MakeRect(0, 0, rect.right, rect.bottom);
    Fill(dc, body, kBackground);
    RECT side = MakeRect(0, 0, kSidebarWidth, rect.bottom);
    Fill(dc, side, kSidebar);
    Stroke(dc, MakeRect(kSidebarWidth, 0, kSidebarWidth + 1, rect.bottom), kBorder);

    HFONT font = CreateFontA(15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             ANSI_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             DEFAULT_PITCH, "Segoe UI");
    HGDIOBJ oldFont = SelectObject(dc, font);

    DrawTextLine(dc, 24, 24, kText, "XPE BOT");
    DrawTextLine(dc, 24, 47, kAmberBright, "INTERNAL CONTROL");
    DrawTextLine(dc, 24, 68, kFaint, "runtime-safe interface");

    const PanelPage pages[] = { PanelPage::Dashboard, PanelPage::Playstyles,
                                PanelPage::Combat, PanelPage::Visuals,
                                PanelPage::Settings };
    const char* names[] = { "Dashboard", "Playstyles & AI", "Combat / Offstage",
                            "ESP / Visuals", "Settings / Slots" };
    const char* marks[] = { "01", "02", "03", "04", "05" };
    for (int i = 0; i < 5; ++i) {
        const int y = 94 + i * 50;
        const bool active = page_ == pages[i];
        if (active) RoundCard(dc, MakeRect(16, y, 178, y + 42), RGB(54, 40, 12), kAmberDim);
        DrawTextLine(dc, 28, y + 13, active ? kAmberBright : kFaint, marks[i]);
        DrawTextLine(dc, 61, y + 13, active ? kText : kMuted, names[i]);
    }

    // Footer: hotkey reference
    DrawTextLine(dc, 24, rect.bottom - 106, kFaint, "F1  automation");
    DrawTextLine(dc, 24, rect.bottom - 83, kFaint, "F2  visuals");
    DrawTextLine(dc, 24, rect.bottom - 60, kFaint, "F4  refresh schema");
    DrawTextLine(dc, 24, rect.bottom - 37, kRed, "END  panic / kill");

    RECT header = MakeRect(kSidebarWidth + 1, 0, rect.right, 78);
    Fill(dc, header, RGB(11, 12, 17));
    DrawTextLine(dc, kSidebarWidth + 30, 20, kText, PageName(page_));
    DrawTextLine(dc, kSidebarWidth + 30, 44, kMuted, PageSubtitle(page_));

    const COLORREF stateColor = snapshot.processSafe ? kGreen : kYellow;
    DrawTextLine(dc, rect.right - 252, 16, stateColor,
                 snapshot.processSafe ? "● INTERNAL ONLINE" : "● WAITING FOR TARGET");
    DrawTextLine(dc, rect.right - 252, 38, kFaint,
                 snapshot.gameFocused ? "focus: game" : "focus: safe hold");
    {
        char schemaLine[64]{};
        std::snprintf(schemaLine, sizeof(schemaLine), "schema: %s", schemaVis.label);
        DrawTextLine(dc, rect.right - 252, 58, schemaVis.color, schemaLine);
    }

    RECT content = MakeRect(kSidebarWidth + 30, 94, rect.right - 28, rect.bottom - 26);
    switch (page_) {
        case PanelPage::Dashboard: PaintDashboard(dc, content, config); break;
        case PanelPage::Playstyles: PaintPlaystyles(dc, content, config); break;
        case PanelPage::Combat: PaintCombat(dc, content, config); break;
        case PanelPage::Visuals: PaintVisuals(dc, content, config); break;
        case PanelPage::Settings: PaintSettings(dc, content, config); break;
    }

    SelectObject(dc, oldFont);
    DeleteObject(font);
}

void NeonPanel::PaintDashboard(HDC dc, const RECT& content, const UiConfig& config) {
    RuntimeSnapshot snapshot;
    DecisionState decision;
    {
        std::lock_guard lock(stateMutex_);
        snapshot = snapshot_;
        decision = decision_;
    }
    const auto schemaUi = CurrentSchemaUi();
    const auto schemaVis = SchemaStatusVisual(schemaUi.status);

    const int left = content.left;
    const int top = content.top;
    RECT status = MakeRect(left, top, left + 360, top + 218);
    RECT control = MakeRect(left + 380, top, content.right, top + 218);
    RoundCard(dc, status, kCard);
    RoundCard(dc, control, kCard);

    DrawSectionLabel(dc, left + 18, top + 18, "RUNTIME STATUS", "read-only health and chain state");
    char line[180]{};
    std::snprintf(line, sizeof(line), "DLL state     %s",
                  snapshot.processSafe ? "loaded / process safe" : "waiting for process");
    DrawTextLine(dc, left + 18, top + 58, kText, line);
    std::snprintf(line, sizeof(line), "Entity list   %s", snapshot.entityList.status.c_str());
    DrawTextLine(dc, left + 18, top + 80, snapshot.entityList.status == "entity-list-valid" ? kGreen : kYellow, line);
    std::snprintf(line, sizeof(line), "Actors        %zu", snapshot.actors.size());
    DrawTextLine(dc, left + 18, top + 102, kText, line);
    std::snprintf(line, sizeof(line), "Pair          local %s / enemy %s",
                  snapshot.haveYou ? "OK" : "WAIT",
                  snapshot.haveEnemy ? "OK" : "WAIT");
    DrawTextLine(dc, left + 18, top + 124, snapshot.runtimeConfirmed ? kGreen : kYellow, line);
    std::snprintf(line, sizeof(line), "Camera        %s", snapshot.cameraStatus.c_str());
    DrawTextLine(dc, left + 18, top + 146, snapshot.cameraValid ? kGreen : kYellow, line);
    std::snprintf(line, sizeof(line), "Decision      %s", decision.label.c_str());
    DrawTextLine(dc, left + 18, top + 168, kMuted, line);
    std::snprintf(line, sizeof(line), "Schema        %s",
                  schemaVis.label);
    DrawTextLine(dc, left + 18, top + 190, schemaVis.color, line);

    DrawSectionLabel(dc, left + 398, top + 18, "QUICK CONTROL", "every input path is separately gated");
    DrawTextLine(dc, left + 398, top + 72, kText, "Auto Play / IA");
    DrawTextLine(dc, left + 398, top + 92, kMuted, "F1 toggles; no input until runtime is conclusive");
    DrawToggle(dc, content.right - 62, top + 70, config.autoPlayEnabled, true);
    DrawTextLine(dc, left + 398, top + 128, kText, "ESP / diagnostics");
    DrawTextLine(dc, left + 398, top + 148, kMuted, "F2 toggles read-only visual status");
    DrawToggle(dc, content.right - 62, top + 126, config.espEnabled);
    std::snprintf(line, sizeof(line), "style %s   context %s",
                  PlaystyleName(decision.playstyle),
                  DecisionContextName(decision.context));
    DrawTextLine(dc, left + 398, top + 178, kAmberBright, line);
    std::snprintf(line, sizeof(line), "combat %s  %s",
                  decision.combatAction.c_str(),
                  decision.combatInputReady ? "input-ready" : "telemetry-only");
    DrawTextLine(dc, left + 398, top + 200, kYellow, line);

    RECT you = MakeRect(left, top + 240, left + 360, top + 452);
    RECT enemy = MakeRect(left + 380, top + 240, content.right, top + 452);
    DrawActorCard(dc, you, "LOCAL PLAYER", snapshot.you, snapshot.haveYou, kGreen);
    DrawActorCard(dc, enemy, "OPPONENT", snapshot.enemy, snapshot.haveEnemy, kRed);
}

void NeonPanel::PaintPlaystyles(HDC dc, const RECT& content, const UiConfig& config) {
    RuntimeSnapshot snapshot;
    DecisionState decision;
    {
        std::lock_guard lock(stateMutex_);
        snapshot = snapshot_;
        decision = decision_;
    }
    (void)snapshot;

    const int left = content.left;
    const int top = content.top;
    RECT profile = MakeRect(left, top, content.right, top + 120);
    RoundCard(dc, profile, kCard);
    DrawSectionLabel(dc, left + 18, top + 16, "PLAYSTYLE PROFILE", "select a policy; decisions remain fail-closed");
    DrawChip(dc, left + 18, top + 56, 150, "Passive", config.playstyle == Playstyle::Passive);
    DrawChip(dc, left + 180, top + 56, 150, "Balanced", config.playstyle == Playstyle::Balanced);
    DrawChip(dc, left + 342, top + 56, 150, "Aggressive", config.playstyle == Playstyle::Aggressive);
    DrawChip(dc, left + 504, top + 56, 150, "Custom", config.playstyle == Playstyle::Custom);

    RECT params = MakeRect(left, top + 142, left + 500, top + 450);
    RECT context = MakeRect(left + 520, top + 142, content.right, top + 450);
    RoundCard(dc, params, kCard);
    RoundCard(dc, context, kCard);
    DrawSectionLabel(dc, left + 18, top + 160, "AI PARAMETERS", "these tune policy metadata, not unknown memory");
    DrawTextLine(dc, left + 18, top + 210, kText, "Spacing / defensive distance");
    DrawSlider(dc, left + 260, top + 203, 260, config.spacing);
    char value[32]{};
    std::snprintf(value, sizeof(value), "%d", config.spacing);
    DrawTextLine(dc, left + 530, top + 205, kAmberBright, value);
    DrawTextLine(dc, left + 18, top + 265, kText, "Reaction probability");
    DrawSlider(dc, left + 260, top + 258, 260, config.reactionProbability);
    std::snprintf(value, sizeof(value), "%d%%", config.reactionProbability);
    DrawTextLine(dc, left + 530, top + 260, kAmberBright, value);
    DrawTextLine(dc, left + 18, top + 320, kText, "Weapon pickup priority");
    DrawSlider(dc, left + 260, top + 313, 260, config.pickupPriority);
    std::snprintf(value, sizeof(value), "%d%%", config.pickupPriority);
    DrawTextLine(dc, left + 530, top + 315, kAmberBright, value);
    DrawTextLine(dc, left + 18, top + 375, kText, "Anti-pattern variability");
    DrawSlider(dc, left + 260, top + 368, 260, config.antiPattern);
    std::snprintf(value, sizeof(value), "%d%%", config.antiPattern);
    DrawTextLine(dc, left + 530, top + 370, kAmberBright, value);

    DrawSectionLabel(dc, left + 540, top + 160, "CONTEXT READ", "runtime-derived state only");
    DrawChip(dc, left + 540, top + 208, 120, "Neutral", decision.context == DecisionContext::Neutral);
    DrawChip(dc, left + 670, top + 208, 135, "Advantage", decision.context == DecisionContext::Advantage);
    DrawChip(dc, left + 815, top + 208, 135, "Disadvantage", decision.context == DecisionContext::Disadvantage);
    DrawChip(dc, left + 540, top + 252, 120, "Punish", decision.context == DecisionContext::Punish);
    DrawTextLine(dc, left + 540, top + 310, kText, decision.label.c_str());
    std::string combatLine = std::string("combat ") + decision.combatAction +
                              " / " + decision.combatReason;
    DrawTextLine(dc, left + 540, top + 334, kYellow, combatLine.c_str());
    DrawTextLine(dc, left + 540, top + 370, kYellow,
                 "Observe-only: PowerID and camera are not promoted from Entity bytes.");
    DrawTextLine(dc, left + 540, top + 382, kMuted,
                 "Passive: spacing and reaction. Balanced: neutral defaults.");
}

void NeonPanel::PaintCombat(HDC dc, const RECT& content, const UiConfig& config) {
    const int left = content.left;
    const int top = content.top;
    RECT policy = MakeRect(left, top, left + 500, top + 430);
    RECT data = MakeRect(left + 520, top, content.right, top + 430);
    RoundCard(dc, policy, kCard);
    RoundCard(dc, data, kCard);
    DrawSectionLabel(dc, left + 18, top + 18, "COMBAT / COUNTER", "policy switches are inert until runtime and input gates pass");
    DrawRow(dc, left + 18, top + 76, 450, "Auto Counter / Punish",
            "react to validated attack-state windows", config.autoCounter);
    DrawRow(dc, left + 18, top + 126, 450, "Auto Dodge",
            "defensive response with focus and PID checks", config.autoDodge);
    DrawRow(dc, left + 18, top + 176, 450, "Recovery Assist",
            "manage jumps, dash and recovery options", config.recoveryAssist);
    DrawRow(dc, left + 18, top + 226, 450, "Edge Guard",
            "return-safe policy before offstage pursuit", config.edgeGuard);
    DrawRow(dc, left + 18, top + 276, 450, "Weapon Pickup",
            "pickup priority is policy-only until entities validate", config.weaponPickup);
    DrawTextLine(dc, left + 18, top + 348, kYellow,
                 "Attack tables are data; they do not prove a live PowerID.");
    DrawTextLine(dc, left + 18, top + 374, kMuted,
                 "No memory writes, hooks or speculative hitboxes are used here.");

    DrawSectionLabel(dc, left + 540, top + 18, "COMBAT TELEMETRY", "current actor fields and confidence");
    RuntimeSnapshot snapshot;
    DecisionState decision;
    {
        std::lock_guard lock(stateMutex_);
        snapshot = snapshot_;
        decision = decision_;
    }
    char line[180]{};
    std::snprintf(line, sizeof(line), "local attack state  %s",
                  snapshot.haveYou && snapshot.you.attackingKnown
                      ? (snapshot.you.attacking ? "attacking" : "idle") : "n/a");
    DrawTextLine(dc, left + 540, top + 76, kText, line);
    std::snprintf(line, sizeof(line), "enemy attack state  %s",
                  snapshot.haveEnemy && snapshot.enemy.attackingKnown
                      ? (snapshot.enemy.attacking ? "attacking" : "idle") : "n/a");
    DrawTextLine(dc, left + 540, top + 102, kText, line);
    std::snprintf(line, sizeof(line), "local stun  %s  / enemy stun  %s",
                  snapshot.haveYou && snapshot.you.stunKnown ? "known" : "n/a",
                  snapshot.haveEnemy && snapshot.enemy.stunKnown ? "known" : "n/a");
    DrawTextLine(dc, left + 540, top + 128, kMuted, line);
    // PowerID indicator
    std::snprintf(line, sizeof(line), "enemy attackId %d (%s)",
                  snapshot.enemy.attackId,
                  snapshot.enemy.attackIdKnown ? "confirmed" : "unconfirmed");
    DrawTextLine(dc, left + 540, top + 154,
                 snapshot.enemy.attackIdKnown ? kGreen : kFaint, line);
    DrawTextLine(dc, left + 540, top + 180, kBlue,
                 "Dodge/recovery route: waiting for validated runtime state.");
    DrawTextLine(dc, left + 540, top + 202, kMuted, snapshot.stageStatus.c_str());
    DrawTextLine(dc, left + 540, top + 232, kYellow, decision.combatReason.c_str());
    std::snprintf(line, sizeof(line), "combo %s  /  GC %s  /  counter %s",
                  decision.comboEligible ? "eligible" : "hold",
                  decision.gravityCancelEligible ? "eligible" : "hold",
                  decision.counterEligible ? "eligible" : "hold");
    DrawTextLine(dc, left + 540, top + 254, kText, line);
    std::snprintf(line, sizeof(line), "offstage %s  /  input %s",
                  decision.offstageEligible ? "eligible" : "hold",
                  decision.combatInputReady ? "ready" : "blocked");
    DrawTextLine(dc, left + 540, top + 280, kMuted, line);
    DrawTextLine(dc, left + 540, top + 310, kMuted,
                 "The panel exposes intent without authorizing unsafe input.");
}

void NeonPanel::PaintVisuals(HDC dc, const RECT& content, const UiConfig& config) {
    RuntimeSnapshot snapshot;
    {
        std::lock_guard lock(stateMutex_);
        snapshot = snapshot_;
    }
    const int left = content.left;
    const int top = content.top;
    RECT features = MakeRect(left, top, left + 500, top + 470);
    RECT diagnostic = MakeRect(left + 520, top, content.right, top + 470);
    RoundCard(dc, features, kCard);
    RoundCard(dc, diagnostic, kCard);
    DrawSectionLabel(dc, left + 18, top + 18, "ESP FEATURES", "all readings are gated by camera/runtime confidence");
    DrawRow(dc, left + 18, top + 74, 450, "Players / entities",
            "validated actor positions only", config.espPlayers);
    DrawRow(dc, left + 18, top + 124, 450, "Boxes / outlines",
            "disabled automatically without a camera transform", config.espBoxes || config.espOutlines,
            !snapshot.cameraValid);
    DrawRow(dc, left + 18, top + 174, 450, "Attack hitboxes",
            "frame table is data-only until source is confirmed", config.espHitboxes,
            !snapshot.cameraValid);
    DrawRow(dc, left + 18, top + 224, 450, "Weapons",
            "current weapon path must validate", config.espWeapons);
    DrawRow(dc, left + 18, top + 274, 450, "State / health",
            "damage, stun, dash and airborne when known", config.espState);
    DrawRow(dc, left + 18, top + 324, 450, "Lines to enemies",
            "requires valid projection", config.espLines,
            !snapshot.cameraValid);
    DrawRow(dc, left + 18, top + 374, 450, "Radar / mini-map",
            "no heuristic camera projection", config.espRadar,
            !snapshot.cameraValid);

    DrawSectionLabel(dc, left + 540, top + 18, "VISUAL DIAGNOSTICS", "safe display when projection is unavailable");
    const COLORREF warningColor = snapshot.cameraValid ? kGreen : kYellow;
    DrawTextLine(dc, left + 540, top + 76, warningColor,
                 snapshot.cameraValid ? "CAMERA VALIDATED" : "CAMERA NOT VALIDATED");
    DrawTextLine(dc, left + 540, top + 108, kText, snapshot.cameraStatus.c_str());
    DrawTextLine(dc, left + 540, top + 160, kMuted,
                 "No boxes, hitboxes, lines or radar are drawn from guessed transforms.");
    DrawTextLine(dc, left + 540, top + 202, kMuted,
                 "F3 writes chain/vector state and confidence to the local CSV.");
    char line[160]{};
    std::snprintf(line, sizeof(line), "DisplayCache  Entity +0x4C8  Y +0x140  X +0x148");
    DrawTextLine(dc, left + 540, top + 260, kAmberBright, line);
    DrawTextLine(dc, left + 540, top + 294, kAmberBright,
                 "Vector probes   +0x38 data / +0x48 length");
    std::snprintf(line, sizeof(line), "chain %s   vector %s   entries %u",
                  snapshot.entityList.chainOwner && snapshot.entityList.chainFinal ? "resolved" : "missing",
                  snapshot.entityList.header && snapshot.entityList.entries
                      ? snapshot.entityList.layout.c_str() : "missing",
                  snapshot.entityList.validEntries);
    DrawTextLine(dc, left + 540, top + 350, kText, line);
}

void NeonPanel::PaintSettings(HDC dc, const RECT& content, const UiConfig& config) {
    RuntimeSnapshot snapshot;
    {
        std::lock_guard lock(stateMutex_);
        snapshot = snapshot_;
    }

    const int left = content.left;
    const int top = content.top;
    RECT slots = MakeRect(left, top, content.right, top + 205);
    RECT general = MakeRect(left, top + 225, left + 500, top + 470);
    RECT offsets = MakeRect(left + 520, top + 225, content.right, top + 470);
    RoundCard(dc, slots, kCard);
    RoundCard(dc, general, kCard);
    RoundCard(dc, offsets, kCard);

    DrawSectionLabel(dc, left + 18, top + 18, "CONFIG SLOTS", "save, load or reset a visual/decision profile");
    for (std::size_t i = 0; i < ConfigStore::SlotCount; ++i) {
        const int x = left + 18 + static_cast<int>(i) * 190;
        const bool selected = selectedSlot_ == i;
        const bool used = config_.SlotUsed(i);
        RoundCard(dc, MakeRect(x, top + 56, x + 170, top + 128),
                  selected ? RGB(58, 43, 10) : kCardRaised,
                  selected ? kAmberDim : kBorder);
        char title[32]{};
        std::snprintf(title, sizeof(title), "Slot %zu", i + 1);
        DrawTextLine(dc, x + 16, top + 72, selected ? kAmberBright : kText, title);
        DrawTextLine(dc, x + 16, top + 98, used ? kGreen : kMuted,
                     used ? "saved profile" : "empty");
    }
    RoundCard(dc, MakeRect(left + 18, top + 145, left + 230, top + 188), RGB(58, 43, 10), kAmberDim);
    RoundCard(dc, MakeRect(left + 245, top + 145, left + 475, top + 188), kCardRaised);
    RoundCard(dc, MakeRect(left + 490, top + 145, left + 720, top + 188), RGB(55, 24, 26), kRed);
    DrawTextLine(dc, left + 38, top + 159, kAmberBright, "Save Current Slot");
    DrawTextLine(dc, left + 270, top + 159, kText, "Load Slot");
    DrawTextLine(dc, left + 515, top + 159, kRed, "Reset to Defaults");

    DrawSectionLabel(dc, left + 18, top + 243, "GENERAL", "menu safety and ownership boundaries");
    DrawRow(dc, left + 18, top + 295, 450, "Streamer Mode",
            "hide the panel while capture is active", config.streamerMode);
    DrawTextLine(dc, left + 18, top + 354, kText, "Menu hotkey     INSERT");
    DrawTextLine(dc, left + 18, top + 380, kText, "Panic hotkey    END");
    DrawTextLine(dc, left + 18, top + 424, kMuted,
                 "Panel is standalone; no external loader required.");

    // --- OFFSETS / SCHEMA section (rewritten) ---
    DrawSectionLabel(dc, left + 540, top + 243, "OFFSETS / SCHEMA",
                     "live schema status for safe input gating");

    const auto schemaUi = CurrentSchemaUi();
    const auto schemaVis = SchemaStatusVisual(schemaUi.status);
    const bool busy = SchemaBusy();

    char line[180]{};

    // Status dot + label
    std::snprintf(line, sizeof(line), "● %s", schemaVis.label);
    DrawTextLine(dc, left + 540, top + 294, schemaVis.color, line);

    // Counts
    std::snprintf(line, sizeof(line), "%zu classes · %zu fields",
                  schemaUi.classesResolved, schemaUi.fieldsResolved);
    DrawTextLine(dc, left + 540, top + 318, kText, line);

    // Critical offsets verification
    if (schemaUi.verification.totalCritical > 0) {
        std::snprintf(line, sizeof(line), "Critical %d/%d",
                      schemaUi.verification.matchedCritical,
                      schemaUi.verification.totalCritical);
        const bool ok = schemaUi.verification.matchedCritical * 100 >=
                        schemaUi.verification.totalCritical * 80;
        DrawTextLine(dc, left + 540, top + 342, ok ? kGreen : kYellow, line);
    } else {
        DrawTextLine(dc, left + 540, top + 342, kMuted, "Critical —");
    }

    // Last refresh
    if (schemaUi.lastRefreshMs > 0) {
        const auto now = static_cast<std::uint64_t>(GetTickCount64());
        const auto ageSec = (now - schemaUi.lastRefreshMs) / 1000;
        std::snprintf(line, sizeof(line), "Refreshed %llus ago (%llums)",
                     static_cast<unsigned long long>(ageSec),
                     static_cast<unsigned long long>(schemaUi.refreshDurationMs));
        DrawTextLine(dc, left + 540, top + 366, kMuted, line);
    } else {
        DrawTextLine(dc, left + 540, top + 366, kMuted, "Never refreshed");
    }

    // Refresh button
    RECT refreshBtn = MakeRect(left + 540, top + 396, left + 720, top + 426);
    const bool canRefresh = !busy;
    DrawButtonCentered(
        dc, refreshBtn,
        canRefresh ? RGB(58, 43, 10) : kCardRaised,
        canRefresh ? kAmberDim : kBorder,
        canRefresh ? kAmberBright : kMuted,
        busy ? "SCANNING..." : "REFRESH SCHEMA");

    // Hint / drift indicator
    const bool hasDrift = snapshot.offsetsDriftDetected || snapshot.staticRootLikelyStale;
    if (hasDrift) {
        DrawTextLine(dc, left + 540, top + 442, kRed,
                     "⚠ offsets drift — fail-closed active");
    } else {
        DrawTextLine(dc, left + 540, top + 442, kMuted,
                     "Click button or press F4. Reader runs @16ms.");
    }
}

}  // namespace xpe::internal
