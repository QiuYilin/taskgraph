#pragma once

#include "imgui.h"

// 工作台统一缩放：Hello ImGui 用 FontScaleDpi 表达 DPI 缩放，
// 自绘尺寸在这里取同一个倍率，避免再叠一层 FontScaleMain。
inline float UiScale() {
  const float scale = ImGui::GetStyle().FontScaleDpi;
  return scale > 0.0f ? scale : 1.0f;
}
