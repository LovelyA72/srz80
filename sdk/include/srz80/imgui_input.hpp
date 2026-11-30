#pragma once

// Shared hexadecimal editor for the host GUI and GUI tools.  It accepts the
// conventional optional 0x prefix, then normalizes committed values to 0x.
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <imgui.h>
#include <cstdio>
#include <limits>
#include <string_view>

namespace srz80::gui {

// Call immediately after an ImGui value control. This is deliberately opt-in:
// middle-clicking controls without an explicit reset value remains unchanged.
template <typename T>
requires std::equality_comparable<T>
bool reset_on_middle_click(T &value, const T &reset_value) {
    if (!ImGui::IsItemClicked(ImGuiMouseButton_Middle) || value == reset_value)
        return false;
    value = reset_value;
    return true;
}

namespace detail {

template <typename T>
bool slider_value_popup(const char *label, T &value, T minimum, T maximum, ImGuiSliderFlags flags) {
    if ((flags & ImGuiSliderFlags_NoInput) || ImGui::GetItemID() != ImGui::GetID(label))
        return false;
    bool changed = false;
    ImGui::PushID(label);
    if (ImGui::BeginPopupContextItem("##slider-value")) {
        std::array<char, 64> editing{};
        std::to_chars(editing.data(), editing.data() + editing.size() - 1, value);
        if (ImGui::IsWindowAppearing())
            ImGui::SetKeyboardFocusHere();
        ImGui::SetNextItemWidth(ImGui::CalcTextSize("-000.00000000").x +
                                ImGui::GetStyle().FramePadding.x * 2);
        constexpr auto filter = std::floating_point<T> ? ImGuiInputTextFlags_CharsScientific
                                                        : ImGuiInputTextFlags_CharsDecimal;
        if (ImGui::InputText("##value", editing.data(), editing.size(), filter |
                             ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_EnterReturnsTrue)) {
            std::string_view text(editing.data());
            if (text.starts_with('+'))
                text.remove_prefix(1);
            T parsed{};
            const auto end = text.data() + text.size();
            const auto result = std::from_chars(text.data(), end, parsed);
            if (result.ec == std::errc{} && result.ptr == end && std::isfinite(parsed)) {
                const auto [low, high] = std::minmax(minimum, maximum);
                const T new_value = std::clamp(parsed, low, high);
                changed = new_value != value;
                value = new_value;
            }
            ImGui::CloseCurrentPopup();
        } else if (ImGui::IsItemDeactivated()) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    return changed;
}

} // namespace detail

inline bool slider_int(const char *label, int *value, int minimum, int maximum,
                       const char *format = "%d", ImGuiSliderFlags flags = 0) {
    const bool changed = ImGui::SliderInt(label, value, minimum, maximum, format, flags);
    return detail::slider_value_popup(label, *value, minimum, maximum, flags) || changed;
}

inline bool slider_float(const char *label, float *value, float minimum, float maximum,
                         const char *format = "%.3f", ImGuiSliderFlags flags = 0) {
    const bool changed = ImGui::SliderFloat(label, value, minimum, maximum, format, flags);
    return detail::slider_value_popup(label, *value, minimum, maximum, flags) || changed;
}

inline bool vertical_slider_int(const char *label, const ImVec2 &size, int *value, int minimum,
                               int maximum, const char *format = "%d", ImGuiSliderFlags flags = 0) {
    const bool changed = ImGui::VSliderInt(label, size, value, minimum, maximum, format, flags);
    return detail::slider_value_popup(label, *value, minimum, maximum, flags) || changed;
}

template <std::unsigned_integral T>
bool input_hexadecimal(const char *label, T &value, uint32_t bits = sizeof(T) * 8u) {
    const auto digits = std::clamp(bits / 4u + (bits % 4u != 0), 1u, 16u);
    std::array<char, 19> text{}; // 0x + 16 hexadecimal digits + NUL
    std::snprintf(text.data(), text.size(), "0x%0*llX", static_cast<int>(digits),
                  static_cast<unsigned long long>(value));

    const auto flags = ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_CharsUppercase |
                       ImGuiInputTextFlags_EnterReturnsTrue;
    bool commit = ImGui::InputText(label, text.data(), text.size(), flags);
    commit = commit || ImGui::IsItemDeactivatedAfterEdit();
    if (!commit)
        return false;

    std::string_view source{text.data()};
    if (source.starts_with("0x"))
        source.remove_prefix(2);
    uint64_t parsed = 0;
    const auto result = std::from_chars(source.data(), source.data() + source.size(), parsed, 16);
    if (source.empty() || result.ec != std::errc{} || result.ptr != source.data() + source.size() ||
        parsed > std::numeric_limits<T>::max())
        return false;
    const auto updated = static_cast<T>(parsed);
    if (updated == value)
        return false;
    value = updated;
    return true;
}

} // namespace srz80::gui
