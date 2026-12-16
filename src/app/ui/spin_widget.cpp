#include "app/ui/spin_widget.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace snooker::ui {

void SpinWidget::draw(input::StrokeController& stroke, bool canEdit) {
    ImGuiIO& io = ImGui::GetIO();
    const float panelW = 196.0f;
    const float panelH = 258.0f;
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - panelW - 14.0f, io.DisplaySize.y - panelH - 14.0f),
                            ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(panelW, panelH), ImGuiCond_Always);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar;

    if (!ImGui::Begin("##SpinWidget", nullptr, flags)) {
        ImGui::End();
        return;
    }

    ImGui::TextColored(ImVec4(0.90f, 0.76f, 0.40f, 1.0f), "CUE TIP & ELEVATION");
    ImGui::Separator();

    // 2D Interactive Cue Ball Circle
    const float radius = 52.0f;
    const float canvasSize = radius * 2.0f + 12.0f;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    ImVec2 center(p0.x + (panelW - 24.0f) * 0.5f, p0.y + radius + 6.0f);

    ImGui::InvisibleButton("##CueBallCanvas", ImVec2(panelW - 24.0f, canvasSize));
    if (canEdit && ImGui::IsItemActive()) {
        ImVec2 mp = io.MousePos;
        double nx = static_cast<double>(mp.x - center.x) / static_cast<double>(radius);
        double ny = static_cast<double>(center.y - mp.y) / static_cast<double>(radius); // +Y = top
        stroke.setTipOffset(nx, ny);
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    // Ivory cue ball body
    dl->AddCircleFilled(center, radius, IM_COL32(238, 232, 214, 255), 36);
    dl->AddCircle(center, radius, IM_COL32(150, 130, 92, 255), 36, 2.0f);
    // Safe non-miscue tip limit ring (0.75 R)
    dl->AddCircle(center, radius * 0.75f, IM_COL32(180, 70, 55, 135), 32, 1.2f);
    // Crosshair
    dl->AddLine(ImVec2(center.x - radius + 6.0f, center.y),
                ImVec2(center.x + radius - 6.0f, center.y), IM_COL32(110, 100, 82, 120), 1.0f);
    dl->AddLine(ImVec2(center.x, center.y - radius + 6.0f),
                ImVec2(center.x, center.y + radius - 6.0f), IM_COL32(110, 100, 82, 120), 1.0f);

    // Current tip contact dot
    ImVec2 tipPt(
        center.x + static_cast<float>(stroke.tipOffsetX()) * radius,
        center.y - static_cast<float>(stroke.tipOffsetY()) * radius
    );
    dl->AddCircleFilled(tipPt, 6.5f, IM_COL32(196, 36, 36, 255), 16);
    dl->AddCircle(tipPt, 6.5f, IM_COL32(255, 240, 210, 255), 16, 1.5f);

    // Compact numeric readout & Center reset button
    char spinBuf[64];
    std::snprintf(spinBuf, sizeof(spinBuf), "%s %.0f%% | %s %.0f%%",
                  stroke.tipOffsetY() >= 0.0 ? "Top" : "Screw",
                  std::abs(stroke.tipOffsetY()) / 0.75 * 100.0,
                  stroke.tipOffsetX() >= 0.0 ? "R" : "L",
                  std::abs(stroke.tipOffsetX()) / 0.75 * 100.0);
    ImGui::TextUnformatted(spinBuf);

    if (ImGui::SmallButton("Center (Alt+X)") && canEdit) {
        stroke.resetTipOffset();
    }

    // Cue elevation readout + Auto-Elevated clearance badge
    ImGui::Text("Elevation: %.1f deg", stroke.effectiveElevationDeg());
    if (stroke.isAutoElevated()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.95f, 0.78f, 0.28f, 1.0f), "[AUTO]");
    }

    // Stroke backswing / delivery indicator
    if (stroke.isStrokeActive()) {
        ImGui::TextColored(ImVec4(0.45f, 0.92f, 0.55f, 1.0f),
                           stroke.isTouchpadToggleMode() ? "STROKE ARMED [Space]" : "STROKE ARMED [LMB]");
        ImGui::ProgressBar(static_cast<float>(stroke.normalizedPowerPreview()), ImVec2(-1.0f, 12.0f), "");
    } else {
        ImGui::TextDisabled("LMB or Space to stroke");
    }

    ImGui::End();
}

} // namespace snooker::ui
