#pragma once

#include <Windows.h>

#include <string>

namespace xpe::loader {

enum class LoaderPanelPage {
    Overview,
    Target,
    Safety,
    About,
};

struct LoaderPanelState {
    std::wstring targetName = L"not found";
    std::wstring pid = L"—";
    std::wstring dllPath = L"—";
    std::wstring status = L"starting";
    std::wstring detail = L"waiting for loader state";
    bool targetFound = false;
    bool validated = false;
    bool loaded = false;
    bool targetAlive = false;
    bool rpcConnected = false;
};

class LoaderPanel final {
public:
    bool Create(HINSTANCE instance);
    void Destroy();
    bool Pump();
    void SetState(const LoaderPanelState& state);

private:
    static constexpr int kWindowWidth = 1040;
    static constexpr int kWindowHeight = 720;
    static constexpr int kSidebarWidth = 190;

    static LRESULT CALLBACK WindowProc(HWND window, UINT message,
                                       WPARAM wParam, LPARAM lParam);
    void HandleClick(int x, int y);
    void Paint(HDC dc, const RECT& rect);
    void PaintOverview(HDC dc, const RECT& content);
    void PaintTarget(HDC dc, const RECT& content);
    void PaintSafety(HDC dc, const RECT& content);
    void PaintAbout(HDC dc, const RECT& content);
    void CenterWindow();

    HINSTANCE instance_ = nullptr;
    HWND window_ = nullptr;
    bool classRegistered_ = false;
    bool closeRequested_ = false;
    LoaderPanelPage page_ = LoaderPanelPage::Overview;
    LoaderPanelState state_{};
};

}  // namespace xpe::loader
