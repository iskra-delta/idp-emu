#include "panel_monitor.hpp"
#include "display.hpp"
#include <imgui.h>

void panels::select_monitor_type(monitor_type &type)
{
    static constexpr const char *names[] = {
        "Green (Flat)", "Orange (Flat)", "Black and white (Flat)", "LCD (Flat)",
        "Green CRT", "Orange CRT", "Black and white CRT"
    };
    int index = static_cast<int>(type);
    if (ImGui::Combo("Monitor type", &index, names, IM_ARRAYSIZE(names)))
        type = static_cast<monitor_type>(index);
}

void panels::render_geometry(monitor_geometry &g)
{
    ImGui::SeparatorText("GDP picture");
    ImGui::SliderFloat("Horizontal position", &g.horizontal_position,
                       -g.half_width, g.half_width, "%.0f px", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat("Vertical position", &g.vertical_position,
                       -g.half_height, g.half_height, "%.0f px", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat("Horizontal size", &g.horizontal_size,
                       g.min_size, g.max_size, "%.1f%%", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat("Vertical size", &g.vertical_size,
                       g.min_size, g.max_size, "%.1f%%", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::Button("Reset geometry")) g = {};
}

void panels::render_monitor(display &disp, bool gdp, bool *p_open)
{
    if (!ImGui::Begin("Monitor", p_open,
                      ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::End();
        return;
    }

    auto type = disp.get_monitor_type();
    select_monitor_type(type);
    disp.set_monitor_type(type);

    float brightness = disp.get_monitor_brightness();
    float contrast = disp.get_monitor_contrast();
    float bloom = disp.get_monitor_bloom();
    float scanline = disp.get_monitor_scanline_strength();
    float mask = disp.get_monitor_mask_strength();
    float vignette = disp.get_monitor_vignette();
    float persistence = disp.get_monitor_persistence();

    if (ImGui::SliderFloat("Brightness", &brightness, 0.35f, 2.20f, "%.2f"))
        disp.set_monitor_brightness(brightness);
    if (ImGui::SliderFloat("Contrast", &contrast, 0.40f, 2.30f, "%.2f"))
        disp.set_monitor_contrast(contrast);
    ImGui::BeginDisabled(!disp.crt_active());
    if (ImGui::SliderFloat("Bloom", &bloom, 0.00f, 2.40f, "%.2f"))
        disp.set_monitor_bloom(bloom);
    if (ImGui::SliderFloat("Scanline Strength", &scanline, 0.00f, 1.60f, "%.2f"))
        disp.set_monitor_scanline_strength(scanline);
    if (ImGui::SliderFloat("Mask Strength", &mask, 0.00f, 1.60f, "%.2f"))
        disp.set_monitor_mask_strength(mask);
    if (ImGui::SliderFloat("Vignette", &vignette, 0.00f, 1.60f, "%.2f"))
        disp.set_monitor_vignette(vignette);
    if (ImGui::SliderFloat("Persistence", &persistence, 0.20f, 1.15f, "%.2f"))
        disp.set_monitor_persistence(persistence);
    ImGui::EndDisabled();

    if (gdp) {
        auto geometry = disp.get_monitor_geometry();
        render_geometry(geometry);
        disp.set_monitor_geometry(geometry);
        ImGui::SameLine();
    }
    if (ImGui::Button("Reset Monitor Defaults"))
        disp.reset_monitor_tuning();

    ImGui::End();
}
