#pragma once

#include <string>
#include <string_view>
#include <imgui.h>

namespace srz80::ui {

const std::string &ui_theme_names();
bool has_ui_theme(std::string_view name);
bool apply_ui_theme(std::string_view name, float scale = 1.0f);
ImVec4 mixer_meter_color();
ImU32 section_heading_background();
void section_heading(const char *text, bool background = false);

} // namespace srz80::ui
