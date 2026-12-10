// ui 测试：画布 exec 引脚。
// 所有 exec 引脚箭头统一朝右；悬停 exec 引脚时的 tooltip 必须锚在引脚旁，
// 不能跑到画布左上角。

#include "ControlPin.hpp"

#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui-node-editor/imgui_node_editor.h>

#include <cmath>
#include <cstdint>

namespace {

constexpr float kViewportWidth = 1000.0f;
constexpr float kViewportHeight = 800.0f;

struct ScopedImGui {
  ScopedImGui() {
    previous = ImGui::GetCurrentContext();
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(kViewportWidth, kViewportHeight);
    io.DeltaTime = 1.0f / 60.0f;
    // 无渲染后端：声明支持动态字体纹理，避免 NewFrame 要求预建 atlas。
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.Fonts->AddFontDefault();
    // 测试不写 imgui.ini，避免在仓库根目录留下运行产物。
    io.IniFilename = nullptr;
  }
  ~ScopedImGui() {
    ImGui::DestroyContext();
    if (previous != nullptr) {
      ImGui::SetCurrentContext(previous);
    }
  }
  ImGuiContext* previous = nullptr;
};

// 找到当前帧里最后一个 ImGui 原生 tooltip 窗口。
ImGuiWindow* FindTooltipWindow() {
  ImGuiContext& context = *ImGui::GetCurrentContext();
  for (int i = context.Windows.Size - 1; i >= 0; --i) {
    ImGuiWindow* window = context.Windows[i];
    if ((window->Flags & ImGuiWindowFlags_Tooltip) != 0) {
      return window;
    }
  }
  return nullptr;
}

// 一个带 exec 输入 / 输出的节点，用来跑真实的引脚布局和 tooltip。
struct ControlPinCanvas {
  ax::NodeEditor::EditorContext* editor = nullptr;
  ax::NodeEditor::NodeId node{std::uintptr_t{0}};
  ax::NodeEditor::PinId input{std::uintptr_t{0}};
  ax::NodeEditor::PinId output{std::uintptr_t{0}};
  tg::StartNode plain_node;

  void DrawFrame(const ImVec2& mouse) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(mouse.x, mouse.y);
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(kViewportWidth, kViewportHeight));
    ImGui::Begin("Host", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoScrollWithMouse);
    ax::NodeEditor::Begin("CanvasEditor",
                          ImVec2(kViewportWidth, kViewportHeight));
    ax::NodeEditor::SetNodePosition(node, ImVec2(200.0f, 200.0f));
    ax::NodeEditor::BeginNode(node);
    ImGui::TextUnformatted("fib0");
    // 左列 exec 输入，右列 exec 输出，和画布里的两列布局一致。
    ImGui::BeginGroup();
    ax::NodeEditor::BeginPin(input, ax::NodeEditor::PinKind::Input);
    DrawControlPinRow(ControlPinRole::Input, plain_node, 1.0f);
    ax::NodeEditor::EndPin();
    ImGui::EndGroup();
    ImGui::SameLine();
    ImGui::BeginGroup();
    ax::NodeEditor::BeginPin(output, ax::NodeEditor::PinKind::Output);
    DrawControlPinRow(ControlPinRole::PlainOut, plain_node, 1.0f);
    ax::NodeEditor::EndPin();
    ImGui::EndGroup();
    ax::NodeEditor::EndNode();
    ax::NodeEditor::End();
    ImGui::End();
    ImGui::EndFrame();
  }
};

}  // namespace

TEST(ControlPin, PureDataSourceHasNoExecPins) {
  tg::VariableGetNode get_node;
  EXPECT_FALSE(ControlPinHasInput(get_node));
  EXPECT_TRUE(ControlPinOutputRoles(get_node).empty());
}

TEST(ControlPin, BranchAndLoopExecCaptions) {
  tg::BranchNode branch;
  tg::ForLoopNode for_loop;
  tg::WhileLoopNode while_loop;
  EXPECT_STREQ(ControlPinCaption(ControlPinRole::ThenOut, branch), "then");
  EXPECT_STREQ(ControlPinCaption(ControlPinRole::ElseOut, branch), "else");
  EXPECT_STREQ(ControlPinCaption(ControlPinRole::ThenOut, for_loop),
               "Loop Body");
  EXPECT_STREQ(ControlPinCaption(ControlPinRole::ElseOut, for_loop),
               "Completed");
  EXPECT_STREQ(ControlPinCaption(ControlPinRole::ThenOut, while_loop),
               "Loop Body");
  EXPECT_STREQ(ControlPinCaption(ControlPinRole::ElseOut, while_loop),
               "Completed");
  EXPECT_STREQ(ControlPinTooltip(ControlPinRole::ThenOut, for_loop),
               "Loop Body");
  EXPECT_STREQ(ControlPinTooltip(ControlPinRole::ElseOut, while_loop),
               "Completed");
}

TEST(ControlPin, AllArrowsPointRight) {
  const ImVec2 center(10.0f, 20.0f);
  const float half = kControlPinGlyphHalfEpx;
  ImVec2 points[kControlPinTriangleVertexCount] = {};
  ControlPinTriangleVertices(center, half, points);

  // 底边两个顶点在左侧，顶点在右侧，箭头朝右。
  EXPECT_FLOAT_EQ(points[0].x, center.x - half);
  EXPECT_FLOAT_EQ(points[0].y, center.y - half);
  EXPECT_FLOAT_EQ(points[1].x, center.x - half);
  EXPECT_FLOAT_EQ(points[1].y, center.y + half);
  EXPECT_FLOAT_EQ(points[2].x, center.x + half);
  EXPECT_FLOAT_EQ(points[2].y, center.y);
}

TEST(ControlPin, AnchoredTooltipPlacesNearItem) {
  ScopedImGui imgui_scope;
  ImGuiIO& io = ImGui::GetIO();
  io.AddMousePosEvent(5.0f, 5.0f);
  // 连跑几帧，确认首帧不会先闪到默认坐标、后续也保持贴住 item。
  for (int frame = 0; frame < 3; ++frame) {
    ImGui::NewFrame();
    ImGui::Begin("Host");
    ShowAnchoredTextTooltip("hello", ImVec2(400.0f, 300.0f),
                            ImVec2(420.0f, 320.0f), 1.0f,
                            ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
    ImGui::End();
    ImGui::EndFrame();
    ImGuiWindow* tooltip = FindTooltipWindow();
    ASSERT_NE(tooltip, nullptr) << "frame " << frame;
    EXPECT_NEAR(tooltip->Pos.x, 400.0f, 4.0f) << "frame " << frame;
    EXPECT_LT(tooltip->Pos.y, 300.0f) << "frame " << frame;
    EXPECT_GT(tooltip->Pos.y, 300.0f - 80.0f) << "frame " << frame;
  }
}

TEST(ControlPin, ExecTooltipAnchorsToPin) {
  ScopedImGui imgui_scope;
  ControlPinCanvas canvas;
  canvas.node = ax::NodeEditor::NodeId(
      reinterpret_cast<void*>(static_cast<std::uintptr_t>(1)));
  canvas.input = ax::NodeEditor::PinId(
      reinterpret_cast<void*>(static_cast<std::uintptr_t>(2)));
  canvas.output = ax::NodeEditor::PinId(
      reinterpret_cast<void*>(static_cast<std::uintptr_t>(3)));
  ax::NodeEditor::Config config;
  config.SettingsFile = nullptr;
  canvas.editor = ax::NodeEditor::CreateEditor(&config);
  ASSERT_NE(canvas.editor, nullptr);
  ax::NodeEditor::SetCurrentEditor(canvas.editor);

  // 鼠标先放在视口外，让节点完成一帧测量。
  canvas.DrawFrame(ImVec2(-100.0f, -100.0f));
  canvas.DrawFrame(ImVec2(-100.0f, -100.0f));

  const ImVec2 node_size = ax::NodeEditor::GetNodeSize(canvas.node);
  ASSERT_GT(node_size.x, 0.0f);
  ASSERT_GT(node_size.y, 0.0f);
  const ImVec2 node_pos = ax::NodeEditor::GetNodePosition(canvas.node);
  const ImVec2 node_min = ax::NodeEditor::CanvasToScreen(node_pos);
  const ImVec2 node_max = ax::NodeEditor::CanvasToScreen(
      ImVec2(node_pos.x + node_size.x, node_pos.y + node_size.y));
  ASSERT_GT(node_max.x, node_min.x);
  ASSERT_GT(node_max.y, node_min.y);

  // 在节点矩形里扫描，找到能触发 exec 引脚 tooltip 的鼠标点。
  constexpr float kScanStep = 2.0f;
  ImGuiWindow* tooltip = nullptr;
  ImVec2 hover_point(0.0f, 0.0f);
  for (float y = node_min.y; y <= node_max.y && tooltip == nullptr;
       y += kScanStep) {
    for (float x = node_min.x; x <= node_max.x; x += kScanStep) {
      canvas.DrawFrame(ImVec2(x, y));
      tooltip = FindTooltipWindow();
      if (tooltip != nullptr) {
        hover_point = ImVec2(x, y);
        break;
      }
    }
  }
  ASSERT_NE(tooltip, nullptr) << "hovering an exec pin should show a tooltip";

  // tooltip 要贴着引脚，也就是落在节点附近；跑到画布左上角之类的位置就是回归。
  constexpr float kAnchorMargin = 60.0f;
  EXPECT_GE(tooltip->Pos.x, node_min.x - kAnchorMargin)
      << "tooltip should not jump to the canvas left edge";
  EXPECT_LE(tooltip->Pos.x, node_max.x + kAnchorMargin)
      << "tooltip should stay near the pin";
  EXPECT_GE(tooltip->Pos.y, node_min.y - kAnchorMargin)
      << "tooltip should not jump to the canvas top edge";
  EXPECT_LE(tooltip->Pos.y, node_max.y + kAnchorMargin)
      << "tooltip should stay near the node";
  EXPECT_LT(std::fabs(tooltip->Pos.x - hover_point.x), kAnchorMargin * 4.0f)
      << "tooltip should anchor horizontally to the hovered pin";
  EXPECT_LT(std::fabs(tooltip->Pos.y - hover_point.y), kAnchorMargin * 4.0f)
      << "tooltip should anchor vertically to the hovered pin";

  ax::NodeEditor::SetCurrentEditor(nullptr);
  ax::NodeEditor::DestroyEditor(canvas.editor);
}

TEST(ControlPin, ExecOutputSharesDataOutputRightEdge) {
  ScopedImGui imgui_scope;
  ax::NodeEditor::Config config;
  config.SettingsFile = nullptr;
  ax::NodeEditor::EditorContext* editor = ax::NodeEditor::CreateEditor(&config);
  ASSERT_NE(editor, nullptr);
  ax::NodeEditor::SetCurrentEditor(editor);

  const ax::NodeEditor::NodeId node = ax::NodeEditor::NodeId(
      reinterpret_cast<void*>(static_cast<std::uintptr_t>(11)));
  const ax::NodeEditor::PinId exec_pin = ax::NodeEditor::PinId(
      reinterpret_cast<void*>(static_cast<std::uintptr_t>(12)));
  const ax::NodeEditor::PinId data_pin = ax::NodeEditor::PinId(
      reinterpret_cast<void*>(static_cast<std::uintptr_t>(13)));

  // 只借用 DrawPortRow 的右边缘计算，不需要真实节点类型。
  tg::StartNode plain_node;
  tg::Node::Port data_out;
  data_out.is_output = true;
  data_out.caption = "sum";
  data_out.data_type.id = "int";
  TypeSelectorPopupState popup;

  constexpr float kSlotWidth = kControlPinSlotWidthEpx;
  constexpr float kSlotHeight = kControlPinSlotHeightEpx;
  float data_edge_x = 0.0f;
  ImVec2 exec_min(0.0f, 0.0f);
  ImVec2 exec_max(0.0f, 0.0f);
  ImVec2 data_glyph_max(0.0f, 0.0f);
  ImVec2 data_row_min(0.0f, 0.0f);

  // 连跑两帧，布局稳定后再比较。
  for (int frame = 0; frame < 2; ++frame) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(-100.0f, -100.0f);
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(kViewportWidth, kViewportHeight));
    ImGui::Begin("Host", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoScrollWithMouse);
    ax::NodeEditor::Begin("CanvasEditor",
                          ImVec2(kViewportWidth, kViewportHeight));
    ax::NodeEditor::SetNodePosition(node, ImVec2(200.0f, 200.0f));
    ax::NodeEditor::BeginNode(node);
    ImGui::TextUnformatted("fib6");
    ImGui::BeginGroup();
    // 和 FlowCanvas 一样：先占 exec 横带，再由数据输出行给出右边缘。
    const ImVec2 exec_band_min = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(kSlotWidth, kSlotHeight));
    float right_edge = exec_band_min.x + kSlotWidth;
    data_row_min = ImGui::GetCursorScreenPos();
    ax::NodeEditor::BeginPin(data_pin, ax::NodeEditor::PinKind::Output);
    DrawPortRow(data_out, false, false, 1.0f, popup, &right_edge);
    data_edge_x = right_edge;
    data_glyph_max = ImGui::GetItemRectMax();
    ax::NodeEditor::EndPin();
    // 光标先落到横带右边缘，再 BeginPin，pin 的 bounds 才覆盖这一行。
    ImGui::SetCursorScreenPos(
        ImVec2(right_edge - kSlotWidth, exec_band_min.y));
    ax::NodeEditor::BeginPin(exec_pin, ax::NodeEditor::PinKind::Output);
    DrawControlPinRow(ControlPinRole::PlainOut, plain_node, 1.0f);
    ax::NodeEditor::EndPin();
    exec_min = ImGui::GetItemRectMin();
    exec_max = ImGui::GetItemRectMax();
    ImGui::EndGroup();
    ax::NodeEditor::EndNode();
    ax::NodeEditor::End();
    ImGui::End();
    ImGui::EndFrame();
  }

  // DrawPortRow 报告的右边缘就是数据输出色形的右边缘。
  EXPECT_NEAR(data_edge_x, data_glyph_max.x, 0.5f);
  // exec 输出的槽也结束在同一条右边缘上。
  EXPECT_NEAR(exec_max.x, data_glyph_max.x, 0.5f)
      << "exec output must share the data output right edge";
  // exec 仍占自己那一行，位于数据输出上方。
  EXPECT_LT(exec_min.y, data_row_min.y)
      << "exec output row stays above the data output row";

  ax::NodeEditor::SetCurrentEditor(nullptr);
  ax::NodeEditor::DestroyEditor(editor);
}
