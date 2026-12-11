// ui 测试：工作台停靠声明式模型。
// 覆盖 split 顺序/比例/flags、可见性、最大化和 dockable spec。

#include "WorkbenchDockingModel.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

PanelView MakePanel(std::string id, std::string title, int order) {
  PanelView view;
  view.id = std::move(id);
  view.title = std::move(title);
  view.docking_id = view.id;
  view.order = order;
  return view;
}

WorkbenchDockingState AllVisibleState() {
  WorkbenchDockingState state;
  state.activity_visible = false;
  state.work_width = 1200.0f;
  state.dock_width = 1200.0f;
  return state;
}

}  // namespace

TEST(WorkbenchDockingModel, AllVisibleSplits) {
  const WorkbenchDockingState state = AllVisibleState();
  const std::vector<HelloImGui::DockingSplit> splits =
      MakeWorkbenchDockingSplits(state);

  ASSERT_EQ(splits.size(), 4u) << "primary, secondary, description, panel";
  EXPECT_EQ(splits[0].initialDock, kMainDockSpaceName);
  EXPECT_EQ(splits[0].newDock, kPrimarySidebarDockSpaceName);
  EXPECT_EQ(splits[0].direction, ImGuiDir_Left);
  EXPECT_FLOAT_EQ(splits[0].ratio, PrimarySidebarWidthRatio());
  EXPECT_NE(splits[0].nodeFlags & ImGuiDockNodeFlags_NoTabBar, 0)
      << "primary sidebar hides tab bar";
  EXPECT_NE(splits[0].nodeFlags & ImGuiDockNodeFlags_NoDockingOverMe, 0)
      << "primary sidebar rejects docked tabs";

  EXPECT_EQ(splits[1].initialDock, kMainDockSpaceName);
  EXPECT_EQ(splits[1].newDock, kPropertiesDockSpaceName);
  EXPECT_EQ(splits[1].direction, ImGuiDir_Right);
  EXPECT_FLOAT_EQ(splits[1].ratio, SecondarySidebarWidthRatio());
  EXPECT_NE(splits[1].nodeFlags & ImGuiDockNodeFlags_NoWindowMenuButton, 0)
      << "properties hides menu button";

  // 辅助侧栏上下分栏：Properties 上、Description 下。
  EXPECT_EQ(splits[2].initialDock, kPropertiesDockSpaceName);
  EXPECT_EQ(splits[2].newDock, kDescriptionDockSpaceName);
  EXPECT_EQ(splits[2].direction, ImGuiDir_Down);
  EXPECT_FLOAT_EQ(splits[2].ratio, DescriptionPaneHeightRatio());

  EXPECT_EQ(splits[3].initialDock, kMainDockSpaceName);
  EXPECT_EQ(splits[3].newDock, kPanelDockSpaceName);
  EXPECT_EQ(splits[3].direction, ImGuiDir_Down);
  EXPECT_FLOAT_EQ(splits[3].ratio, OutputPaneHeightRatio());
  EXPECT_NE(splits[3].nodeFlags & ImGuiDockNodeFlags_NoWindowMenuButton, 0)
      << "panel hides menu button";
}

TEST(WorkbenchDockingModel, HiddenRegionsDropSplits) {
  WorkbenchDockingState no_primary = AllVisibleState();
  no_primary.primary_visible = false;
  std::vector<HelloImGui::DockingSplit> splits =
      MakeWorkbenchDockingSplits(no_primary);
  ASSERT_EQ(splits.size(), 3u) << "secondary, description, panel remain";
  EXPECT_EQ(splits[0].direction, ImGuiDir_Right);
  EXPECT_EQ(splits[1].direction, ImGuiDir_Down);
  EXPECT_EQ(splits[1].newDock, kDescriptionDockSpaceName);
  EXPECT_EQ(splits[2].direction, ImGuiDir_Down);

  WorkbenchDockingState no_secondary = AllVisibleState();
  no_secondary.secondary_visible = false;
  splits = MakeWorkbenchDockingSplits(no_secondary);
  ASSERT_EQ(splits.size(), 2u);
  EXPECT_EQ(splits[0].direction, ImGuiDir_Left);
  EXPECT_EQ(splits[1].direction, ImGuiDir_Down);

  WorkbenchDockingState no_panel = AllVisibleState();
  no_panel.panel_visible = false;
  splits = MakeWorkbenchDockingSplits(no_panel);
  ASSERT_EQ(splits.size(), 3u);
  EXPECT_EQ(splits[0].direction, ImGuiDir_Left);
  EXPECT_EQ(splits[1].direction, ImGuiDir_Right);
  EXPECT_EQ(splits[2].direction, ImGuiDir_Down);
  EXPECT_EQ(splits[2].newDock, kDescriptionDockSpaceName);
}

TEST(WorkbenchDockingModel, SingleSecondaryPaneSkipsVerticalSplit) {
  WorkbenchDockingState properties_only = AllVisibleState();
  properties_only.description_visible = false;
  std::vector<HelloImGui::DockingSplit> splits =
      MakeWorkbenchDockingSplits(properties_only);
  ASSERT_EQ(splits.size(), 3u) << "no description split";
  EXPECT_EQ(splits[1].newDock, kPropertiesDockSpaceName);
  EXPECT_EQ(splits[2].newDock, kPanelDockSpaceName);

  WorkbenchDockingState description_only = AllVisibleState();
  description_only.properties_visible = false;
  splits = MakeWorkbenchDockingSplits(description_only);
  ASSERT_EQ(splits.size(), 3u) << "no description split";
  EXPECT_EQ(splits[1].newDock, kPropertiesDockSpaceName)
      << "description uses the secondary container when Properties is hidden";
  EXPECT_EQ(splits[2].newDock, kPanelDockSpaceName);
}

TEST(WorkbenchDockingModel, MaximizedHasNoSplitsAndOnlyTargetWindows) {
  std::vector<PanelView> panels;
  panels.push_back(MakePanel("output", "Output", 0));

  WorkbenchDockingState output = AllVisibleState();
  output.maximized = MaximizedView::Output;
  EXPECT_TRUE(MakeWorkbenchDockingSplits(output).empty())
      << "maximized output does not split";

  std::vector<WorkbenchDockableSpec> specs =
      MakeWorkbenchDockableSpecs(output, panels);
  ASSERT_EQ(specs.size(), 1u);
  EXPECT_EQ(specs[0].label, panels[0].window_name());
  EXPECT_EQ(specs[0].dock_space_name, kMainDockSpaceName);
  EXPECT_EQ(specs[0].panel_id, panels[0].id);

  WorkbenchDockingState properties = AllVisibleState();
  properties.maximized = MaximizedView::Properties;
  const std::vector<HelloImGui::DockingSplit> maximized_splits =
      MakeWorkbenchDockingSplits(properties);
  ASSERT_EQ(maximized_splits.size(), 1u)
      << "maximized secondary still splits Properties/Description";
  EXPECT_EQ(maximized_splits[0].initialDock, kMainDockSpaceName);
  EXPECT_EQ(maximized_splits[0].newDock, kDescriptionDockSpaceName);
  EXPECT_EQ(maximized_splits[0].direction, ImGuiDir_Down);

  specs = MakeWorkbenchDockableSpecs(properties, panels);
  ASSERT_EQ(specs.size(), 2u) << "Properties and Description together";
  EXPECT_EQ(specs[0].label, kPropertiesWindowLabel);
  EXPECT_EQ(specs[0].dock_space_name, kMainDockSpaceName);
  EXPECT_EQ(specs[1].label, tg::ui::NodeDescriptionWindowName());
  EXPECT_EQ(specs[1].dock_space_name, kDescriptionDockSpaceName);

  WorkbenchDockingState properties_only = properties;
  properties_only.description_visible = false;
  EXPECT_TRUE(MakeWorkbenchDockingSplits(properties_only).empty())
      << "single pane does not split";
  specs = MakeWorkbenchDockableSpecs(properties_only, panels);
  ASSERT_EQ(specs.size(), 1u);
  EXPECT_EQ(specs[0].label, kPropertiesWindowLabel);
}

TEST(WorkbenchDockingModel, RatiosFallbackAndClamp) {
  WorkbenchDockingState state = AllVisibleState();
  // 记忆值超出上下限时夹回 0.05 ~ 0.9。
  state.primary_ratio = 0.999f;
  state.secondary_ratio = 0.001f;
  state.description_ratio = 0.999f;
  state.panel_ratio = 0.5f;
  const std::vector<HelloImGui::DockingSplit> splits =
      MakeWorkbenchDockingSplits(state);

  ASSERT_EQ(splits.size(), 4u);
  EXPECT_FLOAT_EQ(splits[0].ratio, kMaxDockSplitRatio);
  EXPECT_FLOAT_EQ(splits[1].ratio, kMinDockSplitRatio);
  EXPECT_FLOAT_EQ(splits[2].ratio, kMaxDockSplitRatio);
  EXPECT_FLOAT_EQ(splits[3].ratio, 0.5f);
}

TEST(WorkbenchDockingModel, DockableSpecsMatchBeginNames) {
  std::vector<PanelView> panels;
  panels.push_back(MakePanel("late", "Late", 2));
  panels.push_back(MakePanel("output", "Output", 0));

  const WorkbenchDockingState state = AllVisibleState();
  const std::vector<WorkbenchDockableSpec> specs =
      MakeWorkbenchDockableSpecs(state, panels);

  ASSERT_EQ(specs.size(), 6u)
      << "project, canvas, properties, description, two panels";
  EXPECT_EQ(specs[0].label, kProjectWindowLabel);
  EXPECT_EQ(specs[0].dock_space_name, kPrimarySidebarDockSpaceName);
  EXPECT_EQ(specs[1].label, kCanvasWindowLabel);
  EXPECT_EQ(specs[1].dock_space_name, kMainDockSpaceName);
  EXPECT_EQ(specs[2].label, kPropertiesWindowLabel);
  EXPECT_EQ(specs[2].dock_space_name, kPropertiesDockSpaceName);
  EXPECT_EQ(specs[3].label, tg::ui::NodeDescriptionWindowName());
  EXPECT_EQ(specs[3].dock_space_name, kDescriptionDockSpaceName);
  // 面板按 order 稳定排序。
  EXPECT_EQ(specs[4].label, "Output###output");
  EXPECT_EQ(specs[4].dock_space_name, kPanelDockSpaceName);
  EXPECT_EQ(specs[5].label, "Late###late");
  EXPECT_EQ(specs[5].dock_space_name, kPanelDockSpaceName);
}

TEST(WorkbenchDockingModel, SecondarySideBarHasPropertiesAndDescription) {
  std::vector<PanelView> panels;
  panels.push_back(MakePanel("output", "Output", 0));

  const WorkbenchDockingState state = AllVisibleState();
  const std::vector<WorkbenchDockableSpec> specs =
      MakeWorkbenchDockableSpecs(state, panels);

  int properties_specs = 0;
  int description_specs = 0;
  for (const WorkbenchDockableSpec& spec : specs) {
    if (spec.label == kPropertiesWindowLabel) {
      ++properties_specs;
      EXPECT_EQ(spec.dock_space_name, kPropertiesDockSpaceName);
    }
    if (spec.label == tg::ui::NodeDescriptionWindowName()) {
      ++description_specs;
      EXPECT_EQ(spec.dock_space_name, kDescriptionDockSpaceName);
    }
  }
  EXPECT_EQ(properties_specs, 1);
  EXPECT_EQ(description_specs, 1);
}

TEST(WorkbenchDockingModel, HiddenSecondaryDropsPropertiesSpec) {
  std::vector<PanelView> panels;
  panels.push_back(MakePanel("output", "Output", 0));

  WorkbenchDockingState state = AllVisibleState();
  state.secondary_visible = false;
  std::vector<WorkbenchDockableSpec> specs =
      MakeWorkbenchDockableSpecs(state, panels);

  ASSERT_EQ(specs.size(), 3u) << "project, canvas, output";
  EXPECT_EQ(specs[0].label, kProjectWindowLabel);
  EXPECT_EQ(specs[1].label, kCanvasWindowLabel);
  EXPECT_EQ(specs[2].label, "Output###output");

  state.maximized = MaximizedView::Properties;
  EXPECT_TRUE(MakeWorkbenchDockableSpecs(state, panels).empty())
      << "maximized secondary sidebar has no window left";
}

TEST(WorkbenchDockingModel, HiddenRegionsDropSpecs) {
  std::vector<PanelView> panels;
  panels.push_back(MakePanel("output", "Output", 0));

  WorkbenchDockingState state = AllVisibleState();
  state.primary_visible = false;
  state.secondary_visible = false;
  state.panel_visible = false;
  const std::vector<WorkbenchDockableSpec> specs =
      MakeWorkbenchDockableSpecs(state, panels);

  ASSERT_EQ(specs.size(), 1u) << "only canvas stays";
  EXPECT_EQ(specs[0].label, kCanvasWindowLabel);
  EXPECT_EQ(specs[0].dock_space_name, kMainDockSpaceName);
}

TEST(WorkbenchDockingModel, MaximizedOutputSortsMultiplePanels) {
  std::vector<PanelView> panels;
  panels.push_back(MakePanel("late", "Late", 2));
  panels.push_back(MakePanel("first", "First", 0));
  panels.push_back(MakePanel("middle", "Middle", 1));

  WorkbenchDockingState state = AllVisibleState();
  state.maximized = MaximizedView::Output;
  const std::vector<WorkbenchDockableSpec> specs =
      MakeWorkbenchDockableSpecs(state, panels);

  ASSERT_EQ(specs.size(), 3u) << "maximized output shows every panel";
  EXPECT_EQ(specs[0].panel_id, "first");
  EXPECT_EQ(specs[1].panel_id, "middle");
  EXPECT_EQ(specs[2].panel_id, "late");
  for (const WorkbenchDockableSpec& spec : specs) {
    EXPECT_EQ(spec.dock_space_name, kMainDockSpaceName);
  }
}

TEST(WorkbenchDockingModel, DuplicateOrderKeepsInsertionOrder) {
  std::vector<PanelView> panels;
  panels.push_back(MakePanel("b", "B", 1));
  panels.push_back(MakePanel("a", "A", 1));
  panels.push_back(MakePanel("c", "C", 0));

  const WorkbenchDockingState state = AllVisibleState();
  const std::vector<WorkbenchDockableSpec> specs =
      MakeWorkbenchDockableSpecs(state, panels);

  ASSERT_EQ(specs.size(), 7u)
      << "project, canvas, properties, description, three panels";
  // 同 order 时 stable_sort 保留注册顺序：c(0)、b(1)、a(1)。
  EXPECT_EQ(specs[4].label, "C###c");
  EXPECT_EQ(specs[5].label, "B###b");
  EXPECT_EQ(specs[6].label, "A###a");
}
