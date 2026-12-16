#include "xpe_internal/ui_model.h"

namespace xpe::internal {

const char* PlaystyleName(Playstyle style) noexcept {
    switch (style) {
        case Playstyle::Passive: return "Passive";
        case Playstyle::Balanced: return "Balanced";
        case Playstyle::Aggressive: return "Aggressive";
        case Playstyle::Custom: return "Custom";
    }
    return "Balanced";
}

const char* DecisionContextName(DecisionContext context) noexcept {
    switch (context) {
        case DecisionContext::Neutral: return "Neutral";
        case DecisionContext::Advantage: return "Advantage";
        case DecisionContext::Disadvantage: return "Disadvantage";
        case DecisionContext::Punish: return "Punish";
        case DecisionContext::Unknown: break;
    }
    return "Unknown";
}

UiConfig DefaultUiConfig() noexcept {
    return UiConfig{};
}

}  // namespace xpe::internal
