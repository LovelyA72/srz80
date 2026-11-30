#include "gui.hpp"
#include "text_codec.hpp"
#include <fstream>
#include <imgui_internal.h>
#include <initializer_list>
#include <stdexcept>

namespace srz80::ui {
namespace {

const char *layout_key(bool compact) {
    return compact ? "imgui.compact" : "imgui";
}

void dock_windows(ImGuiID dock, std::initializer_list<const char *> names) {
    for (const char *name : names)
        ImGui::DockBuilderDockWindow(name, dock);
}

} // namespace

void App::layout() {
    const auto dock = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());
    if (!layout_initialized) {
        layout_initialized = true;
        ImGui::DockBuilderRemoveNode(dock);
        ImGui::DockBuilderAddNode(dock, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dock, ImGui::GetMainViewport()->WorkSize);
        auto workspace = dock;
        auto left = ImGui::DockBuilderSplitNode(workspace, ImGuiDir_Left,
                                               compact_workspace ? 0.28f : 0.19f, nullptr, &workspace);
        if (compact_workspace) {
            dock_windows(left, {"Rack", "Project files", "Rack Info"});
            dock_windows(workspace, {"Memory inspector", "Disassembly", "Video", "Text editor###project_text_editor",
                                     "Device inspector", "Memory buses", "Clock Control", "Breakpoints",
                                     "Bus monitor", "Log", "Console", "Mixer", "Audio Scope"});
        } else {
            const auto rack_info = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.19f, nullptr, &left);
            const auto clocks = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.63f, nullptr, &left);
            dock_windows(left, {"Rack", "Project files"});
            dock_windows(clocks, {"Clock Control"});
            dock_windows(rack_info, {"Rack Info"});
            const auto bottom = ImGui::DockBuilderSplitNode(workspace, ImGuiDir_Down, 0.30f, nullptr, &workspace);
            auto inspectors = ImGui::DockBuilderSplitNode(workspace, ImGuiDir_Right, 0.20f, nullptr, &workspace);
            const auto memory_buses = ImGui::DockBuilderSplitNode(inspectors, ImGuiDir_Down, 0.50f, nullptr, &inspectors);
            auto trace = bottom;
            const auto breakpoints = ImGui::DockBuilderSplitNode(trace, ImGuiDir_Right, 0.20f, nullptr, &trace);
            dock_windows(inspectors, {"Device inspector"});
            dock_windows(memory_buses, {"Memory buses"});
            dock_windows(workspace, {"Memory inspector", "Disassembly", "Video"});
            dock_windows(trace, {"Bus monitor", "Log", "Console", "Mixer"});
            dock_windows(breakpoints, {"Breakpoints"});
        }
        ImGui::DockBuilderFinish(dock);
    }
    compact_workspace_dock = 0;
    if (compact_workspace) {
        if (const auto *center = ImGui::DockBuilderGetCentralNode(dock))
            compact_workspace_dock = center->ID;
    }
}

void App::load_layout_from_config() {
    compact_workspace = controller.config_get("ui.compact_workspace", "0") == "1";
    compact_sidebar = controller.config_get("ui.compact_sidebar", "1") == "1";
    const auto text = base64_decode(controller.config_get(layout_key(compact_workspace)));
    if (!text.empty()) {
        ImGui::LoadIniSettingsFromMemory(text.data(), text.size());
        layout_initialized = true;
    }
}

void App::save_layout_to_config() {
    controller.config_set("ui.compact_workspace", compact_workspace ? "1" : "0");
    controller.config_set("ui.compact_sidebar", compact_sidebar ? "1" : "0");
    if (!layout_initialized)
        return;
    size_t size = 0;
    const char *memory = ImGui::SaveIniSettingsToMemory(&size);
    if (memory && size)
        controller.config_set(layout_key(compact_workspace), base64_encode(std::string(memory, size)));
}

bool App::layout_busy() const {
    return layout_dialog_pending || layout_file_operation.valid() || layout_change != LayoutChange::idle;
}

void App::switch_workspace(bool compact) {
    if (compact == compact_workspace || layout_busy())
        return;
    save_layout_to_config();
    pending_workspace = compact;
    pending_layout_import = base64_decode(controller.config_get(layout_key(compact)));
    layout_change = LayoutChange::hide;
}

void App::begin_layout_import(std::filesystem::path path) {
    layout_file_operation = std::async(std::launch::async, [path = std::move(path)] {
        LayoutFileResult result;
        result.action = FileDialogAction::import_layout;
        try {
            std::ifstream input(path, std::ios::binary);
            if (!input)
                throw std::runtime_error("Could not open " + path.string());
            input.seekg(0, std::ios::end);
            const auto size = input.tellg();
            if (size <= 0 || size > 16 * 1024 * 1024)
                throw std::runtime_error("Layout file must be between 1 byte and 16 MiB");
            result.data.resize(static_cast<size_t>(size));
            input.seekg(0, std::ios::beg);
            if (!input.read(result.data.data(), static_cast<std::streamsize>(result.data.size())))
                throw std::runtime_error("Could not read " + path.string());
        } catch (const std::exception &exception) {
            result.error = exception.what();
        }
        return result;
    });
}

void App::begin_layout_export(std::filesystem::path path) {
    size_t size = 0;
    const char *memory = ImGui::SaveIniSettingsToMemory(&size);
    std::string data = memory && size ? std::string(memory, size) : std::string();
    layout_file_operation = std::async(
        std::launch::async, [path = std::move(path), data = std::move(data)] {
            LayoutFileResult result;
            result.action = FileDialogAction::export_layout;
            try {
                std::ofstream output(path, std::ios::binary | std::ios::trunc);
                if (!output || !output.write(data.data(), static_cast<std::streamsize>(data.size())))
                    throw std::runtime_error("Could not write " + path.string());
            } catch (const std::exception &exception) {
                result.error = exception.what();
            }
            return result;
        });
}

void App::poll_layout_file_operation(bool finish) {
    if (!layout_file_operation.valid())
        return;
    if (!finish && layout_file_operation.wait_for(std::chrono::seconds(0)) !=
                       std::future_status::ready)
        return;
    auto result = layout_file_operation.get();
    if (!result.error.empty()) {
        if (finish)
            controller.log_message("[ui] Layout operation failed: " + result.error);
        else
            error = "Layout operation failed: " + result.error;
        return;
    }
    if (result.action != FileDialogAction::import_layout)
        return;
    pending_layout_import = std::move(result.data);
    layout_change = LayoutChange::hide;
}

void App::apply_pending_layout() {
    if (!pending_workspace && pending_layout_import.empty())
        return;
    if (pending_workspace)
        compact_workspace = *pending_workspace;
    ImGui::ClearIniSettings();
    layout_initialized = !pending_layout_import.empty();
    if (layout_initialized)
        ImGui::LoadIniSettingsFromMemory(pending_layout_import.data(),
                                         pending_layout_import.size());
    pending_layout_import.clear();
    pending_workspace.reset();
}

void App::reopen_layout_windows() {
    for (bool *open : layout_windows_to_reopen)
        *open = true;
    layout_windows_to_reopen.clear();
}

void App::advance_layout_change() {
    switch (layout_change) {
    case LayoutChange::idle:
        break;
    case LayoutChange::hide: {
        const auto hide = [&](bool &open) {
            if (open) {
                open = false;
                layout_windows_to_reopen.push_back(&open);
            }
        };
        for (auto *open : {&show_rack, &show_rack_info, &show_memory_buses, &show_clocks, &show_inspector,
                           &show_memory, &show_breakpoints, &show_monitor, &show_console, &show_disassembly,
                           &show_video, &show_log, &show_mixer, &show_oscilloscope, &show_project_files,
                           &show_text_editor, &show_license, &show_about, &show_settings, &show_add_card,
                           &show_card_info})
            hide(*open);
        for (auto &tool : tools)
            hide(tool.open);
        layout_change = LayoutChange::settle;
        break;
    }
    case LayoutChange::settle:
        layout_change = LayoutChange::apply;
        break;
    case LayoutChange::apply:
        apply_pending_layout();
        layout_change = LayoutChange::reopen;
        break;
    case LayoutChange::reopen:
        reopen_layout_windows();
        layout_change = LayoutChange::idle;
        break;
    }
}

void App::reset_layout() {
    ImGui::ClearIniSettings();
    show_rack = true;
    show_project_files = true;
    show_clocks = true;
    show_rack_info = true;
    show_inspector = true;
    show_memory_buses = true;
    show_memory = true;
    show_disassembly = true;
    show_video = true;
    show_monitor = true;
    show_console = true;
    show_log = true;
    show_mixer = true;
    show_breakpoints = true;
    show_text_editor = false;
    show_oscilloscope = false;
    compact_sidebar = true;
    layout_initialized = false;
}

} // namespace srz80::ui
