// ui 测试：Node Catalog 的右键焦点。
// 覆盖 AVAILABLE / MY CATALOG 左右键选中、popup 路由、根行与 chevron 行为。

#include "Ui.hpp"

#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

struct UiTestPeer {
  static void ShowNodeCatalogView(Ui& ui) {
    ui._focus.ShowPrimarySideBar(PrimarySideBarView::NodeCatalog);
  }
  static const NodeCatalogFocus& Focus(const Ui& ui) { return ui._catalog_focus; }
  static NodeCatalogPath AddTarget(const Ui& ui) {
    return SelectedCatalogFolder(ui._catalog, ui._catalog_focus);
  }
  static const std::unordered_set<std::string>& CatalogCollapsed(
      const Ui& ui) {
    return ui._catalog_collapsed;
  }
  static void ShowPrimarySideBar(
      Ui& ui, const std::vector<std::shared_ptr<tg::Graph>>& graphs,
      std::shared_ptr<tg::Node>& selected_node, bool& explorer_focused) {
    ui.ShowPrimarySideBar(graphs, selected_node, explorer_focused);
  }
};

namespace {

constexpr float kDisplayWidth = 1600.0f;
constexpr float kDisplayHeight = 1000.0f;
constexpr float kSidebarWidth = 360.0f;
constexpr float kSidebarHeight = 900.0f;
constexpr float kHalf = 0.5f;

class CatalogFocusTestNode : public tg::Node {
 public:
  static constexpr const char* kTypeId = "Int";
  CatalogFocusTestNode() { setTypeId(kTypeId); }

  std::shared_ptr<tg::NodeData> getOutPortData(unsigned int) override {
    return nullptr;
  }

  void onSetInPortData(unsigned int, std::shared_ptr<tg::NodeData>) override {}
};

struct ScopedImGui {
  ScopedImGui() {
    previous = ImGui::GetCurrentContext();
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(kDisplayWidth, kDisplayHeight);
    io.DeltaTime = 1.0f / 60.0f;
    // 无渲染后端：声明支持动态字体纹理，避免 NewFrame 要求预建 atlas。
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.Fonts->AddFontDefault();
    // 测试不写 imgui.ini，避免在仓库根目录留下运行产物。
    io.IniFilename = nullptr;
    tg::ui::SetLanguage(tg::ui::Language::English);
  }
  ~ScopedImGui() {
    ImGui::DestroyContext();
    if (previous != nullptr) {
      ImGui::SetCurrentContext(previous);
    }
  }
  ImGuiContext* previous = nullptr;
};

struct FocusHarness {
  ScopedImGui imgui;
  tg::Controller controller;
  std::unique_ptr<Ui> ui;
  std::shared_ptr<tg::Node> selected_node;
  bool explorer_focused = false;

  FocusHarness() {
    controller.registerNodeType<CatalogFocusTestNode>(
        "Int", "Math", tg::NodeTypeText{"数学", "", "", ""});
    ui = std::make_unique<Ui>(controller);
    UiTestPeer::ShowNodeCatalogView(*ui);
  }

  Ui& GetUi() { return *ui; }

  const std::vector<std::shared_ptr<tg::Graph>>& graphs() const {
    return controller.getGraphs();
  }

  void Pump() {
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(kSidebarWidth, kSidebarHeight),
                             ImGuiCond_Always);
    UiTestPeer::ShowPrimarySideBar(*ui, graphs(), selected_node,
                                   explorer_focused);
    ImGui::EndFrame();
  }
};

ImGuiWindow* FindPane(const char* name_part) {
  ImGuiContext& context = *ImGui::GetCurrentContext();
  for (int i = 0; i < context.Windows.Size; ++i) {
    ImGuiWindow* window = context.Windows[i];
    if (std::string(window->Name).find(name_part) != std::string::npos) {
      return window;
    }
  }
  return nullptr;
}

float MyCatalogRowCenter(const ImGuiWindow* pane, int row_index) {
  const float row_height = kExplorerTreeRowHeightEpx * UiScale();
  return pane->DC.CursorStartPos.y +
         row_height * (static_cast<float>(row_index) + kHalf);
}

// 从上到下扫描 hover 行，返回最后一个非空 hover 行的中心。
float AvailableLastRowCenter(FocusHarness& harness, ImGuiWindow* pane) {
  ImGuiIO& io = ImGui::GetIO();
  const float x = pane->Pos.x + pane->Size.x * kHalf;
  const float start_y = pane->DC.CursorStartPos.y;
  const float end_y = pane->Pos.y + pane->Size.y;
  float band_start = 0.0f;
  float last_center = 0.0f;
  ImGuiID last_id = 0;
  for (float y = start_y; y < end_y; y += 1.0f) {
    io.AddMousePosEvent(x, y);
    harness.Pump();
    const ImGuiID hovered = ImGui::GetCurrentContext()->HoveredId;
    if (hovered != last_id) {
      if (last_id != 0) {
        last_center = (band_start + y - 1.0f) * kHalf;
      }
      band_start = y;
      last_id = hovered;
    }
  }
  if (last_id != 0) {
    last_center = (band_start + end_y - 1.0f) * kHalf;
  }
  return last_center;
}

ImGuiID PopupIdForPath(const ImGuiWindow* pane,
                       const std::vector<std::string>& path_keys,
                       const char* str_id) {
  ImGuiID seed = pane->ID;
  for (const std::string& key : path_keys) {
    seed = ImHashStr(key.c_str(), 0, seed);
  }
  return ImHashStr(str_id, 0, seed);
}

ImGuiID LastPopupId() {
  ImGuiContext& context = *ImGui::GetCurrentContext();
  if (context.OpenPopupStack.Size == 0) {
    return 0;
  }
  return context.OpenPopupStack.back().PopupId;
}

void ClickAt(FocusHarness& harness, ImGuiMouseButton button, float x, float y) {
  ImGuiIO& io = ImGui::GetIO();
  io.AddMousePosEvent(x, y);
  harness.Pump();
  io.AddMouseButtonEvent(button, true);
  harness.Pump();
  io.AddMouseButtonEvent(button, false);
  harness.Pump();
}

void RightClickAt(FocusHarness& harness, float x, float y) {
  ClickAt(harness, ImGuiMouseButton_Right, x, y);
}

void LeftClickAt(FocusHarness& harness, float x, float y) {
  ClickAt(harness, ImGuiMouseButton_Left, x, y);
}

}  // namespace

TEST(NodeCatalogFocusImGui, RightClickNodeFocusesNodeNotParent) {
  FocusHarness harness;
  harness.Pump();
  ImGuiWindow* my = FindPane("##CatalogMy");
  ASSERT_NE(my, nullptr);

  const float x = my->Pos.x + my->Size.x * kHalf;
  const float folder_y = MyCatalogRowCenter(my, 1);
  const float node_y = MyCatalogRowCenter(my, 2);

  LeftClickAt(harness, x, folder_y);
  ASSERT_EQ(UiTestPeer::Focus(harness.GetUi()).selected_folder,
            (NodeCatalogPath{0}));

  RightClickAt(harness, x, node_y);
  const NodeCatalogFocus& focus = UiTestPeer::Focus(harness.GetUi());
  EXPECT_EQ(focus.selected_node_type, "Int");
  EXPECT_EQ(focus.selected_folder, (NodeCatalogPath{0}));
  EXPECT_TRUE(CatalogNodeRowSelected(focus, "Int"));
  EXPECT_FALSE(CatalogFolderRowSelected(focus, {0}))
      << "右键节点后焦点不应留在父分类";

  const std::vector<std::string> folder_path = {NodeCatalogPathKey({0})};
  const std::vector<std::string> node_path = {
      NodeCatalogPathKey({0}), NodeCatalogPathKey({0, 0})};
  const ImGuiID node_popup =
      PopupIdForPath(my, node_path, "CatalogNodeContext");
  const ImGuiID folder_popup =
      PopupIdForPath(my, folder_path, "CatalogFolderContext");
  EXPECT_EQ(LastPopupId(), node_popup);
  EXPECT_NE(LastPopupId(), folder_popup);
}

TEST(NodeCatalogFocusImGui, RightClickFolderFocusesFolder) {
  FocusHarness harness;
  harness.Pump();
  ImGuiWindow* my = FindPane("##CatalogMy");
  ASSERT_NE(my, nullptr);

  const float x = my->Pos.x + my->Size.x * kHalf;
  RightClickAt(harness, x, MyCatalogRowCenter(my, 1));

  const NodeCatalogFocus& focus = UiTestPeer::Focus(harness.GetUi());
  EXPECT_TRUE(focus.selected_node_type.empty());
  EXPECT_EQ(focus.selected_folder, (NodeCatalogPath{0}));
  EXPECT_TRUE(CatalogFolderRowSelected(focus, {0}));

  const std::vector<std::string> folder_path = {NodeCatalogPathKey({0})};
  EXPECT_EQ(LastPopupId(),
            PopupIdForPath(my, folder_path, "CatalogFolderContext"));
}

TEST(NodeCatalogFocusImGui, RightClickAvailableFocusesAvailableRow) {
  FocusHarness harness;
  harness.Pump();
  ImGuiWindow* available = FindPane("##CatalogAvailable");
  ASSERT_NE(available, nullptr);

  const float x = available->Pos.x + available->Size.x * kHalf;
  const float row_y = AvailableLastRowCenter(harness, available);
  RightClickAt(harness, x, row_y);

  const NodeCatalogFocus& focus = UiTestPeer::Focus(harness.GetUi());
  EXPECT_EQ(focus.selected_available_type, "Int");
  EXPECT_TRUE(focus.selected_node_type.empty());
  EXPECT_TRUE(focus.selected_folder.empty());
  EXPECT_TRUE(AvailableRowSelected(focus, "Int"));

  EXPECT_EQ(LastPopupId(),
            PopupIdForPath(available, {"Int"}, "CatalogAvailableContext"));
}

TEST(NodeCatalogFocusImGui, LeftClickSelectsNodeLikeRightClick) {
  FocusHarness harness;
  harness.Pump();
  ImGuiWindow* my = FindPane("##CatalogMy");
  ASSERT_NE(my, nullptr);

  const float x = my->Pos.x + my->Size.x * kHalf;
  LeftClickAt(harness, x, MyCatalogRowCenter(my, 2));

  const NodeCatalogFocus& focus = UiTestPeer::Focus(harness.GetUi());
  EXPECT_EQ(focus.selected_node_type, "Int");
  EXPECT_FALSE(CatalogFolderRowSelected(focus, {0}));
}

TEST(NodeCatalogFocusImGui, LeftClickSelectsFolderLikeRightClick) {
  FocusHarness harness;
  harness.Pump();
  ImGuiWindow* my = FindPane("##CatalogMy");
  ASSERT_NE(my, nullptr);

  const float x = my->Pos.x + my->Size.x * kHalf;
  LeftClickAt(harness, x, MyCatalogRowCenter(my, 1));

  const NodeCatalogFocus& focus = UiTestPeer::Focus(harness.GetUi());
  EXPECT_TRUE(focus.selected_node_type.empty());
  EXPECT_TRUE(CatalogFolderRowSelected(focus, {0}));
}

TEST(NodeCatalogFocusImGui, LeftClickSelectsAvailableLikeRightClick) {
  FocusHarness harness;
  harness.Pump();
  ImGuiWindow* available = FindPane("##CatalogAvailable");
  ASSERT_NE(available, nullptr);

  const float x = available->Pos.x + available->Size.x * kHalf;
  const float row_y = AvailableLastRowCenter(harness, available);
  LeftClickAt(harness, x, row_y);

  EXPECT_EQ(UiTestPeer::Focus(harness.GetUi()).selected_available_type, "Int");
}

TEST(NodeCatalogFocusImGui, RightClickChevronDoesNotToggleFolder) {
  FocusHarness harness;
  harness.Pump();
  ImGuiWindow* my = FindPane("##CatalogMy");
  ASSERT_NE(my, nullptr);

  const float row_height = kExplorerTreeRowHeightEpx * UiScale();
  const float chevron_x =
      my->DC.CursorStartPos.x +
      (kExplorerTreeBasePaddingEpx + kExplorerTreeIndentEpx) * UiScale() +
      kExplorerTreeChevronBoxEpx * UiScale() * kHalf;
  const float folder_y =
      my->DC.CursorStartPos.y + row_height * (1.0f + kHalf);
  RightClickAt(harness, chevron_x, folder_y);

  EXPECT_TRUE(CatalogFolderRowSelected(UiTestPeer::Focus(harness.GetUi()), {0}));
  EXPECT_TRUE(UiTestPeer::CatalogCollapsed(harness.GetUi()).empty());
}

TEST(NodeCatalogFocusImGui, RootLeftClickClearsMyCatalogFocus) {
  FocusHarness harness;
  harness.Pump();
  ImGuiWindow* my = FindPane("##CatalogMy");
  ImGuiWindow* available = FindPane("##CatalogAvailable");
  ASSERT_NE(my, nullptr);
  ASSERT_NE(available, nullptr);

  const float available_x = available->Pos.x + available->Size.x * kHalf;
  const float available_y = AvailableLastRowCenter(harness, available);
  LeftClickAt(harness, available_x, available_y);
  ASSERT_EQ(UiTestPeer::Focus(harness.GetUi()).selected_available_type, "Int");

  const float my_x = my->Pos.x + my->Size.x * kHalf;
  LeftClickAt(harness, my_x, MyCatalogRowCenter(my, 0));

  const NodeCatalogFocus& focus = UiTestPeer::Focus(harness.GetUi());
  EXPECT_TRUE(focus.selected_node_type.empty());
  EXPECT_TRUE(focus.selected_folder.empty());
  EXPECT_EQ(focus.selected_available_type, "Int");
}

TEST(NodeCatalogFocusImGui, RightClickRootKeepsMyCatalogFocus) {
  FocusHarness harness;
  harness.Pump();
  ImGuiWindow* my = FindPane("##CatalogMy");
  ASSERT_NE(my, nullptr);

  const float x = my->Pos.x + my->Size.x * kHalf;
  LeftClickAt(harness, x, MyCatalogRowCenter(my, 2));
  RightClickAt(harness, x, MyCatalogRowCenter(my, 0));

  const NodeCatalogFocus& focus = UiTestPeer::Focus(harness.GetUi());
  EXPECT_EQ(focus.selected_node_type, "Int");
  EXPECT_EQ(focus.selected_folder, (NodeCatalogPath{0}));
  EXPECT_EQ(LastPopupId(),
            PopupIdForPath(my, {}, "CatalogRootContext"));
}

TEST(NodeCatalogFocusImGui, AvailableClickKeepsMyCatalogAddTarget) {
  FocusHarness harness;
  harness.Pump();
  ImGuiWindow* my = FindPane("##CatalogMy");
  ImGuiWindow* available = FindPane("##CatalogAvailable");
  ASSERT_NE(my, nullptr);
  ASSERT_NE(available, nullptr);

  const float my_x = my->Pos.x + my->Size.x * kHalf;
  LeftClickAt(harness, my_x, MyCatalogRowCenter(my, 2));
  ASSERT_EQ(UiTestPeer::AddTarget(harness.GetUi()), (NodeCatalogPath{0}));

  const float available_x = available->Pos.x + available->Size.x * kHalf;
  const float available_y = AvailableLastRowCenter(harness, available);
  RightClickAt(harness, available_x, available_y);

  EXPECT_EQ(UiTestPeer::Focus(harness.GetUi()).selected_available_type, "Int");
  EXPECT_EQ(UiTestPeer::AddTarget(harness.GetUi()), (NodeCatalogPath{0}));
}
