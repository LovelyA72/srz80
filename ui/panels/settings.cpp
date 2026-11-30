#include "../gui.hpp"
#include "../layout.hpp"
#include "../theme.hpp"
#include <srz80/imgui_input.hpp>
#include <imgui_internal.h>
#include <iterator>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace srz80::ui {
namespace {

std::string committed_entry_value(App *app, const SettingsEntry &entry) {
    if (entry.simulation_owned)
        return app->controller.config_entry_get(entry.name, entry.default_value);
    std::array<char, 1024> raw{};
    if (entry.get && entry.get(entry.context, raw.data(), static_cast<uint32_t>(raw.size())) == SRH_OK)
        return raw.data();
    return app->controller.config_get(entry.name, entry.default_value);
}

bool set_entry_value(App *app, const SettingsEntry &entry, const std::string &value) {
    if ((!entry.set && !entry.simulation_owned) || !app->settings_draft_active)
        return false;
    auto it = app->settings_draft.find(entry.name);
    if (it != app->settings_draft.end() && it->second == value)
        return false;
    app->settings_draft[entry.name] = value;
    return true;
}

std::string entry_value(App *app, const SettingsEntry &entry) {
    if (app->settings_draft_active) {
        const auto it = app->settings_draft.find(entry.name);
        if (it != app->settings_draft.end())
            return it->second;
    }
    return committed_entry_value(app, entry);
}

bool matches(const std::string &text, const char *search) {
    if (!search || !*search)
        return true;
    std::string needle = search;
    std::transform(needle.begin(), needle.end(), needle.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::string haystack = text;
    std::transform(haystack.begin(), haystack.end(), haystack.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return haystack.find(needle) != std::string::npos;
}

bool has_tooltip(const std::string &text) {
    return std::any_of(text.begin(), text.end(),
                       [](unsigned char c) { return !std::isspace(c); });
}

bool render_entry(App *app, const SettingsEntry &entry) {
    bool changed = false;
    const std::string current = entry_value(app, entry);
    ImGui::SetNextItemWidth(-FLT_MIN);

    switch (entry.type) {
    case Srh_CONFIG_BOOL: {
        bool value = current == "1" || current == "true";
        if (ImGui::Checkbox("##value", &value)) {
            changed = set_entry_value(app, entry, value ? "1" : "0");
        }
        break;
    }
    case Srh_CONFIG_INT: {
        int value = 0;
        try {
            if (!current.empty())
                value = std::stoi(current);
        } catch (...) {
            value = 0;
        }
        const bool input_volume = entry.name == "audio.input_volume";
        const bool video_buffer = entry.name == "video.buffer_frames";
        const bool percentage = entry.name == "audio.master_volume" || input_volume;
        const int maximum = video_buffer ? 5 : input_volume ? 200 : 100;
        if (percentage || video_buffer)
            value = std::clamp(value, 0, maximum);
        const bool edited = percentage ? srz80::gui::slider_int("##value", &value, 0, maximum, "%d%%")
                          : video_buffer ? srz80::gui::slider_int("##value", &value, 0, maximum)
                                         : ImGui::InputInt("##value", &value);
        if (edited) {
            if (entry.name == "audio.input_channels") value = std::clamp(value, 1, 8);
            changed = set_entry_value(app, entry, std::to_string(value));
            if (input_volume) app->preview_input_volume(value);
        }
        if (input_volume) {
            app->monitor_audio_input();
            const float peak = app->audio_input_level();
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, peak >= 1.0f
                ? ImVec4(1.0f, 0.0f, 0.0f, 1.0f) : mixer_meter_color());
            ImGui::ProgressBar(std::clamp(peak, 0.0f, 1.0f), ImVec2(ImGui::CalcItemWidth(), 10), "");
            ImGui::PopStyleColor();
            if (!app->audio_input_error().empty()) {
                ImGui::TextWrapped("%s", app->audio_input_error().c_str());
                if (ImGui::Button("Retry audio input")) app->retry_audio_input();
            }
            else if (!app->audio_input_enabled || !app->audio_enabled)
                ImGui::TextDisabled("Audio input is disabled.");
        }
        break;
    }
    case Srh_CONFIG_FLOAT: {
        float value = 0.0f;
        try {
            if (!current.empty())
                value = std::stof(current);
        } catch (...) {
            value = 0.0f;
        }
        const bool video_scale = entry.name == "video.scale";
        if (video_scale)
            value = std::clamp(value, 0.5f, 4.0f);
        const bool edited = video_scale
                                ? srz80::gui::slider_float("##value", &value, 0.5f, 4.0f, "%.1fx")
                                : ImGui::InputFloat("##value", &value, 0.0f, 0.0f, "%g");
        if (edited) {
            char buffer[64];
            std::snprintf(buffer, sizeof(buffer), "%g", value);
            changed = set_entry_value(app, entry, buffer);
        }
        break;
    }
    case Srh_CONFIG_ENUM: {
        std::vector<std::string> labels;
        std::string item;
        std::istringstream stream(entry.enum_labels);
        while (std::getline(stream, item, '|'))
            labels.push_back(item);
        if (entry.name == "audio.input_device") {
            labels = {"<System default>"};
            int count = 0;
            auto *devices = SDL_GetAudioRecordingDevices(&count);
            for (int i = 0; devices && i < count; ++i) {
                const char *name = SDL_GetAudioDeviceName(devices[i]);
                if (name) labels.emplace_back(name);
            }
            SDL_free(devices);
            if (std::find(labels.begin(), labels.end(), current) == labels.end())
                labels.push_back(current);
        }
        if (labels.empty())
            labels.push_back(entry.default_value);
        std::vector<const char *> label_ptrs;
        label_ptrs.reserve(labels.size());
        for (const auto &item : labels)
            label_ptrs.push_back(item.c_str());
        int selected = 0;
        for (size_t i = 0; i < labels.size(); ++i)
            if (labels[i] == current) {
                selected = static_cast<int>(i);
                break;
            }
        if (ImGui::Combo("##value", &selected, label_ptrs.data(),
                         static_cast<int>(label_ptrs.size()))) {
            changed = set_entry_value(app, entry, labels[static_cast<size_t>(selected)]);
        }
        break;
    }
    case Srh_CONFIG_STRING:
    case Srh_CONFIG_PATH: {
        if (entry.name == "video.render_backend_info") {
            ImGui::TextWrapped("%s", current.c_str());
            break;
        }
        std::array<char, 1024> buffer{};
        std::snprintf(buffer.data(), buffer.size(), "%s", current.c_str());
        bool edited = false;
        if (entry.name == "video.shader_path") {
            layout::path_field(nullptr, "Browse...", layout::button_width("Reload") +
                               ImGui::GetStyle().ItemSpacing.x);
            edited = ImGui::InputText("##value", buffer.data(), buffer.size());
            layout::same_line_if_fits(layout::button_width("Browse..."));
            if (ImGui::Button("Browse...")) app->select_video_shader_file_dialog();
            layout::same_line_if_fits(layout::button_width("Reload"));
            ImGui::BeginDisabled(app->video_shader_path.empty());
            if (ImGui::Button("Reload")) {
                app->video_shader_loaded_path.clear();
                app->video_shader_error.clear();
            }
            ImGui::EndDisabled();
        } else {
            edited = ImGui::InputText("##value", buffer.data(), buffer.size());
        }
        if (edited) {
            changed = set_entry_value(app, entry, buffer.data());
        }
        break;
    }
    default:
        break;
    }

    if (has_tooltip(entry.description) && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", entry.description.c_str());
    return changed;
}

} // namespace

void App::initialize_settings_draft(const std::vector<SettingsEntry> &entries) {
    if (settings_draft_active)
        return;
    settings_draft.clear();
    settings_original.clear();
    for (const auto &entry : entries) {
        const auto value = committed_entry_value(this, entry);
        settings_draft[entry.name] = value;
        settings_original[entry.name] = value;
    }
    settings_draft_active = true;
    settings_dirty = false;
}

bool App::apply_settings_draft(const std::vector<SettingsEntry> &entries) {
    if (!settings_draft_active)
        return true;

    bool applied = true;
    for (const auto &entry : entries) {
        const auto draft = settings_draft.find(entry.name);
        const auto original = settings_original.find(entry.name);
        if (draft == settings_draft.end() ||
            (original != settings_original.end() && draft->second == original->second))
            continue;
        const auto status = entry.simulation_owned
                                ? controller.config_entry_set(entry.name, draft->second)
                                : (entry.set ? entry.set(entry.context, draft->second.c_str())
                                             : SRH_INVALID);
        if (status != SRH_OK) {
            applied = false;
            continue;
        }
        if (!entry.simulation_owned)
            controller.config_set(entry.name, draft->second);
    }
    if (!applied)
        return false;

    save_config();
    discard_settings_draft();
    return true;
}

void App::discard_settings_draft() {
    audio_backend.set_input_volume(audio_input_volume);
    settings_draft.clear();
    settings_original.clear();
    settings_draft_active = false;
    settings_dirty = false;
}

void App::settings() {
    if (!show_settings)
        return;

    const auto *viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    layout::set_next_form_size(std::min(920.0f, viewport->WorkSize.x * 0.9f),
                               std::min(620.0f, viewport->WorkSize.y * 0.9f));
    if (!ImGui::Begin("Settings", &show_settings, ImGuiWindowFlags_NoDocking)) {
        if (!show_settings)
            discard_settings_draft();
        ImGui::End();
        return;
    }

    std::vector<SettingsEntry> entries;
    const auto snapshot = controller.snapshot();
    entries.reserve(app_config_entries.size() + snapshot->inspection->config_entries.size() +
                    tool_config_entries.size());
    for (const auto &entry : app_config_entries)
        entries.emplace_back(entry);
    for (const auto &entry : snapshot->inspection->config_entries)
        entries.emplace_back(entry, true);
    for (const auto &entry : tool_config_entries)
        entries.emplace_back(entry);
    static char search[128] = {};
    static std::string selected_category = "UI/General";
    if (!settings_draft_active)
        search[0] = '\0';
    initialize_settings_draft(entries);

    std::map<std::string, std::vector<std::string>> children;
    std::vector<std::string> top_levels;
    std::set<std::string> leaves;

    auto add_top = [&](const std::string &name) {
        if (std::find(top_levels.begin(), top_levels.end(), name) == top_levels.end())
            top_levels.push_back(name);
    };
    auto add_leaf = [&](const std::string &name) { leaves.insert(name); };

    for (const char *group : {"UI", "Core", "Cards", "Tools", "Plugins"})
        add_top(group);

    children["UI"].push_back("Layout");
    add_leaf("UI/Layout");

    for (const auto &entry : entries) {
        const auto slash = entry.category.find('/');
        const std::string top = slash == std::string::npos ? entry.category : entry.category.substr(0, slash);
        add_top(top);
        if (slash == std::string::npos) {
            add_leaf(entry.category);
        } else {
            const std::string sub = entry.category.substr(slash + 1);
            auto &list = children[top];
            if (std::find(list.begin(), list.end(), sub) == list.end())
                list.push_back(sub);
            add_leaf(entry.category);
        }
    }

    if (!project_text_formats.empty())
        add_leaf("Plugins");

    if (!leaves.contains(selected_category)) {
        if (leaves.empty())
            selected_category.clear();
        else
            selected_category = *leaves.begin();
    }

    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##settings-search", "Filter settings", search, sizeof(search));
    const bool filtering = search[0] != '\0';
    const float footer = layout::settings_footer_height();
    auto entry_matches = [&](const SettingsEntry &entry) {
        return matches(entry.label, search) || matches(entry.name, search) ||
               matches(entry.description, search) || matches(entry.category, search);
    };
    auto category_matches = [&](const std::string &category) {
        if (matches(category, search)) return true;
        if (category == "UI/Layout") return matches("Workspace layout Import Export Reset", search);
        if (category == "Plugins") {
            for (const auto &handler : project_text_formats)
                if (matches(handler->label, search) || matches(handler->extension, search) ||
                    matches(handler->plugin_id, search)) return true;
        }
        return std::any_of(entries.begin(), entries.end(), [&](const auto &entry) {
            return entry.category == category && entry_matches(entry);
        });
    };

    const bool sidebar = ImGui::GetContentRegionAvail().x >= ImGui::GetFontSize() * 30;
    if (sidebar) {
        ImGui::BeginChild("settings-sidebar", ImVec2(std::max(180.0f, ImGui::GetFontSize() * 8), -footer));
        for (const auto &top : top_levels) {
            const auto it = children.find(top);
            const bool direct = leaves.contains(top) && (!filtering || category_matches(top));
            bool visible = direct;
            if (it != children.end()) {
                for (const auto &sub : it->second)
                    visible |= !filtering || category_matches(top + "/" + sub);
            }
            if (filtering && !visible && !matches(top, search)) continue;
            ImGui::TextDisabled("%s", top.c_str());
            if (direct && ImGui::Selectable(top == "Plugins" ? "Text formats" : "General",
                                            selected_category == top))
                selected_category = top;
            if (it != children.end()) {
                for (const auto &sub : it->second) {
                    const std::string path = top + "/" + sub;
                    if (filtering && !category_matches(path)) continue;
                    if (ImGui::Selectable(sub.c_str(), selected_category == path))
                        selected_category = path;
                }
            }
        }
        ImGui::EndChild();
        ImGui::SameLine();
    } else if (!filtering) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::BeginCombo("##settings-category", selected_category.c_str())) {
            for (const auto &category : leaves)
                if (ImGui::Selectable(category.c_str(), category == selected_category))
                    selected_category = category;
            ImGui::EndCombo();
        }
    }
    ImGui::BeginChild("settings-content", ImVec2(0.0f, -footer));
    const bool inline_labels = layout::inline_form_labels();
    bool open_reset_layout = false;
    for (const auto &category : leaves) {
        if (!filtering && category != selected_category) continue;
        if (filtering && !category_matches(category)) continue;
        if (filtering) ImGui::TextDisabled("%s", category.c_str());
        ImGui::PushID(category.c_str());
        if (layout::begin_form_table("fields", inline_labels, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
            auto row = [&](const char *label, const char *description = nullptr) {
                layout::form_label(label, inline_labels);
                if (description && has_tooltip(description) && ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", description);
                layout::form_value(inline_labels);
            };
            if (category == "UI/Layout" && (!filtering || matches(category, search) ||
                matches("Workspace layout Import Export Reset", search))) {
                row("Workspace layout");
                ImGui::BeginDisabled(layout_busy());
                if (ImGui::Button("Import")) import_layout_dialog();
                layout::same_line_if_fits(layout::button_width("Export"));
                if (ImGui::Button("Export")) export_layout_dialog();
                layout::same_line_if_fits(layout::button_width("Reset"));
                if (ImGui::Button("Reset")) open_reset_layout = true;
                ImGui::EndDisabled();
            }
            if (category == "Plugins") {
                for (const auto &handler : project_text_formats) {
                    if (filtering && !matches(category, search) && !matches(handler->label, search) &&
                        !matches(handler->extension, search) && !matches(handler->plugin_id, search)) continue;
                    const std::string label = handler->label + " (*." + handler->extension + ")";
                    row(label.c_str(), handler->plugin_id.c_str());
                    ImGui::PushID(handler.get());
                    if (ImGui::Checkbox("##enabled", &handler->enabled)) {
                        controller.config_set("plugin.text_format." + handler->plugin_id + "." +
                                              handler->extension, handler->enabled ? "1" : "0");
                        save_config();
                    }
                    ImGui::PopID();
                }
            }
            for (const auto &entry : entries) {
                if (entry.category != category || (filtering && !entry_matches(entry))) continue;
                const std::string label = entry.label.empty() ? entry.name : entry.label;
                row(label.c_str(), entry.description.c_str());
                ImGui::PushID(entry.name.c_str());
                if (render_entry(this, entry)) settings_dirty = true;
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::PopID();
    }
    ImGui::PushID("UI/Layout");
    if (open_reset_layout) ImGui::OpenPopup("Reset workspace layout?");
    if (ImGui::BeginPopupModal("Reset workspace layout?", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Reset the workspace layout to its default?");
        if (ImGui::Button("Reset")) {
            reset_layout();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopID();
    ImGui::EndChild();

    bool close_settings = false;
    layout::settings_footer(settings_dirty);
    if (ImGui::Button("Cancel", ImVec2(layout::settings_button_width("Cancel"), 0))) {
        discard_settings_draft();
        show_settings = false;
        close_settings = true;
    }
    layout::same_line_if_fits(layout::settings_button_width("Apply"));
    ImGui::BeginDisabled(!settings_dirty);
    if (ImGui::Button("Apply", ImVec2(layout::settings_button_width("Apply"), 0))) {
        (void)apply_settings_draft(entries);
    }
    ImGui::EndDisabled();
    layout::same_line_if_fits(layout::settings_button_width("OK"));
    if (ImGui::Button("OK", ImVec2(layout::settings_button_width("OK"), 0))) {
        if (apply_settings_draft(entries)) {
            show_settings = false;
            close_settings = true;
        }
    }

    ImGui::End();
    if (!show_settings && !close_settings)
        discard_settings_draft();
}

} // namespace srz80::ui
