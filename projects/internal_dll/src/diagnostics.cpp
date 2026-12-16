#include "xpe_internal/diagnostics.h"

#include <Windows.h>
#include <chrono>
#include <fstream>

namespace xpe::internal {
namespace {

int kModuleMarker = 0;

std::uint64_t NowMs() {
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count());
}

std::string ModuleDirectory() {
    char path[MAX_PATH]{};
    HMODULE module = nullptr;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                       GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCSTR>(&kModuleMarker), &module);
    if (!module || !GetModuleFileNameA(module, path, MAX_PATH)) return ".";
    std::string value(path);
    const std::size_t slash = value.find_last_of("\\/");
    return slash == std::string::npos ? "." : value.substr(0, slash);
}

}  // namespace

void Diagnostics::Start() {
    std::lock_guard lock(mutex_);
    path_ = ModuleDirectory() + "\\xpe_internal_diagnostics.csv";
    std::ofstream log(path_, std::ios::out | std::ios::trunc);
    if (log) {
        log << "ms,sequence,status,chain,vector_layout,scanned,valid_entries,rejected_entries,"
               "count,actors,have_you,have_enemy,decision,combat_action,combat_reason,"
               "proposed_move,may_send_input,combat_data_valid,combat_input_ready,"
               "combo_eligible,combo_reason,gc_eligible,mobility_reason,counter_eligible,"
               "counter_reason,offstage_eligible,offstage_reason,local_present,camera_valid,"
               "camera_status,stage_status,weapon_known\n";
    } else {
        char tempPath[MAX_PATH]{};
        const DWORD length = GetTempPathA(MAX_PATH, tempPath);
        if (length != 0 && length < MAX_PATH) {
            path_ = std::string(tempPath) + "xpe_internal_diagnostics.csv";
            std::ofstream fallback(path_, std::ios::out | std::ios::trunc);
            if (fallback) {
                fallback << "ms,sequence,status,chain,vector_layout,scanned,valid_entries,rejected_entries,"
                            "count,actors,have_you,have_enemy,decision,combat_action,combat_reason,"
                            "proposed_move,may_send_input,combat_data_valid,combat_input_ready,"
                            "combo_eligible,combo_reason,gc_eligible,mobility_reason,counter_eligible,"
                            "counter_reason,offstage_eligible,offstage_reason,local_present,camera_valid,"
                            "camera_status,stage_status,weapon_known\n";
            } else {
                path_.clear();
            }
        } else {
            path_.clear();
        }
    }
    lastWriteMs_ = 0;
}

void Diagnostics::Stop() {
    std::lock_guard lock(mutex_);
    path_.clear();
}

void Diagnostics::Write(const RuntimeSnapshot& snapshot,
                        const DecisionState& decision, bool force) {
    const std::uint64_t now = NowMs();
    std::lock_guard lock(mutex_);
    if (path_.empty() || (!force && now - lastWriteMs_ < 500)) return;

    std::ofstream log(path_, std::ios::out | std::ios::app);
    if (!log) return;
    const EntityListSnapshot& list = snapshot.entityList;
    const bool chainPresent = list.chainOwner != 0 && list.chainFinal != 0;
    const bool vectorPresent = list.header != 0 && list.entries != 0;
    log << now << ',' << snapshot.sequence << ','
        << list.status << ','
        << (chainPresent ? "resolved" : "missing") << ','
        << (vectorPresent ? list.layout : "none") << ','
        << list.scanned << ','
        << list.validEntries << ','
        << list.rejectedEntries << ','
        << list.count << ','
        << snapshot.actors.size() << ','
        << (snapshot.haveYou ? 1 : 0) << ','
        << (snapshot.haveEnemy ? 1 : 0) << ','
        << '"' << decision.label << "\","
        << '"' << decision.combatAction << "\","
        << '"' << decision.combatReason << "\","
        << decision.proposedMoveId << ','
        << (decision.maySendInput ? 1 : 0) << ','
        << (decision.combatDataValid ? 1 : 0) << ','
        << (decision.combatInputReady ? 1 : 0) << ','
        << (decision.comboEligible ? 1 : 0) << ','
        << '"' << decision.comboReason << "\","
        << (decision.gravityCancelEligible ? 1 : 0) << ','
        << '"' << decision.mobilityReason << "\","
        << (decision.counterEligible ? 1 : 0) << ','
        << '"' << decision.counterReason << "\","
        << (decision.offstageEligible ? 1 : 0) << ','
        << '"' << decision.offstageReason << "\","
        << (list.localEntity != 0 ? 1 : 0) << ','
        << (snapshot.cameraValid ? 1 : 0) << ','
        << snapshot.cameraStatus << ','
        << snapshot.stageStatus << ','
        << (snapshot.you.weaponKnown ? 1 : 0) << '\n';
    lastWriteMs_ = now;
}

}  // namespace xpe::internal
