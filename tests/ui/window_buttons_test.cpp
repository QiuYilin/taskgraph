// ui 测试：所有可关闭窗口的标题栏 / 页签按钮是否还在。
// 关闭按钮是否存在由 ImGuiWindow::HasCloseButton 决定；停靠页签的 X 读同一字段。

#define IMGUI_DEFINE_MATH_OPERATORS
#include "EditorTabs.hpp"
#include "MonitorWindows.hpp"
#include "Ui.hpp"
#include "WorkbenchDockingModel.hpp"

#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <memory>
#include <string>
#include <vector>

// 测试专用访问：真正调用各停靠窗口的绘制函数。
struct UiTestPeer {
  static WorkbenchParts& Parts(Ui& ui) { return ui._parts; }
  static void ShowSecondarySideBar(
      Ui& ui, const std::vector<std::shared_ptr<tg::Graph>>& graphs) {
    ui.ShowSecondarySideBar(graphs, nullptr);
  }
  static void ShowNodeDescriptionPanel(
      Ui& ui, const std::shared_ptr<tg::Node>& selected_node) {
    ui.ShowNodeDescriptionPanel(selected_node);
  }
  static void ShowPrimarySideBar(
      Ui& ui, const std::vector<std::shared_ptr<tg::Graph>>& graphs,
      std::shared_ptr<tg::Node>& selected_node, bool& explorer_focused) {
    ui.ShowPrimarySideBar(graphs, selected_node, explorer_focused);
  }
  static void ShowEditorArea(Ui& ui) { ui.ShowEditorArea(); }
  static void ShowPanelView(Ui& ui, const std::string& panel_id) {
    ui.ShowPanelView(panel_id);
  }
};

namespace {

struct ScopedImGui {
  ScopedImGui() {
    previous = ImGui::GetCurrentContext();
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(1600.0f, 1000.0f);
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

ImGuiWindow* WindowNamed(const std::string& name) {
  return ImGui::FindWindowByName(name.c_str());
}

bool HasCloseButton(const std::string& name) {
  const ImGuiWindow* window = WindowNamed(name);
  return window != nullptr && window->HasCloseButton;
}

bool SpecsContain(const std::vector<WorkbenchDockableSpec>& specs,
                  const std::string& label) {
  for (const WorkbenchDockableSpec& spec : specs) {
    if (spec.label == label) {
      return true;
    }
  }
  return false;
}

WorkbenchDockingState StateFromParts(const WorkbenchParts& parts) {
  WorkbenchDockingState state;
  state.primary_visible = parts.primary_sidebar_visible;
  state.secondary_visible = parts.secondary_sidebar_visible;
  state.properties_visible = parts.properties_visible;
  state.description_visible = parts.description_visible;
  state.panel_visible = parts.panel_visible;
  return state;
}

void DrawSecondarySideBarTabs(Ui& ui,
                              const std::vector<std::shared_ptr<tg::Graph>>&
                                  graphs) {
  UiTestPeer::ShowSecondarySideBar(ui, graphs);
  UiTestPeer::ShowNodeDescriptionPanel(ui, nullptr);
}

}  // namespace

TEST(WindowButtons, SecondarySideBarTabsHaveCloseButtons) {
  ScopedImGui imgui_scope;
  tg::Controller controller;
  Ui ui(controller);
  const auto& graphs = controller.getGraphs();

  ImGui::NewFrame();
  DrawSecondarySideBarTabs(ui, graphs);
  ImGui::EndFrame();

  EXPECT_TRUE(HasCloseButton(tg::ui::PropertiesWindowName()))
      << "Properties tab keeps its close button";
  EXPECT_TRUE(HasCloseButton(tg::ui::NodeDescriptionWindowName()))
      << "Description tab keeps its close button";
}

TEST(WindowButtons, ClosingOneSideBarTabKeepsTheOther) {
  ScopedImGui imgui_scope;
  tg::Controller controller;
  Ui ui(controller);
  const auto& graphs = controller.getGraphs();
  WorkbenchParts& parts = UiTestPeer::Parts(ui);

  ImGui::NewFrame();
  DrawSecondarySideBarTabs(ui, graphs);
  ImGui::EndFrame();

  ui.SetPropertiesVisible(false);
  EXPECT_TRUE(parts.secondary_sidebar_visible)
      << "Description keeps the secondary sidebar visible";
  const std::vector<WorkbenchDockableSpec> after_properties =
      MakeWorkbenchDockableSpecs(StateFromParts(parts), parts.panel_views);
  EXPECT_FALSE(SpecsContain(after_properties, tg::ui::PropertiesWindowName()));
  EXPECT_TRUE(
      SpecsContain(after_properties, tg::ui::NodeDescriptionWindowName()));

  ImGui::NewFrame();
  DrawSecondarySideBarTabs(ui, graphs);
  ImGui::EndFrame();
  EXPECT_TRUE(HasCloseButton(tg::ui::NodeDescriptionWindowName()))
      << "Description is untouched after Properties closes";
  const ImGuiWindow* properties = WindowNamed(tg::ui::PropertiesWindowName());
  ASSERT_NE(properties, nullptr);
  EXPECT_NE(properties->LastFrameActive, ImGui::GetFrameCount())
      << "Properties is no longer submitted";

  ui.SetDescriptionVisible(false);
  EXPECT_FALSE(parts.secondary_sidebar_visible);
  EXPECT_FALSE(parts.properties_visible);
  EXPECT_FALSE(parts.description_visible);

  ASSERT_TRUE(ui.ExecuteCommand("view.toggleProperties"));
  EXPECT_TRUE(parts.properties_visible);
  EXPECT_TRUE(parts.secondary_sidebar_visible);
  EXPECT_FALSE(parts.description_visible);

  ASSERT_TRUE(ui.ExecuteCommand("view.toggleDescription"));
  EXPECT_TRUE(parts.description_visible);
  EXPECT_TRUE(parts.secondary_sidebar_visible);

  ASSERT_TRUE(ui.ExecuteCommand("view.toggleProperties"));
  EXPECT_FALSE(parts.properties_visible);
  EXPECT_TRUE(parts.secondary_sidebar_visible)
      << "Description still keeps the region open";

  ASSERT_TRUE(ui.ExecuteCommand("view.toggleDescription"));
  EXPECT_FALSE(parts.secondary_sidebar_visible);
}

TEST(WindowButtons, DockableWindowsCloseButtonMatrix) {
  ScopedImGui imgui_scope;
  tg::Controller controller;
  Ui ui(controller);
  const auto& graphs = controller.getGraphs();
  std::shared_ptr<tg::Node> selected_node;
  bool explorer_focused = false;

  PanelView notes;
  notes.id = "notes";
  notes.title = "Notes";
  notes.docking_id = "notes";
  notes.order = 1;
  notes.draw = [] {};
  ui.AddPanelView(std::move(notes));

  ImGui::NewFrame();
  UiTestPeer::ShowPrimarySideBar(ui, graphs, selected_node, explorer_focused);
  UiTestPeer::ShowEditorArea(ui);
  DrawSecondarySideBarTabs(ui, graphs);
  UiTestPeer::ShowPanelView(ui, kOutputPanelId);
  UiTestPeer::ShowPanelView(ui, "notes");
  ImGui::EndFrame();

  EXPECT_FALSE(HasCloseButton(tg::ui::ProjectWindowName()))
      << "primary sidebar has no tab close button";
  EXPECT_FALSE(HasCloseButton(tg::ui::CanvasWindowName()))
      << "editor area has no outer tab close button";
  EXPECT_TRUE(HasCloseButton(tg::ui::PropertiesWindowName()));
  EXPECT_TRUE(HasCloseButton(tg::ui::NodeDescriptionWindowName()));
  EXPECT_TRUE(HasCloseButton(tg::ui::OutputWindowName()))
      << "Output tab is closable";
  EXPECT_FALSE(HasCloseButton(tg::ui::LocalizedWindowName("Notes", "notes")))
      << "other panel tabs do not expose a dead close button";
}

TEST(WindowButtons, EditorTabsHaveCloseButtons) {
  ScopedImGui imgui_scope;
  auto graph = std::make_shared<tg::Graph>("Graph");
  const std::vector<std::shared_ptr<tg::Graph>> graphs = {graph};

  WorkbenchFocus focus;
  focus.OpenWelcomeInEditor();
  focus.OpenKeyboardShortcuts();
  focus.OpenGraphInEditor(graph, graphs);

  EditorTabsContext context;
  context.focus = &focus;
  int submitted_active = -1;
  float tab_bar_height = 0.0f;
  context.submitted_active = &submitted_active;
  context.tab_bar_height = &tab_bar_height;
  context.sync_graph = [](const std::shared_ptr<tg::Graph>&) {};
  context.close_editor = [](int) {};
  context.toggle_show_type_names = [] {};

  // 第一帧建 tab，第二帧让 tab bar 结算。
  for (int frame = 0; frame < 2; ++frame) {
    ImGui::NewFrame();
    ImGui::SetNextWindowSize(ImVec2(1000.0f, 400.0f));
    ImGui::Begin("EditorTabsHost");
    ::DrawEditorTabs(context);
    ImGui::End();
    ImGui::EndFrame();
  }

  // 只检查编辑区页签栏；帧间池里可能还留着上一帧的旧 tab bar。
  ImGuiWindow* host = WindowNamed("EditorTabsHost");
  ASSERT_NE(host, nullptr);
  ImGuiTabBar* tab_bar = ImGui::TabBarFindByID(host->GetID("##EditorTabs"));
  ASSERT_NE(tab_bar, nullptr) << "editor tab bar was created";
  ASSERT_EQ(tab_bar->Tabs.Size, 3)
      << "Welcome, Keyboard Shortcuts and Graph";
  for (int tab_index = 0; tab_index < tab_bar->Tabs.Size; ++tab_index) {
    EXPECT_EQ(tab_bar->Tabs[tab_index].Flags & ImGuiTabItemFlags_NoCloseButton,
              0)
        << "editor tab keeps its close button";
  }
}

TEST(WindowButtons, FloatingAndMonitorWindowsHaveCloseButtons) {
  ScopedImGui imgui_scope;
  tg::Controller controller;

  std::vector<ViewWindow> windows(1);
  windows[0].id = "notes";
  windows[0].title = "Notes";
  windows[0].open = true;
  windows[0].draw = [] {};
  ImGui::NewFrame();
  ShowFloatingWindows(windows);
  ImGui::EndFrame();
  EXPECT_TRUE(HasCloseButton(tg::ui::LocalizedWindowName("Notes", "notes")))
      << "floating view keeps its title bar close button";

  MonitorView kind;
  kind.id = "custom";
  kind.title = "Custom Monitor";
  const std::vector<MonitorView> kinds = {kind};
  UiSession session;
  MonitorWorkspace workspace;
  workspace.Restore(kinds, session);
  ASSERT_TRUE(workspace.CreateTab("custom", kinds));
  ASSERT_EQ(workspace.windows().size(), std::size_t{1});
  ASSERT_EQ(workspace.windows()[0].tabs.instances().size(), std::size_t{1});

  const MonitorInstance& instance = workspace.windows()[0].tabs.instances()[0];
  MonitorWindowsState state;
  MonitorWindowsHost host{controller, workspace, kinds, nullptr, ScreenRect{}};
  ImGui::NewFrame();
  ShowMonitorWindows(state, host);
  ImGui::EndFrame();
  EXPECT_TRUE(
      HasCloseButton(tg::ui::LocalizedWindowName(instance.title, instance.id)))
      << "monitor window keeps its title bar close button";
}
