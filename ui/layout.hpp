#pragma once

#include <algorithm>
#include <cfloat>
#include <cstdint>
#include <imgui.h>

namespace srz80::ui::layout {

inline float field_width(const char *sample) {
    return ImGui::CalcTextSize(sample).x + ImGui::GetStyle().FramePadding.x * 2;
}

inline float hex_width(uint32_t bits = 64) {
    constexpr char sample[] = "0xFFFFFFFFFFFFFFFF0";
    const auto digits = std::clamp(bits / 4u + (bits % 4u != 0), 1u, 16u);
    return ImGui::CalcTextSize(sample, sample + 3 + digits).x + ImGui::GetStyle().FramePadding.x * 2;
}

inline float button_width(const char *label) {
    return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2;
}

inline float checkbox_width(const char *label) {
    const auto &style = ImGui::GetStyle();
    return ImGui::GetFrameHeight() + style.ItemInnerSpacing.x + ImGui::CalcTextSize(label).x;
}

// Check the space after the previous item before moving the next one onto its row
inline bool same_line_if_fits(float width) {
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width > right)
        return false;
    ImGui::SameLine();
    return true;
}

inline void next_field_width(float preferred, const char *trailing_label = nullptr) {
    float available = ImGui::GetContentRegionAvail().x;
    if (trailing_label)
        available -= ImGui::CalcTextSize(trailing_label).x + ImGui::GetStyle().ItemInnerSpacing.x;
    ImGui::SetNextItemWidth(std::clamp(preferred, 1.0f, std::max(1.0f, available)));
}

inline void labeled_field(const char *label, float width, bool beside_previous = false) {
    const float label_space = ImGui::CalcTextSize(label).x + ImGui::GetStyle().ItemInnerSpacing.x;
    const float row_width = width + label_space;
    if (beside_previous)
        same_line_if_fits(row_width);
    const bool fits = row_width <= ImGui::GetContentRegionAvail().x;
    if (fits)
        ImGui::AlignTextToFramePadding();
    ImGui::TextWrapped("%s", label);
    if (fits)
        ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
    next_field_width(width);
}

inline void path_field(const char *label, const char *button, float other_actions = 0) {
    if (label)
        ImGui::TextWrapped("%s", label);
    const float available = ImGui::GetContentRegionAvail().x;
    const float actions = button_width(button) + ImGui::GetStyle().ItemSpacing.x + other_actions;
    const float preferred = available - actions;
    next_field_width(preferred >= field_width("012345678901") ? preferred : available);
}

inline void set_next_form_size(float width, float height) {
    const auto *viewport = ImGui::GetMainViewport();
    const auto padding = ImGui::GetStyle().WindowPadding;
    const ImVec2 maximum(std::max(1.0f, viewport->WorkSize.x - padding.x * 2),
                         std::max(1.0f, viewport->WorkSize.y - padding.y * 2));
    ImGui::SetNextWindowSize(ImVec2(std::min(width, maximum.x), std::min(height, maximum.y)),
                            ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(std::min(260.0f, maximum.x), 0), maximum);
}

inline bool inline_form_labels() {
    return ImGui::GetContentRegionAvail().x >= ImGui::GetFontSize() * 24;
}

inline bool begin_form_table(const char *id, bool inline_labels, ImGuiTableFlags flags) {
    if (!ImGui::BeginTable(id, inline_labels ? 2 : 1, flags))
        return false;
    if (inline_labels) {
        ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthStretch, 1);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, 2);
    }
    return true;
}

inline void form_label(const char *label, bool inline_labels) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    if (inline_labels)
        ImGui::AlignTextToFramePadding();
    if (*label)
        ImGui::TextWrapped("%s", label);
}

inline void form_value(bool inline_labels) {
    if (inline_labels)
        ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
}

inline float settings_button_width(const char *label) {
    return std::max(90.0f, button_width(label));
}

inline float settings_actions_width() {
    return settings_button_width("Cancel") + settings_button_width("Apply") +
           settings_button_width("OK") + ImGui::GetStyle().ItemSpacing.x * 2;
}

inline float settings_footer_height() {
    const float available = ImGui::GetContentRegionAvail().x;
    const float actions = settings_actions_width();
    const float frame = ImGui::GetFrameHeightWithSpacing();
    const auto spacing = ImGui::GetStyle().ItemSpacing;
    if (available < actions)
        return frame * 3 + ImGui::GetTextLineHeightWithSpacing();
    return frame + spacing.y + (available < actions + ImGui::CalcTextSize("Unapplied changes").x +
                                spacing.x ? ImGui::GetTextLineHeightWithSpacing() : 0);
}

inline void settings_footer(bool changed) {
    const float actions = settings_actions_width();
    if (changed) {
        ImGui::TextDisabled("Unapplied changes");
        same_line_if_fits(actions);
    }
    const float extra = ImGui::GetContentRegionAvail().x - actions;
    if (extra > 0)
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + extra);
}

} // namespace srz80::ui::layout
