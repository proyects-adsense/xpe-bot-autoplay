#include "xpe_internal/runtime.h"
#include "xpe_internal/schema_resolver.h"

#include <Windows.h>
#include <chrono>

namespace xpe::internal {
namespace {

HWND FindCurrentProcessWindow() {
    struct Context { DWORD pid; HWND window; }
        context{ GetCurrentProcessId(), nullptr };
    EnumWindows([](HWND window, LPARAM parameter) -> BOOL {
        auto* context = reinterpret_cast<Context*>(parameter);
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        if (pid == context->pid && IsWindowVisible(window) &&
            GetWindow(window, GW_OWNER) == nullptr) {
            context->window = window;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&context));
    return context.window;
}

bool IsGameFocused(HWND gameWindow) {
    return gameWindow && IsWindow(gameWindow) &&
           GetForegroundWindow() == gameWindow;
}

}  // namespace

Runtime& Runtime::Instance() {
    static Runtime runtime;
    return runtime;
}

void Runtime::Start(HMODULE module) {
    bool expected = false;
    if (!started_.compare_exchange_strong(expected, true)) return;

    module_ = module;
    gameWindow_ = FindCurrentProcessWindow();
    stopRequested_.store(false);
    unloadModule_.store(false);
    processTerminating_.store(false);
    botEnabled_.store(false);
    espEnabled_.store(true);
    diagnostics_.Start();

    schema::Resolver::Instance().RequestRefresh();

    try {
        readerThread_ = std::thread(&Runtime::ReaderLoop, this);
        panelThread_ = std::thread(&Runtime::PanelLoop, this);
    } catch (...) {
        RequestStop(false);
        JoinWorkers();
    }
}

void Runtime::RequestStop(bool unloadModule) {
    if (unloadModule) unloadModule_.store(true);
    panel_.DisableAutomation();
    botEnabled_.store(false);
    stopRequested_.store(true);
    inputEmitter_.ResetDirection(inputGuard_);
    inputGuard_.ReleaseAll();
    stopCv_.notify_all();
}

void Runtime::OnProcessDetach(bool processTerminating) {
    processTerminating_.store(processTerminating);
    botEnabled_.store(false);
    stopRequested_.store(true);
    stopCv_.notify_all();
}

void Runtime::WaitForStop() {
    std::unique_lock lock(stopMutex_);
    stopCv_.wait(lock, [this] { return stopRequested_.load(); });
}

void Runtime::JoinWorkers() {
    schema::Resolver::Instance().Shutdown();
    if (readerThread_.joinable()) readerThread_.join();
    if (panelThread_.joinable()) panelThread_.join();
    inputEmitter_.ResetDirection(inputGuard_);
    inputGuard_.ReleaseAll();
    diagnostics_.Stop();
    started_.store(false);
}

bool Runtime::BotEnabled() const noexcept {
    return botEnabled_.load();
}

bool Runtime::Started() const noexcept {
    return started_.load();
}

bool Runtime::ShouldSelfUnload() const noexcept {
    return unloadModule_.load() && !processTerminating_.load();
}

void Runtime::SetBotEnabled(bool enabled) noexcept {
    botEnabled_.store(enabled);
    if (!enabled) {
        inputEmitter_.ResetDirection(inputGuard_);
        inputGuard_.ReleaseAll();
    }
}

void Runtime::SetKeyBindings(const KeyBindings& bindings) noexcept {
    keyBindings_ = bindings;
}

KeyBindings Runtime::GetKeyBindings() const noexcept {
    return keyBindings_;
}

void Runtime::Publish(const RuntimeSnapshot& snapshot,
                      const DecisionState& decision) {
    std::lock_guard lock(snapshotMutex_);
    snapshot_ = snapshot;
    decision_ = decision;
}

void Runtime::ReaderLoop() {
    std::uint64_t sequence = 0;
    while (!stopRequested_.load()) {
        RuntimeSnapshot snapshot = reader_.Read();
        snapshot.sequence = ++sequence;
        snapshot.timestampMs = static_cast<std::uint64_t>(GetTickCount64());
        snapshot.gameFocused = IsGameFocused(gameWindow_);
        snapshot.processSafe = gameWindow_ && IsWindow(gameWindow_);

        const UiConfig config = panel_.Config();
        botEnabled_.store(config.autoPlayEnabled);
        espEnabled_.store(config.espEnabled);

        DecisionState decision = decisionEngine_.Evaluate(
            snapshot, config.autoPlayEnabled, config);

        // Fail-closed extendido
        const bool schemaOk = !snapshot.schema.stale;
        const bool noDrift = !snapshot.offsetsDriftDetected &&
                             !snapshot.staticRootLikelyStale;

        const bool authorized = inputGuard_.CanSend(
            gameWindow_, config.autoPlayEnabled, snapshot.haveYou,
            snapshot.haveEnemy, snapshot.processSafe) &&
            snapshot.gameFocused && decision.maySendInput &&
            schemaOk && noDrift;
        inputGuard_.SetAuthorized(authorized);

        // ---- INPUT EMISSION ----
        if (authorized) {
            // Emitir la acción autorizada. InputEmitter valida internamente
            // report.inputReady + actores + categoría.
            inputEmitter_.Emit(gameWindow_, inputGuard_,
                               decision.lastCombat, snapshot, keyBindings_);
        } else {
            // Sin autorización: liberar dirección sostenida + teclas held
            inputEmitter_.ResetDirection(inputGuard_);
            inputGuard_.ReleaseAll();
        }

        Publish(snapshot, decision);
        diagnostics_.Write(snapshot, decision);
        Sleep(16);
    }
    inputEmitter_.ResetDirection(inputGuard_);
    inputGuard_.ReleaseAll();
}

void Runtime::PanelLoop() {
    panel_.Create(reinterpret_cast<HINSTANCE>(module_), gameWindow_);

    while (!stopRequested_.load()) {
        RuntimeSnapshot snapshot;
        DecisionState decision;
        {
            std::lock_guard lock(snapshotMutex_);
            snapshot = snapshot_;
            decision = decision_;
        }
        panel_.SetState(snapshot, decision);

        switch (panel_.PollHotkeys()) {
            case PanelAction::TogglePanel:
                panel_.Toggle();
                break;
            case PanelAction::ConfirmOffsets:
                diagnostics_.Write(snapshot, decision, true);
                break;
            case PanelAction::RefreshSchema:
                schema::Resolver::Instance().RequestRefresh();
                break;
            case PanelAction::Panic:
                SetBotEnabled(false);
                inputEmitter_.ResetDirection(inputGuard_);
                inputGuard_.ReleaseAll();
                if (panel_.Visible()) panel_.Toggle();
                break;
            case PanelAction::RequestUnload:
                SetBotEnabled(false);
                inputEmitter_.ResetDirection(inputGuard_);
                inputGuard_.ReleaseAll();
                RequestStop(true);
                break;
            case PanelAction::None:
                break;
        }

        const UiConfig config = panel_.Config();
        if (botEnabled_.load() != config.autoPlayEnabled) {
            SetBotEnabled(config.autoPlayEnabled);
        }
        espEnabled_.store(config.espEnabled);
        panel_.Pump();
        Sleep(16);
    }

    panel_.Destroy();
    inputEmitter_.ResetDirection(inputGuard_);
    inputGuard_.ReleaseAll();
}

}  // namespace xpe::internal
