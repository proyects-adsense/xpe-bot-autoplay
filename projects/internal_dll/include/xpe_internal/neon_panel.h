#pragma once

#include "actor.h"
#include "config_store.h"
#include "ui_model.h"

#include <Windows.h>
#include <mutex>

namespace xpe::internal {

enum class PanelAction {
    None,
    TogglePanel,
    ConfirmOffsets,
    RefreshSchema,      // <-- NUEVO
    Panic,
    RequestUnload,
};

class NeonPanel final {
public:
    bool Create(HINSTANCE instance, HWND gameWindow);
    void Destroy();
    void Pump();
    PanelAction PollHotkeys();
    void SetState(const RuntimeSnapshot& snapshot, const DecisionState& decision);

    UiConfig Config() const;
    void DisableAutomation();
    bool Visible() const noexcept;
    void Toggle();

private:
    static LRESULT CALLBACK WindowProc(HWND, UINT, WPARAM, LPARAM);
    void HandleClick(int x, int y);
    void Paint(HDC dc, const RECT& rect);
    void PaintDashboard(HDC dc, const RECT& content, const UiConfig& config);
    void PaintPlaystyles(HDC dc, const RECT& content, const UiConfig& config);
    void PaintCombat(HDC dc, const RECT& content, const UiConfig& config);
    void PaintVisuals(HDC dc, const RECT& content, const UiConfig& config);
    void PaintSettings(HDC dc, const RECT& content, const UiConfig& config);
    // <-- NUEVO: sección de offsets dentro de Settings
    void PaintOffsetsSection(HDC dc, const RECT& content,
                             const SchemaStatus& schema);

    HINSTANCE instance_ = nullptr;
    HWND gameWindow_ = nullptr;
    HWND window_ = nullptr;
    bool classRegistered_ = false;
    bool visible_ = false;
    bool insertDown_ = false;
    bool f1Down_ = false;
    bool f2Down_ = false;
    bool f3Down_ = false;
    bool f10Down_ = false;
    bool panicDown_ = false;
    PanelPage page_ = PanelPage::Dashboard;
    std::size_t selectedSlot_ = 0;
    RuntimeSnapshot snapshot_{};
    DecisionState decision_{};
    ConfigStore config_{};
    mutable std::mutex stateMutex_;
    PanelAction pendingAction_ = PanelAction::None;  // <-- NUEVO: acción diferida
};

}  // namespace xpe::internal
