// ui 测试：节点说明两个入口。
// 1. Quick Pick 悬停行用原生 tooltip 显示说明，空说明不弹。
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

// 找到 ImGui 原生 tooltip 窗口；空说明时不应该有。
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

}  // namespace

// 测试专用访问：真正调用 Quick Pick 与辅助侧栏说明面板的绘制函数。
struct UiTestPeer {
  static void ShowPick(Ui& ui,
                       const std::vector<std::shared_ptr<tg::Graph>>& graphs) {
    ui.ShowPickNodeKindPopup(graphs);
  }
  static void ShowNodeDescriptionPanel(
      Ui& ui, const std::shared_ptr<tg::Node>& selected_node) {
    ui.ShowNodeDescriptionPanel(selected_node);
  }
  static void SetPickCatalogSource(Ui& ui, PickCatalogSource source) {
    ui._focus.pick_catalog_source() = source;
  }
};

TEST(NodeDescription, QuickPickHoverShowsNativeTooltip) {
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

  const float x = popup->Pos.x + popup->Size.x * 0.5f;
  ImGuiWindow* tooltip = nullptr;
  for (float y = popup->Pos.y + 10.0f;
       y < popup->Pos.y + popup->Size.y; y += 4.0f) {
    io.AddMousePosEvent(x, y);
    ImGui::NewFrame();
    ImGui::Begin("Host");
    UiTestPeer::ShowPick(ui, graphs);
    ImGui::End();
    ImGui::EndFrame();
    popup = FindPopupWindow();
    tooltip = FindTooltipWindow();
    if (tooltip != nullptr) {
      break;
    }
  }

  ASSERT_NE(tooltip, nullptr)
      << "hovering a Quick Pick row should open a native tooltip";
  EXPECT_GT(tooltip->Size.x, 0.0f);
  EXPECT_GT(tooltip->Size.y, 0.0f);
  // 原来的自绘说明窗不应再出现。
  EXPECT_EQ(ImGui::FindWindowByName("###PickNodeKindDescription"), nullptr);

  // 原生 tooltip 也必须画在 Quick Pick popup 之上。
  ImGuiContext& context = *ImGui::GetCurrentContext();
  int popup_index = -1;
  int tooltip_index = -1;
  for (int i = 0; i < context.Windows.Size; ++i) {
    if (context.Windows[i] == popup) {
      popup_index = i;
    }
    if (context.Windows[i] == tooltip) {
      tooltip_index = i;
    }
  }
  ASSERT_NE(popup_index, -1);
  ASSERT_NE(tooltip_index, -1);
  EXPECT_GT(tooltip_index, popup_index)
      << "tooltip must draw above the Quick Pick popup";
}

TEST(NodeDescription, QuickPickHoverWithoutDescriptionShowsNoTooltip) {
  ScopedImGui imgui_scope;
  tg::ui::SetLanguage(tg::ui::Language::English);
  tg::Controller controller;
  controller.registerNodeType<PickDescriptionTestNode>(
      "Int", "Math", tg::NodeTypeText{"数学", "", "", ""});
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

  const float x = popup->Pos.x + popup->Size.x * 0.5f;
  bool tooltip_seen = false;
  for (float y = popup->Pos.y + 10.0f;
       y < popup->Pos.y + popup->Size.y; y += 4.0f) {
    io.AddMousePosEvent(x, y);
    ImGui::NewFrame();
    ImGui::Begin("Host");
    UiTestPeer::ShowPick(ui, graphs);
    ImGui::End();
    ImGui::EndFrame();
    tooltip_seen = tooltip_seen || FindTooltipWindow() != nullptr;
  }

  EXPECT_FALSE(tooltip_seen)
      << "empty description must not open a tooltip, same as Available";
}

TEST(NodeDescription, QuickPickAvailableShowsKindsOutsideMyCatalog) {
  ScopedImGui imgui_scope;
  tg::ui::SetLanguage(tg::ui::Language::English);
  tg::Controller controller;
  // Ui 在注册前构造，My Catalog 为空；种类只会出现在 Available。
  Ui ui(controller);
  controller.registerNodeType<PickDescriptionTestNode>(
      "Int", "Math",
      tg::NodeTypeText{"数学", kEnglishDescription, kChineseDescription, ""});
  const auto& graphs = controller.getGraphs();
  UiTestPeer::SetPickCatalogSource(ui, PickCatalogSource::Available);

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

  const float x = popup->Pos.x + popup->Size.x * 0.5f;
  ImGuiWindow* tooltip = nullptr;
  for (float y = popup->Pos.y + 10.0f;
       y < popup->Pos.y + popup->Size.y; y += 4.0f) {
    io.AddMousePosEvent(x, y);
    ImGui::NewFrame();
    ImGui::Begin("Host");
    UiTestPeer::ShowPick(ui, graphs);
    ImGui::End();
    ImGui::EndFrame();
    popup = FindPopupWindow();
    tooltip = FindTooltipWindow();
    if (tooltip != nullptr) {
      break;
    }
  }

  ASSERT_NE(tooltip, nullptr)
      << "Available mode should list a kind absent from My Catalog";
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
