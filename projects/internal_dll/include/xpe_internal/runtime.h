#pragma once

#include "actor.h"
#include "diagnostics.h"
#include "decision_engine.h"
#include "entity_reader.h"
#include "input_emitter.h"
#include "input_guard.h"
#include "neon_panel.h"

#include <Windows.h>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace xpe::internal {

class Runtime final {
public:
    static Runtime& Instance();

    void Start(HMODULE module);
    void RequestStop(bool unloadModule);
    void OnProcessDetach(bool processTerminating);
    void WaitForStop();
    void JoinWorkers();

    bool BotEnabled() const noexcept;
    bool Started() const noexcept;
    bool ShouldSelfUnload() const noexcept;
    void SetBotEnabled(bool enabled) noexcept;

    void SetKeyBindings(const KeyBindings& bindings) noexcept;
    KeyBindings GetKeyBindings() const noexcept;

private:
    void ReaderLoop();
    void PanelLoop();
    void Publish(const RuntimeSnapshot& snapshot, const DecisionState& decision);

    HMODULE module_ = nullptr;
    HWND gameWindow_ = nullptr;
    std::atomic_bool started_{false};
    std::atomic_bool stopRequested_{false};
    std::atomic_bool unloadModule_{false};
    std::atomic_bool processTerminating_{false};
    std::atomic_bool botEnabled_{false};
    std::atomic_bool espEnabled_{true};
    std::mutex snapshotMutex_;
    RuntimeSnapshot snapshot_{};
    DecisionState decision_{};
    std::condition_variable stopCv_;
    std::mutex stopMutex_;
    std::thread readerThread_;
    std::thread panelThread_;
    EntityReader reader_{};
    DecisionEngine decisionEngine_{};
    InputGuard inputGuard_{};
    InputEmitter inputEmitter_{};
    KeyBindings keyBindings_{};
    Diagnostics diagnostics_{};
    NeonPanel panel_{};
};

}  // namespace xpe::internal
