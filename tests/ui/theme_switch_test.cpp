// ui 测试：运行中切换主题只换颜色，不再重复缩放 ImGui metrics。
// 旧实现每次切主题都会 ScaleAllSizes，WindowMinSize 等未重置的 metrics 逐次变大，
// 把活动栏等固定尺寸 chrome 挤坏。

#include "Ui.hpp"

#include <gtest/gtest.h>

#include <cmath>

TEST(ThemeSwitch, KeepsDpiScaledMetrics) {
  ImGuiContext* const previous = ImGui::GetCurrentContext();
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  {
    ImGuiStyle& style = ImGui::GetStyle();
    // 模拟 Hello ImGui 启动：metrics 已按 2x DPI 缩放一次。
    style.WindowMinSize = ImVec2(64.0f, 64.0f);
    style.WindowPadding = ImVec2(16.0f, 16.0f);
    style.FramePadding = ImVec2(10.0f, 4.0f);
    style.ItemSpacing = ImVec2(12.0f, 12.0f);
    style.ScrollbarSize = 28.0f;
    style.FontScaleDpi = 2.0f;
    style.FontSizeBase = 28.0f;

    tg::Controller controller;
    Ui ui(controller);

    ui.SetTheme("light-modern");
    EXPECT_EQ(ui.ActiveThemeId(), "light-modern");
    // 切主题不应再缩放 metrics。
    EXPECT_FLOAT_EQ(style.WindowMinSize.x, 64.0f);
    EXPECT_FLOAT_EQ(style.WindowMinSize.y, 64.0f);
    EXPECT_FLOAT_EQ(style.WindowPadding.x, 16.0f);
    EXPECT_FLOAT_EQ(style.FramePadding.x, 10.0f);
    EXPECT_FLOAT_EQ(style.ItemSpacing.x, 12.0f);
    EXPECT_FLOAT_EQ(style.ScrollbarSize, 28.0f);
    EXPECT_FLOAT_EQ(style.FontScaleDpi, 2.0f);
    // 颜色确实切到浅色。
    EXPECT_GT(style.Colors[ImGuiCol_WindowBg].x, 0.5f);
    // 画布读的 token 同步更新。
    EXPECT_GT(theme_detail::CurrentTokens().editor_background.r, 0.5f);

    ui.SetTheme("dark-modern");
    EXPECT_EQ(ui.ActiveThemeId(), "dark-modern");
    // 再切一次也不累积缩放。
    EXPECT_FLOAT_EQ(style.WindowMinSize.x, 64.0f);
    EXPECT_FLOAT_EQ(style.WindowPadding.x, 16.0f);
    EXPECT_FLOAT_EQ(style.ScrollbarSize, 28.0f);
    EXPECT_LT(style.Colors[ImGuiCol_WindowBg].x, 0.5f);
    EXPECT_LT(theme_detail::CurrentTokens().editor_background.r, 0.5f);
  }
  ImGui::DestroyContext();
  if (previous != nullptr) {
    ImGui::SetCurrentContext(previous);
  }
}

TEST(ThemeSwitch, FlowNodeBackgroundIsTranslucent) {
  ImGuiContext* const previous = ImGui::GetCurrentContext();
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  {
    tg::Controller controller;
    Ui ui(controller);

    ImVec4 dark_node_bg;
    bool seen_dark = false;
    for (const char* theme_id : {"dark-modern", "light-modern"}) {
      ui.SetTheme(theme_id);
      ax::NodeEditor::Style editor_style;
      ApplyFlowCanvasTheme(editor_style, true);

      const theme_detail::ThemeTokens& tokens = theme_detail::CurrentTokens();
      const ImVec4 node_bg =
          editor_style.Colors[ax::NodeEditor::StyleColor_NodeBg];
      // 节点底取侧栏 RGB，只换 alpha，让节点下方的连线透出。
      EXPECT_FLOAT_EQ(node_bg.x, tokens.sidebar_background.r);
      EXPECT_FLOAT_EQ(node_bg.y, tokens.sidebar_background.g);
      EXPECT_FLOAT_EQ(node_bg.z, tokens.sidebar_background.b);
      EXPECT_FLOAT_EQ(node_bg.w, kFlowNodeBackgroundAlpha);
      EXPECT_LT(node_bg.w, 1.0f);
      // 侧栏本身保持不透明。
      EXPECT_FLOAT_EQ(tokens.sidebar_background.a, 1.0f);
      // 组底保持实心侧栏色，连线不会浮在组外。
      EXPECT_FLOAT_EQ(
          editor_style.Colors[ax::NodeEditor::StyleColor_GroupBg].w, 1.0f);
      // 选中节点时，相连线加粗高亮。
      EXPECT_FLOAT_EQ(editor_style.HighlightConnectedLinks, 1.0f);

      if (!seen_dark) {
        dark_node_bg = node_bg;
        seen_dark = true;
      } else {
        // 切主题后 RGB 跟着主题变，alpha 不变。
        constexpr float kThemeRgbEpsilon = 0.01f;
        const float rgb_difference =
            std::abs(node_bg.x - dark_node_bg.x) +
            std::abs(node_bg.y - dark_node_bg.y) +
            std::abs(node_bg.z - dark_node_bg.z);
        EXPECT_GT(rgb_difference, kThemeRgbEpsilon);
        EXPECT_FLOAT_EQ(node_bg.w, dark_node_bg.w);
      }
    }
  }
  ImGui::DestroyContext();
  if (previous != nullptr) {
    ImGui::SetCurrentContext(previous);
  }
}

TEST(ThemeSwitch, UnfocusedCanvasKeepsSelectionRingVisible) {
  ImGuiContext* const previous = ImGui::GetCurrentContext();
  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  {
    tg::Controller controller;
    Ui ui(controller);
    ui.SetTheme("dark-modern");

    ax::NodeEditor::Style editor_style;
    ApplyFlowCanvasTheme(editor_style, true);
    const ImVec4 focused =
        editor_style.Colors[ax::NodeEditor::StyleColor_SelNodeBorder];
    ApplyFlowCanvasTheme(editor_style, false);
    const ImVec4 unfocused =
        editor_style.Colors[ax::NodeEditor::StyleColor_SelNodeBorder];
    const ImVec4 normal =
        ToImVec4(theme_detail::CurrentTokens().editor_group_border);

    // 失焦环仍要有透明度，且比聚焦时弱。
    EXPECT_LT(unfocused.w, focused.w);
    EXPECT_GT(unfocused.w, 0.0f);
    // 不能退回普通边框色，否则看起来像取消选中。
    constexpr float kColorDifferenceEpsilon = 0.01f;
    const float difference = std::abs(unfocused.x - normal.x) +
                             std::abs(unfocused.y - normal.y) +
                             std::abs(unfocused.z - normal.z);
    EXPECT_GT(difference, kColorDifferenceEpsilon);
  }
  ImGui::DestroyContext();
  if (previous != nullptr) {
    ImGui::SetCurrentContext(previous);
  }
}
