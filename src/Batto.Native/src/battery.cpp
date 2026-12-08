#include "batto/battery.h"

namespace batto {

BatteryFaixa GetFaixa(std::optional<int> level) {
    if (!level || *level < 0) return BatteryFaixa::Unknown;
    if (*level >= 80) return BatteryFaixa::High;
    if (*level >= 40) return BatteryFaixa::Medium;
    if (*level >= 20) return BatteryFaixa::Low;
    return BatteryFaixa::Critical;
}

std::string_view GetHexColor(BatteryFaixa faixa) {
    switch (faixa) {
        case BatteryFaixa::High: return "#22C55E";
        case BatteryFaixa::Medium: return "#38BDF8";
        case BatteryFaixa::Low: return "#F59E0B";
        case BatteryFaixa::Critical: return "#EF4444";
        default: return "#9CA3AF";
    }
}

std::string_view GetLabel(BatteryFaixa faixa) {
    switch (faixa) {
        case BatteryFaixa::High: return "Bateria Alta (80% - 100%)";
        case BatteryFaixa::Medium: return "Bateria Intermediária (40% - 79%)";
        case BatteryFaixa::Low: return "Bateria Baixa (20% - 39%)";
        case BatteryFaixa::Critical: return "Bateria Crítica (0% - 19%)";
        default: return "Desconhecido";
    }
}

std::string_view TypeLabel(DeviceType type) {
    switch (type) {
        case DeviceType::Headphones: return "Fone de ouvido";
        case DeviceType::Headset: return "Headset";
        case DeviceType::Speaker: return "Caixa de som";
        case DeviceType::Mouse: return "Mouse";
        case DeviceType::Keyboard: return "Teclado";
        case DeviceType::Gamepad: return "Controle";
        case DeviceType::Phone: return "Celular";
        case DeviceType::Pen: return "Caneta";
        default: return "Genérico";
    }
}

std::string_view TypeGlyph(DeviceType type) {
    switch (type) {
        case DeviceType::Headphones:
        case DeviceType::Headset: return "🎧";
        case DeviceType::Speaker: return "🔊";
        case DeviceType::Mouse: return "🖱";
        case DeviceType::Keyboard: return "⌨";
        case DeviceType::Gamepad: return "🎮";
        case DeviceType::Phone: return "📱";
        case DeviceType::Pen: return "🖊";
        default: return "📶";
    }
}

}  // namespace batto
