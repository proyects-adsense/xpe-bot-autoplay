#include "xpe_internal/config_store.h"

#include <Windows.h>

#include <fstream>
#include <string>
#include <string_view>

namespace xpe::internal {
namespace {

std::string ConfigPath() {
    char appData[MAX_PATH]{};
    DWORD length = GetEnvironmentVariableA("LOCALAPPDATA", appData, MAX_PATH);
    std::string directory;
    if (length != 0 && length < MAX_PATH) {
        directory = std::string(appData) + "\\XPEBot";
    } else {
        char temp[MAX_PATH]{};
        length = GetTempPathA(MAX_PATH, temp);
        directory = (length != 0 && length < MAX_PATH)
            ? std::string(temp) + "XPEBot"
            : ".";
    }
    CreateDirectoryA(directory.c_str(), nullptr);
    return directory + "\\internal_slots.cfg";
}

bool ParseBool(std::string_view value, bool& output) {
    if (value == "1" || value == "true") {
        output = true;
        return true;
    }
    if (value == "0" || value == "false") {
        output = false;
        return true;
    }
    return false;
}

bool ParseInt(std::string_view value, int& output) {
    try {
        std::size_t used = 0;
        const int parsed = std::stoi(std::string(value), &used);
        if (used != value.size()) return false;
        output = parsed;
        return true;
    } catch (...) {
        return false;
    }
}

int Clamp(int value, int low, int high) {
    return value < low ? low : (value > high ? high : value);
}

void WriteBool(std::ofstream& file, const std::string& key, bool value) {
    file << key << '=' << (value ? 1 : 0) << '\n';
}

void WriteInt(std::ofstream& file, const std::string& key, int value) {
    file << key << '=' << value << '\n';
}

void WriteConfig(std::ofstream& file, const std::string& prefix,
                 const UiConfig& config) {
    WriteBool(file, prefix + ".autoplay", config.autoPlayEnabled);
    WriteBool(file, prefix + ".esp", config.espEnabled);
    WriteBool(file, prefix + ".players", config.espPlayers);
    WriteBool(file, prefix + ".boxes", config.espBoxes);
    WriteBool(file, prefix + ".outlines", config.espOutlines);
    WriteBool(file, prefix + ".hitboxes", config.espHitboxes);
    WriteBool(file, prefix + ".weapons", config.espWeapons);
    WriteBool(file, prefix + ".state", config.espState);
    WriteBool(file, prefix + ".lines", config.espLines);
    WriteBool(file, prefix + ".radar", config.espRadar);
    WriteBool(file, prefix + ".counter", config.autoCounter);
    WriteBool(file, prefix + ".dodge", config.autoDodge);
    WriteBool(file, prefix + ".recovery", config.recoveryAssist);
    WriteBool(file, prefix + ".edgeguard", config.edgeGuard);
    WriteBool(file, prefix + ".pickup", config.weaponPickup);
    WriteBool(file, prefix + ".streamer", config.streamerMode);
    WriteInt(file, prefix + ".playstyle", static_cast<int>(config.playstyle));
    WriteInt(file, prefix + ".spacing", config.spacing);
    WriteInt(file, prefix + ".reaction", config.reactionProbability);
    WriteInt(file, prefix + ".pickup_priority", config.pickupPriority);
    WriteInt(file, prefix + ".anti_pattern", config.antiPattern);
    WriteInt(file, prefix + ".menu_hotkey", config.menuHotkey);
    WriteInt(file, prefix + ".panic_hotkey", config.panicHotkey);
}

bool ApplyField(UiConfig& config, std::string_view field,
                std::string_view value) {
    bool boolean = false;
    int integer = 0;
    if (field == "autoplay" && ParseBool(value, boolean)) config.autoPlayEnabled = boolean;
    else if (field == "esp" && ParseBool(value, boolean)) config.espEnabled = boolean;
    else if (field == "players" && ParseBool(value, boolean)) config.espPlayers = boolean;
    else if (field == "boxes" && ParseBool(value, boolean)) config.espBoxes = boolean;
    else if (field == "outlines" && ParseBool(value, boolean)) config.espOutlines = boolean;
    else if (field == "hitboxes" && ParseBool(value, boolean)) config.espHitboxes = boolean;
    else if (field == "weapons" && ParseBool(value, boolean)) config.espWeapons = boolean;
    else if (field == "state" && ParseBool(value, boolean)) config.espState = boolean;
    else if (field == "lines" && ParseBool(value, boolean)) config.espLines = boolean;
    else if (field == "radar" && ParseBool(value, boolean)) config.espRadar = boolean;
    else if (field == "counter" && ParseBool(value, boolean)) config.autoCounter = boolean;
    else if (field == "dodge" && ParseBool(value, boolean)) config.autoDodge = boolean;
    else if (field == "recovery" && ParseBool(value, boolean)) config.recoveryAssist = boolean;
    else if (field == "edgeguard" && ParseBool(value, boolean)) config.edgeGuard = boolean;
    else if (field == "pickup" && ParseBool(value, boolean)) config.weaponPickup = boolean;
    else if (field == "streamer" && ParseBool(value, boolean)) config.streamerMode = boolean;
    else if (field == "playstyle" && ParseInt(value, integer)) {
        config.playstyle = static_cast<Playstyle>(Clamp(integer, 0, 3));
    } else if (field == "spacing" && ParseInt(value, integer)) {
        config.spacing = Clamp(integer, 0, 100);
    } else if (field == "reaction" && ParseInt(value, integer)) {
        config.reactionProbability = Clamp(integer, 0, 100);
    } else if (field == "pickup_priority" && ParseInt(value, integer)) {
        config.pickupPriority = Clamp(integer, 0, 100);
    } else if (field == "anti_pattern" && ParseInt(value, integer)) {
        config.antiPattern = Clamp(integer, 0, 100);
    } else if (field == "menu_hotkey" && ParseInt(value, integer)) {
        config.menuHotkey = Clamp(integer, 1, 255);
    } else if (field == "panic_hotkey" && ParseInt(value, integer)) {
        config.panicHotkey = Clamp(integer, 1, 255);
    } else {
        return false;
    }
    return true;
}

}  // namespace

UiConfig ConfigStore::Snapshot() const {
    std::lock_guard lock(mutex_);
    return current_;
}

void ConfigStore::Apply(const std::function<void(UiConfig&)>& mutator) {
    if (!mutator) return;
    std::lock_guard lock(mutex_);
    mutator(current_);
}

void ConfigStore::DisableAutomation() {
    Apply([](UiConfig& config) { config.autoPlayEnabled = false; });
}

bool ConfigStore::SaveSlot(std::size_t slot) {
    if (slot >= SlotCount) return false;
    std::lock_guard lock(mutex_);
    slots_[slot] = current_;
    // A saved profile must never auto-start the bot on a later DLL load.
    slots_[slot].autoPlayEnabled = false;
    used_[slot] = true;
    return SaveDiskLocked();
}

bool ConfigStore::LoadSlot(std::size_t slot) {
    if (slot >= SlotCount) return false;
    std::lock_guard lock(mutex_);
    if (!used_[slot]) return false;
    current_ = slots_[slot];
    current_.autoPlayEnabled = false;
    return true;
}

void ConfigStore::ResetCurrent() {
    std::lock_guard lock(mutex_);
    current_ = DefaultUiConfig();
    SaveDiskLocked();
}

bool ConfigStore::SlotUsed(std::size_t slot) const {
    if (slot >= SlotCount) return false;
    std::lock_guard lock(mutex_);
    return used_[slot];
}

void ConfigStore::LoadFromDisk() {
    std::lock_guard lock(mutex_);
    LoadDiskLocked();
    // Loading a profile may restore visual/decision preferences, never live
    // automation authority. The user must explicitly toggle Auto Play.
    current_.autoPlayEnabled = false;
    for (auto& slot : slots_) slot.autoPlayEnabled = false;
}

bool ConfigStore::SaveDiskLocked() const {
    std::ofstream file(ConfigPath(), std::ios::out | std::ios::trunc);
    if (!file) return false;
    WriteConfig(file, "current", current_);
    for (std::size_t i = 0; i < SlotCount; ++i) {
        const std::string prefix = "slot" + std::to_string(i + 1);
        WriteBool(file, prefix + ".used", used_[i]);
        WriteConfig(file, prefix, slots_[i]);
    }
    return static_cast<bool>(file);
}

bool ConfigStore::LoadDiskLocked() {
    std::ifstream file(ConfigPath());
    if (!file) return false;

    std::string line;
    while (std::getline(file, line)) {
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        const std::string key = line.substr(0, equals);
        const std::string value = line.substr(equals + 1);

        if (key.rfind("current.", 0) == 0) {
            ApplyField(current_, std::string_view(key).substr(8), value);
            continue;
        }
        for (std::size_t i = 0; i < SlotCount; ++i) {
            const std::string prefix = "slot" + std::to_string(i + 1) + ".";
            if (key.rfind(prefix, 0) != 0) continue;
            const std::string_view field = std::string_view(key).substr(prefix.size());
            if (field == "used") {
                bool used = false;
                if (ParseBool(value, used)) used_[i] = used;
            } else {
                ApplyField(slots_[i], field, value);
            }
            break;
        }
    }
    return true;
}

}  // namespace xpe::internal
