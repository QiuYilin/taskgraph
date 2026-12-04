// ui 测试：节点说明两个入口。
// 1. Quick Pick 悬停行要记录说明，并在同帧画出独立说明窗口。
// 2. 辅助侧栏 Description 页签跟随选中节点；没有选中节点时显示提示。

#include "Ui.hpp"

#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <memory>
#include <string>
#include <vector>

namespace {

class PickDescriptionTestNode : public tg::Node {
 public:
  static constexpr const char* kTypeId = "Int";
  PickDescriptionTestNode() { setTypeId(kTypeId); }

  std::shared_ptr<tg::NodeData> getOutPortData(unsigned int) override {
    return nullptr;
  }

  void onSetInPortData(unsigned int, std::shared_ptr<tg::NodeData>) override {}
};

constexpr char kEnglishDescription[] = "Adds two integers.";
constexpr char kChineseDescription[] = "两个整数相加。";

struct ScopedImGui {
  ScopedImGui() {
    previous = ImGui::GetCurrentContext();
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1200.0f, 800.0f);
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

// 找到当前帧里最后一个 popup 窗口，用于把鼠标放进列表。
ImGuiWindow* FindPopupWindow() {
  ImGuiContext& context = *ImGui::GetCurrentContext();
  for (int i = context.Windows.Size - 1; i >= 0; --i) {
    ImGuiWindow* window = context.Windows[i];
    if ((window->Flags & ImGuiWindowFlags_Popup) != 0) {
      return window;
    }
  }
  return nullptr;
}

}  // namespace

// 测试专用访问：真正调用 Quick Pick 与辅助侧栏说明面板的绘制函数。
struct UiTestPeer {
  static void ShowPick(Ui& ui,
                       const std::vector<std::shared_ptr<tg::Graph>>& graphs) {
    ui.ShowPickNodeKindPopup(graphs);
  }
  static void ShowPickDescription(Ui& ui) {
    ui.ShowPickNodeDescriptionWindow();
  }
  static void ShowNodeDescriptionPanel(
      Ui& ui, const std::shared_ptr<tg::Node>& selected_node) {
    ui.ShowNodeDescriptionPanel(selected_node);
  }
  static bool PickDescriptionOpen(const Ui& ui) {
    return ui._pick_description_open;
  }
  static const std::string& PickDescriptionCaption(const Ui& ui) {
    return ui._pick_description_caption;
  }
  static const std::string& PickDescriptionText(const Ui& ui) {
    return ui._pick_description_text;
  }
};

TEST(NodeDescription, QuickPickHoverDrawsSeparateWindow) {
  ScopedImGui imgui_scope;
  tg::ui::SetLanguage(tg::ui::Language::English);
  tg::Controller controller;
  controller.registerNodeType<PickDescriptionTestNode>(
      "Int", "Math",
      tg::NodeTypeText{"数学", kEnglishDescription, kChineseDescription, ""});
  Ui ui(controller);
  const auto& graphs = controller.getGraphs();

  ImGuiIO& io = ImGui::GetIO();
  io.AddMousePosEvent(5.0f, 5.0f);
  ImGui::NewFrame();
  ImGui::Begin("Host");
  ImGui::OpenPopup(kPickNodeKindPopupId);
  UiTestPeer::ShowPick(ui, graphs);
  ImGui::End();
  ImGui::EndFrame();

  ImGuiWindow* popup = FindPopupWindow();
  ASSERT_NE(popup, nullptr) << "Quick Pick popup should exist";
  ASSERT_GT(popup->Size.y, 0.0f);

  bool hovered = false;
  float hover_y = 0.0f;
  const float x = popup->Pos.x + popup->Size.x * 0.5f;
  for (float y = popup->Pos.y + 10.0f;
       y < popup->Pos.y + popup->Size.y; y += 4.0f) {
    io.AddMousePosEvent(x, y);
    ImGui::NewFrame();
    ImGui::Begin("Host");
    UiTestPeer::ShowPick(ui, graphs);
    ImGui::End();
    UiTestPeer::ShowPickDescription(ui);
    ImGui::EndFrame();
    if (UiTestPeer::PickDescriptionOpen(ui)) {
      hovered = true;
      hover_y = y;
      break;
    }
  }

  ASSERT_TRUE(hovered) << "hovering a Quick Pick row should record description";
  EXPECT_EQ(UiTestPeer::PickDescriptionCaption(ui), "Int");
  EXPECT_EQ(UiTestPeer::PickDescriptionText(ui), kEnglishDescription);

  // 再画一帧，让 auto-resize 把内容尺寸结算进窗口。
  io.AddMousePosEvent(x, hover_y);
  ImGui::NewFrame();
  ImGui::Begin("Host");
  UiTestPeer::ShowPick(ui, graphs);
  ImGui::End();
  UiTestPeer::ShowPickDescription(ui);
  ImGui::EndFrame();
  ImGuiWindow* description =
      ImGui::FindWindowByName("###PickNodeKindDescription");
  ASSERT_NE(description, nullptr) << "description must be a separate window";
  EXPECT_GT(description->Size.y, 0.0f);
  EXPECT_GT(description->ContentSize.y, 0.0f);

  // 窗口必须画在宿主之上；NoBringToFrontOnFocus 会把它 push_front 到最底层。
  ImGuiContext& context = *ImGui::GetCurrentContext();
  int host_index = -1;
  int description_index = -1;
  for (int i = 0; i < context.Windows.Size; ++i) {
    if (context.Windows[i]->Name == std::string("Host")) {
      host_index = i;
    }
    if (context.Windows[i] == description) {
      description_index = i;
    }
  }
  ASSERT_NE(host_index, -1);
  ASSERT_NE(description_index, -1);
  EXPECT_GT(description_index, host_index)
      << "description window must draw after the host, not behind it";

  // 右侧有空间时应贴在 Quick Pick 右边并留在屏幕内。
  EXPECT_GT(description->Pos.x, popup->Pos.x + popup->Size.x - 1.0f);
  EXPECT_LE(description->Pos.x + description->Size.x, io.DisplaySize.x + 1.0f);
}

TEST(NodeDescription, PanelRendersSelectedNode) {
  ScopedImGui imgui_scope;
  tg::ui::SetLanguage(tg::ui::Language::English);
  tg::Controller controller;
  controller.registerNodeType<PickDescriptionTestNode>(
      "Int", "Math",
      tg::NodeTypeText{"数学", kEnglishDescription, kChineseDescription, ""});
  Ui ui(controller);
  const std::shared_ptr<tg::Node> node = controller.createNode("Int");
  ASSERT_NE(node, nullptr);

  // 第一帧建窗口，第二帧让内容尺寸结算。
  ImGui::NewFrame();
  UiTestPeer::ShowNodeDescriptionPanel(ui, node);
  ImGui::EndFrame();
  ImGui::NewFrame();
  UiTestPeer::ShowNodeDescriptionPanel(ui, node);
  ImGui::EndFrame();

  ImGuiWindow* window = ImGui::FindWindowByName(
      tg::ui::NodeDescriptionWindowName().c_str());
  ASSERT_NE(window, nullptr);
  EXPECT_GT(window->ContentSize.y, 0.0f);
}

TEST(NodeDescription, PanelRendersNodeRemark) {
  ScopedImGui imgui_scope;
  tg::ui::SetLanguage(tg::ui::Language::English);
  tg::Controller controller;
  controller.registerNodeType<PickDescriptionTestNode>(
      "Int", "Math",
      tg::NodeTypeText{"数学", kEnglishDescription, kChineseDescription, ""});
  Ui ui(controller);
  const std::shared_ptr<tg::Node> node = controller.createNode("Int");
  ASSERT_NE(node, nullptr);
  node->setRemark("remember this node");

  // 第一帧建窗口，第二帧让内容尺寸结算。
  ImGui::NewFrame();
  UiTestPeer::ShowNodeDescriptionPanel(ui, node);
  ImGui::EndFrame();
  ImGui::NewFrame();
  UiTestPeer::ShowNodeDescriptionPanel(ui, node);
  ImGui::EndFrame();

  ImGuiWindow* window = ImGui::FindWindowByName(
      tg::ui::NodeDescriptionWindowName().c_str());
  ASSERT_NE(window, nullptr);
  EXPECT_GT(window->ContentSize.y, 0.0f);
}

TEST(NodeDescription, PanelShowsPromptWithoutSelection) {
  ScopedImGui imgui_scope;
  tg::ui::SetLanguage(tg::ui::Language::English);
  tg::Controller controller;
  controller.registerNodeType<PickDescriptionTestNode>(
      "Int", "Math",
      tg::NodeTypeText{"数学", kEnglishDescription, kChineseDescription, ""});
  Ui ui(controller);

  // 第一帧建窗口，第二帧让内容尺寸结算。
  ImGui::NewFrame();
  UiTestPeer::ShowNodeDescriptionPanel(ui, nullptr);
  ImGui::EndFrame();
  ImGui::NewFrame();
  UiTestPeer::ShowNodeDescriptionPanel(ui, nullptr);
  ImGui::EndFrame();

  ImGuiWindow* window = ImGui::FindWindowByName(
      tg::ui::NodeDescriptionWindowName().c_str());
  ASSERT_NE(window, nullptr);
  EXPECT_GT(window->ContentSize.y, 0.0f);
}
