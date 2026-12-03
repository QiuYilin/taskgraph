#pragma once

#include <hello_imgui/hello_imgui_assets.h>
#include <hello_imgui/hello_imgui_font.h>
#include <hello_imgui/imgui_default_settings.h>
#include <imgui.h>

#include "taskgraph/Log.hpp"

// 中文界面字体：Noto Sans SC 子集，OFL，随 Ui assets 交付。
inline constexpr const char* kTaskgraphUiCjkFont =
    "fonts/NotoSansSC-Regular.otf";

// ImGui 1.92 的隐式参考尺寸标记：合并字体传 0 才与默认字体同一尺寸基准。
// 显式字号合并进隐式目标会触发 imgui_draw.cpp 的 MergeMode 断言。
inline constexpr float kImplicitFontRefSize = 0.0f;

// 保留 Hello ImGui 默认字体与图标字体，再把中文字形合并进去。
inline void LoadTaskgraphUiFonts() {
  HelloImGui::ImGuiDefaultSettings::LoadDefaultFont_WithFontAwesomeIcons();
  if (!HelloImGui::AssetExists(kTaskgraphUiCjkFont)) {
    TG_LOG_WARN(tg::LogCategory::App,
                "CJK font asset missing; run taskgraph_ui_copy_assets(target)");
    return;
  }
  HelloImGui::FontLoadingParams params;
  params.mergeToLastFont = true;
  params.insideAssets = true;
  params.fontConfig.GlyphRanges =
      ImGui::GetIO().Fonts->GetGlyphRangesChineseFull();
  // 字号由 FontSizeBase 与 DPI 缩放决定，合并字体只沿用目标的隐式参考尺寸。
  HelloImGui::LoadFont(kTaskgraphUiCjkFont, kImplicitFontRefSize, params);
}
