// ui 测试：节点说明两个入口。
// 1. Quick Pick 悬停行用原生 tooltip 显示说明，空说明不弹。
// 2. 辅助侧栏 Properties 页签里的 Description/Note 折叠节跟随选中节点；没有选中时显示提示。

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
  static void ShowPropertiesWindow(
      Ui& ui, const std::vector<std::shared_ptr<tg::Graph>>& graphs,
      const std::shared_ptr<tg::Graph>& selected_graph,
      const std::shared_ptr<tg::Node>& selected_node) {
    ui.ShowSecondarySideBar(graphs, selected_graph, selected_node);
  }
  static void ShowNodeDescriptionWindow(
      Ui& ui, const std::shared_ptr<tg::Graph>& selected_graph,
      const std::shared_ptr<tg::Node>& selected_node) {
    ui.ShowNodeDescriptionPanel(selected_graph, selected_node);
  }
  static void SetPickCatalogSource(Ui& ui, PickCatalogSource source) {
    ui._focus.pick_catalog_source() = source;
  }
  static void BeginNodeRemarkEdit(Ui& ui, tg::Node* node,
                                  const std::string& text) {
    ui._remark_editing = true;
    ui._remark_edit.node = node;
    ui._remark_edit.graph = nullptr;
    ui._remark_edit.before = node != nullptr ? node->remark() : std::string{};
    ui._remark_buffer = text;
  }
  static bool IsRemarkEditing(const Ui& ui) { return ui._remark_editing; }
  static tg::Node* RemarkEditNode(const Ui& ui) { return ui._remark_edit.node; }
  static void RemoveNodeFromUi(Ui& ui, const std::shared_ptr<tg::Graph>& graph,
                               const std::shared_ptr<tg::Node>& node) {
    ui.RemoveNodeFromUi(graph, node, nullptr);
  }
  static void RemoveGraphFromUi(Ui& ui,
                                const std::shared_ptr<tg::Graph>& graph) {
    ui.RemoveGraphFromUi(graph, nullptr);
  }
  static bool RemoveNodeViaUndo(Ui& ui, tg::Graph& graph,
                                const std::string& name) {
    ImGuiUndoTarget target = ui.MakeUndoTarget(graph);
    return target.RemoveNode(name);
  }
  static void CommitRemarkEdit(Ui& ui) { ui.CommitRemarkEditIfEditing(); }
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
  const auto& graphs = controller.getGraphs();

  // 第一帧建窗口，第二帧让内容尺寸结算。
  ImGui::NewFrame();
  UiTestPeer::ShowPropertiesWindow(ui, graphs, nullptr, node);
  ImGui::EndFrame();
  ImGui::NewFrame();
  UiTestPeer::ShowPropertiesWindow(ui, graphs, nullptr, node);
  ImGui::EndFrame();

  ImGuiWindow* window = ImGui::FindWindowByName(
      tg::ui::PropertiesWindowName().c_str());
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
  UiTestPeer::ShowNodeDescriptionWindow(ui, nullptr, node);
  ImGui::EndFrame();
  ImGui::NewFrame();
  UiTestPeer::ShowNodeDescriptionWindow(ui, nullptr, node);
  ImGui::EndFrame();

  ImGuiWindow* window = ImGui::FindWindowByName(
      tg::ui::NodeDescriptionWindowName().c_str());
  ASSERT_NE(window, nullptr);
  EXPECT_GT(window->ContentSize.y, 0.0f);
}

TEST(NodeDescription, PanelRendersSelectedGraphRemark) {
  ScopedImGui imgui_scope;
  tg::ui::SetLanguage(tg::ui::Language::English);
  tg::Controller controller;
  controller.registerNodeType<PickDescriptionTestNode>(
      "Int", "Math",
      tg::NodeTypeText{"数学", kEnglishDescription, kChineseDescription, ""});
  Ui ui(controller);
  const auto graph = std::make_shared<tg::Graph>("Notes");
  graph->setRemark("remember this graph");

  // 第一帧建窗口，第二帧让内容尺寸结算。
  ImGui::NewFrame();
  UiTestPeer::ShowNodeDescriptionWindow(ui, graph, nullptr);
  ImGui::EndFrame();
  ImGui::NewFrame();
  UiTestPeer::ShowNodeDescriptionWindow(ui, graph, nullptr);
  ImGui::EndFrame();

  ImGuiWindow* window = ImGui::FindWindowByName(
      tg::ui::NodeDescriptionWindowName().c_str());
  ASSERT_NE(window, nullptr);
  EXPECT_GT(window->ContentSize.y, 0.0f);
}

TEST(NodeDescription, PanelRendersNodeAndGraphTargets) {
  ScopedImGui imgui_scope;
  tg::ui::SetLanguage(tg::ui::Language::English);
  tg::Controller controller;
  controller.registerNodeType<PickDescriptionTestNode>(
      "Int", "Math",
      tg::NodeTypeText{"数学", kEnglishDescription, kChineseDescription, ""});
  Ui ui(controller);
  const std::shared_ptr<tg::Node> node = controller.createNode("Int");
  ASSERT_NE(node, nullptr);
  const auto graph = std::make_shared<tg::Graph>("Graph");
  const auto& graphs = controller.getGraphs();

  // 只选中节点：Properties 窗口应有内容。
  ImGui::NewFrame();
  UiTestPeer::ShowPropertiesWindow(ui, graphs, nullptr, node);
  ImGui::EndFrame();
  ImGui::NewFrame();
  UiTestPeer::ShowPropertiesWindow(ui, graphs, nullptr, node);
  ImGui::EndFrame();
  ImGuiWindow* window = ImGui::FindWindowByName(
      tg::ui::PropertiesWindowName().c_str());
  ASSERT_NE(window, nullptr);
  EXPECT_GT(window->ContentSize.y, 0.0f);

  // 切到只选中图：Description 窗格渲染图信息块。
  ImGui::NewFrame();
  UiTestPeer::ShowNodeDescriptionWindow(ui, graph, nullptr);
  ImGui::EndFrame();
  ImGui::NewFrame();
  UiTestPeer::ShowNodeDescriptionWindow(ui, graph, nullptr);
  ImGui::EndFrame();
  window = ImGui::FindWindowByName(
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
  const auto& graphs = controller.getGraphs();

  // 第一帧建窗口，第二帧让内容尺寸结算。
  ImGui::NewFrame();
  UiTestPeer::ShowPropertiesWindow(ui, graphs, nullptr, nullptr);
  ImGui::EndFrame();
  ImGui::NewFrame();
  UiTestPeer::ShowPropertiesWindow(ui, graphs, nullptr, nullptr);
  ImGui::EndFrame();

  ImGuiWindow* window = ImGui::FindWindowByName(
      tg::ui::PropertiesWindowName().c_str());
  ASSERT_NE(window, nullptr);
  EXPECT_GT(window->ContentSize.y, 0.0f);
}

TEST(NodeDescription, PropertyDescriptionFollowsLanguage) {
  tg::PropertyHints hints;
  hints.text.description_en = "Property hover help.";
  hints.text.description_zh = "属性悬停帮助。";

  tg::ui::SetLanguage(tg::ui::Language::English);
  EXPECT_EQ(tg::ui::PropertyDescriptionText(hints),
            std::string_view("Property hover help."));
  tg::ui::SetLanguage(tg::ui::Language::Chinese);
  EXPECT_EQ(tg::ui::PropertyDescriptionText(hints),
            std::string_view("属性悬停帮助。"));

  // 中文缺省时回退英文；都空返回空。
  hints.text.description_zh.clear();
  EXPECT_EQ(tg::ui::PropertyDescriptionText(hints),
            std::string_view("Property hover help."));
  hints.text.description_en.clear();
  EXPECT_TRUE(tg::ui::PropertyDescriptionText(hints).empty());

  // 英文缺省时回退中文。
  hints.text.description_zh = "属性悬停帮助。";
  tg::ui::SetLanguage(tg::ui::Language::English);
  EXPECT_EQ(tg::ui::PropertyDescriptionText(hints),
            std::string_view("属性悬停帮助。"));
  tg::ui::SetLanguage(tg::ui::Language::English);
}

// 通用 tooltip：右边缘停在锚点左边，不进入被悬停项。
TEST(NodeDescription, ItemTooltipStaysLeftOfAnchor) {
  ScopedImGui imgui_scope;
  ImGuiStyle& style = ImGui::GetStyle();
  style.WindowPadding = ImVec2(16.0f, 16.0f);
  style.WindowBorderSize = 1.0f;
  style.ItemSpacing.x = 8.0f;
  constexpr float kNameX = 640.0f;
  constexpr float kNameY = 120.0f;
  constexpr float kTooltipEdgeSlackPx = 1.0f;
  constexpr const char* kHelp =
      "Left-hand integer operand used by this property row.";

  ImGui::NewFrame();
  ImGui::SetNextWindowPos(ImVec2(kNameX - 40.0f, 80.0f));
  ImGui::Begin("Host");
  ImGui::SetCursorScreenPos(ImVec2(kNameX, kNameY));
  ImGui::TextUnformatted("value");
  const ImVec2 item_min = ImGui::GetItemRectMin();
  const ImVec2 item_max = ImGui::GetItemRectMax();
  ShowTooltipAt(kHelp, kDescriptionTooltipWrapWidthEpx, item_min, item_max);
  ImGui::End();
  ImGui::EndFrame();

  ImGuiWindow* tooltip = FindTooltipWindow();
  ASSERT_NE(tooltip, nullptr);
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  EXPECT_LE(tooltip->Pos.x + tooltip->Size.x,
            item_min.x - gap + kTooltipEdgeSlackPx)
      << "tooltip must end before the anchor";
}

// 左侧没有空间时通用 tooltip 放到右侧。
TEST(NodeDescription, ItemTooltipFallsBackToRight) {
  ScopedImGui imgui_scope;
  ImGuiStyle& style = ImGui::GetStyle();
  style.WindowPadding = ImVec2(16.0f, 16.0f);
  style.WindowBorderSize = 1.0f;
  style.ItemSpacing.x = 8.0f;
  constexpr float kNameX = 4.0f;
  constexpr float kNameY = 80.0f;
  constexpr float kMouseX = 700.0f;
  constexpr const char* kHelp = "Short help.";

  ImGuiIO& io = ImGui::GetIO();
  io.AddMousePosEvent(kMouseX, kNameY);
  ImGui::NewFrame();
  ImGui::Begin("Host");
  ImGui::SetCursorScreenPos(ImVec2(kNameX, kNameY));
  ImGui::TextUnformatted("value");
  const ImVec2 item_min = ImGui::GetItemRectMin();
  const ImVec2 item_max = ImGui::GetItemRectMax();
  ShowTooltipAt(kHelp, kDescriptionTooltipWrapWidthEpx, item_min, item_max);
  ImGui::End();
  ImGui::EndFrame();

  ImGuiWindow* tooltip = FindTooltipWindow();
  ASSERT_NE(tooltip, nullptr);
  EXPECT_GT(tooltip->Pos.x, item_max.x)
      << "no left room should place the tooltip to the right, not over the item";
}

// 浮动预览优先放在视图右侧。
TEST(NodeDescription, HoverPreviewPrefersRightOfView) {
  ScopedImGui imgui_scope;
  ImGuiStyle& style = ImGui::GetStyle();
  style.WindowPadding = ImVec2(16.0f, 16.0f);
  style.WindowBorderSize = 1.0f;
  style.ItemSpacing.x = 8.0f;
  constexpr float kHostX = 100.0f;
  constexpr float kHostY = 80.0f;
  constexpr float kHostW = 400.0f;
  constexpr float kHostH = 300.0f;
  const ImVec2 host_min(kHostX, kHostY);
  const ImVec2 host_max(kHostX + kHostW, kHostY + kHostH);

  ImGuiWindow* tooltip = nullptr;
  for (int frame = 0; frame < 3; ++frame) {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(host_min);
    ImGui::SetNextWindowSize(ImVec2(kHostW, kHostH));
    ImGui::Begin("Host");
    ImGui::SetCursorScreenPos(ImVec2(kHostX + 40.0f, kHostY + 80.0f));
    ImGui::TextUnformatted("value");
    const ImVec2 item_min = ImGui::GetItemRectMin();
    const ImVec2 item_max = ImGui::GetItemRectMax();
    ShowHoverPreview("Title", "meta", "Preview body text.", item_min, item_max,
                     host_min, host_max);
    ImGui::End();
    ImGui::EndFrame();
    tooltip = FindTooltipWindow();
  }
  ASSERT_NE(tooltip, nullptr);
  EXPECT_GE(tooltip->Pos.x, host_max.x)
      << "preview should sit to the right of the view";
}

// 右侧放不下时浮动预览翻到视图左侧。
TEST(NodeDescription, HoverPreviewFlipsLeftWhenRightBlocked) {
  ScopedImGui imgui_scope;
  ImGuiStyle& style = ImGui::GetStyle();
  style.WindowPadding = ImVec2(16.0f, 16.0f);
  style.WindowBorderSize = 1.0f;
  style.ItemSpacing.x = 8.0f;
  constexpr float kHostX = 800.0f;
  constexpr float kHostY = 80.0f;
  constexpr float kHostW = 390.0f;
  constexpr float kHostH = 300.0f;
  const ImVec2 host_min(kHostX, kHostY);
  const ImVec2 host_max(kHostX + kHostW, kHostY + kHostH);

  ImGuiWindow* tooltip = nullptr;
  for (int frame = 0; frame < 3; ++frame) {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(host_min);
    ImGui::SetNextWindowSize(ImVec2(kHostW, kHostH));
    ImGui::Begin("Host");
    ImGui::SetCursorScreenPos(ImVec2(kHostX + 40.0f, kHostY + 80.0f));
    ImGui::TextUnformatted("value");
    const ImVec2 item_min = ImGui::GetItemRectMin();
    const ImVec2 item_max = ImGui::GetItemRectMax();
    ShowHoverPreview("Title", "meta", "Preview body text.", item_min, item_max,
                     host_min, host_max);
    ImGui::End();
    ImGui::EndFrame();
    tooltip = FindTooltipWindow();
  }
  ASSERT_NE(tooltip, nullptr);
  EXPECT_LE(tooltip->Pos.x + tooltip->Size.x, host_min.x + 1.0f)
      << "no right room should flip the preview to the left of the view";
}

TEST(NodeDescription, DeletingNodeDropsUnsavedRemark) {
  tg::Controller controller;
  controller.registerNodeType<PickDescriptionTestNode>(
      "Int", "Math", tg::NodeTypeText{});
  Ui ui(controller);
  auto graph = std::make_shared<tg::Graph>("Notes");
  controller.addGraph(graph);
  const std::shared_ptr<tg::Node> node = controller.createNode("Int");
  ASSERT_NE(node, nullptr);
  graph->addNode(node);
  constexpr const char* kUnsaved = "unsaved note";
  UiTestPeer::BeginNodeRemarkEdit(ui, node.get(), kUnsaved);

  UiTestPeer::RemoveNodeFromUi(ui, graph, node);
  EXPECT_FALSE(UiTestPeer::IsRemarkEditing(ui));
  EXPECT_EQ(UiTestPeer::RemarkEditNode(ui), nullptr);

  const std::shared_ptr<tg::Node> replacement = controller.createNode("Int");
  ASSERT_NE(replacement, nullptr);
  graph->addNode(replacement);
  UiTestPeer::CommitRemarkEdit(ui);
  EXPECT_TRUE(node->remark().empty());
  EXPECT_TRUE(replacement->remark().empty());
}

TEST(NodeDescription, UndoRemoveDropsUnsavedRemark) {
  tg::Controller controller;
  controller.registerNodeType<PickDescriptionTestNode>(
      "Int", "Math", tg::NodeTypeText{});
  Ui ui(controller);
  auto graph = std::make_shared<tg::Graph>("Notes");
  controller.addGraph(graph);
  const std::shared_ptr<tg::Node> node = controller.createNode("Int");
  ASSERT_NE(node, nullptr);
  graph->addNode(node);
  UiTestPeer::BeginNodeRemarkEdit(ui, node.get(), "unsaved note");

  ASSERT_TRUE(UiTestPeer::RemoveNodeViaUndo(ui, *graph, node->getName()));
  EXPECT_FALSE(UiTestPeer::IsRemarkEditing(ui));
  EXPECT_EQ(UiTestPeer::RemarkEditNode(ui), nullptr);
}

TEST(NodeDescription, DeletingGraphDropsUnsavedNodeRemark) {
  tg::Controller controller;
  controller.registerNodeType<PickDescriptionTestNode>(
      "Int", "Math", tg::NodeTypeText{});
  Ui ui(controller);
  auto graph = std::make_shared<tg::Graph>("Notes");
  controller.addGraph(graph);
  const std::shared_ptr<tg::Node> node = controller.createNode("Int");
  ASSERT_NE(node, nullptr);
  graph->addNode(node);
  UiTestPeer::BeginNodeRemarkEdit(ui, node.get(), "unsaved note");

  UiTestPeer::RemoveGraphFromUi(ui, graph);
  EXPECT_FALSE(UiTestPeer::IsRemarkEditing(ui));
  EXPECT_EQ(UiTestPeer::RemarkEditNode(ui), nullptr);
}

TEST(TooltipPlacement, PrefersLeftWhenItFits) {
  EXPECT_EQ(ChooseTooltipSide(200.0f, 200.0f, 150.0f, 140.0f),
            TooltipSide::Left);
}

TEST(TooltipPlacement, FallsBackToRight) {
  EXPECT_EQ(ChooseTooltipSide(100.0f, 300.0f, 150.0f, 140.0f),
            TooltipSide::Right);
}

TEST(TooltipPlacement, ShrinksToLargerSideBeforeOverlay) {
  // 两侧都放不下自然宽度；较大侧仍能容纳最小宽，收缩过去而不是遮挡。
  EXPECT_EQ(ChooseTooltipSide(80.0f, 260.0f, 300.0f, 140.0f),
            TooltipSide::Right);
  EXPECT_EQ(ChooseTooltipSide(260.0f, 80.0f, 300.0f, 140.0f),
            TooltipSide::Left);
}

TEST(TooltipPlacement, OverlaysWhenBothSidesTooNarrow) {
  EXPECT_EQ(ChooseTooltipSide(60.0f, 100.0f, 300.0f, 140.0f),
            TooltipSide::Overlay);
}

TEST(TooltipPlacement, WrapRespectsRequestedAndAvailable) {
  // 可用宽减 chrome 后不超过请求宽。
  EXPECT_FLOAT_EQ(
      TooltipWrapWidth(TooltipSide::Left, 200.0f, 50.0f, 320.0f, 20.0f),
      180.0f);
  EXPECT_FLOAT_EQ(
      TooltipWrapWidth(TooltipSide::Right, 50.0f, 500.0f, 320.0f, 20.0f),
      320.0f);
  // 遮挡时保持请求宽。
  EXPECT_FLOAT_EQ(
      TooltipWrapWidth(TooltipSide::Overlay, 10.0f, 10.0f, 320.0f, 20.0f),
      320.0f);
}
