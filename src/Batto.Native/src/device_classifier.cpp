#include "batto/device_classifier.h"

#include <algorithm>
#include <initializer_list>
#include <string>

namespace batto {
namespace {

std::string AsciiLower(std::string_view s) {
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return (c >= 'A' && c <= 'Z') ? static_cast<char>(c + 32) : static_cast<char>(c);
    });
    return out;
}

bool HasAny(const std::string& text, std::initializer_list<std::string_view> needles) {
    return std::any_of(needles.begin(), needles.end(),
                       [&](std::string_view n) { return text.find(n) != std::string::npos; });
}

bool IsAsciiAlnum(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

// `word` as a whole word: "pen" matches "Surface Pen" but not "OpenRun".
bool HasWord(const std::string& text, std::string_view word) {
    for (size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) {
        const size_t end = at + word.size();
        const bool startsWord = at == 0 || !IsAsciiAlnum(text[at - 1]);
        const bool endsWord = end == text.size() || !IsAsciiAlnum(text[end]);
        if (startsWord && endsWord) return true;
    }
    return false;
}

}  // namespace

DeviceType ClassifyDeviceType(std::string_view name) {
    const std::string lower = AsciiLower(name);

    // 1. Headsets and headphones (a speaker-like word in the name makes it a speaker)
    if (HasAny(lower, {"headphone", "headset", "fone", "earbuds", "buds", "airpods", "freebuds",
                       "wh-1000", "wf-1000", "galaxy buds", "tws", "tune", "live 660", "live pro", "jbl"})) {
        if (HasAny(lower, {"speaker", "caixa", "echo dot", "flip", "charge", "boombox"})) return DeviceType::Speaker;
        return DeviceType::Headphones;
    }

    // 2. Speakers
    if (HasAny(lower, {"speaker", "soundbar", "caixa de som", "echo", "alexa", "nest", "boombox",
                       "charge", "flip", "go 3", "clip"})) {
        return DeviceType::Speaker;
    }

    // 3. Mice
    if (HasAny(lower, {"mouse", "ratón", "trackball", "mx master", "mx anywhere", "g305", "g502",
                       "viper", "deathadder", "x11mouse"})) {
        return DeviceType::Mouse;
    }

    // 4. Keyboards
    if (HasAny(lower, {"keyboard", "teclado", "clavier", "keychron", "ak820", "mx keys", "k380",
                       "k810", "anne pro"})) {
        return DeviceType::Keyboard;
    }

    // 5. Gamepads and controllers
    if (HasAny(lower, {"controller", "gamepad", "joystick", "xbox", "dualshock", "dualsense",
                       "pro controller", "joy-con", "switch"})) {
        return DeviceType::Gamepad;
    }

    // 6. Stylus and pen
    if (HasWord(lower, "pen") || HasAny(lower, {"stylus", "caneta", "pencil"})) return DeviceType::Pen;

    // 7. Phone and tablet
    if (HasAny(lower, {"iphone", "galaxy", "pixel", "phone", "celular", "ipad"})) return DeviceType::Phone;

    return DeviceType::Generic;
}

}  // namespace batto
