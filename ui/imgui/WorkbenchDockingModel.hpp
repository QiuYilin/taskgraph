#pragma once

#include "I18n.hpp"
#include "WorkbenchParts.hpp"

#include <hello_imgui/docking_params.h>
// 只用 ImGui 的停靠 flags 常量（NoTabBar 等在内网头里），不依赖 ImGui 上下文。
#include <imgui_internal.h>

#include <string>
#include <utility>
#include <vector>

// 工作台停靠的声明式模型：只产出纯数据，不碰 ImGui 上下文，便于单测。
// Hello ImGui 的 DockingSplit / DockableWindow 也都只是纯数据结构。

inline constexpr const char* kMainDockSpaceName = "MainDockSpace";
inline constexpr const char* kPrimarySidebarDockSpaceName = "PrimarySideBarSpace";
inline constexpr const char* kPropertiesDockSpaceName = "PropertiesSpace";
inline constexpr const char* kDescriptionDockSpaceName = "DescriptionSpace";
inline constexpr const char* kPanelDockSpaceName = "PanelSpace";
inline constexpr const char* kProjectWindowLabel = "Nodes###Project";
inline constexpr const char* kCanvasWindowLabel = "Canvas";
inline constexpr const char* kPropertiesWindowLabel = "Properties";

// 重建后等待布局落定的帧数；之前不检查窗口是否被拖成浮动。
inline constexpr int kDockLayoutSettleFrameCount = 4;

// 重建停靠时读到的可见性、最大化状态和比例记忆。
struct WorkbenchDockingState {
  bool primary_visible = true;
  bool secondary_visible = true;
  bool properties_visible = true;
  bool description_visible = true;
  bool panel_visible = true;
  bool activity_visible = true;
  MaximizedView maximized = MaximizedView::None;
  float primary_ratio = 0.0f;
  float secondary_ratio = 0.0f;
  float description_ratio = 0.0f;
  float panel_ratio = 0.0f;
  float work_width = 0.0f;
  float dock_width = 0.0f;
};

// 一个停靠窗口：label 必须是组件 Begin 用的完整名字。
struct WorkbenchDockableSpec {
  std::string label;
  std::string dock_space_name;
  std::string panel_id;  // 空表示固定区域；非空表示 PanelView
};

namespace workbench_docking_detail {

inline float ResolveSplitRatio(float remembered, float fallback) {
  // 没有记忆值时用 12 栏默认比例，测到的值也要夹住。
  if (remembered > 0.0f) {
    return ClampDockSplitRatio(remembered);
  }
  return ClampDockSplitRatio(fallback);
}

inline std::vector<const PanelView*> SortedPanels(
    const std::vector<PanelView>& panels) {
  std::vector<const PanelView*> sorted;
  sorted.reserve(panels.size());
  for (const PanelView& view : panels) {
    sorted.push_back(&view);
  }
  std::stable_sort(sorted.begin(), sorted.end(),
                   [](const PanelView* left, const PanelView* right) {
                     return left->order < right->order;
                   });
  return sorted;
}

}  // namespace workbench_docking_detail

// 按当前状态劈停靠格。最大化时不劈，目标视图直接占满 MainDockSpace。
inline std::vector<HelloImGui::DockingSplit> MakeWorkbenchDockingSplits(
    const WorkbenchDockingState& state) {
  std::vector<HelloImGui::DockingSplit> splits;
  if (state.maximized != MaximizedView::None) {
    // 最大化整块辅助侧栏时保留上下分栏：Properties 在 Main，Description 在下。
    if (state.maximized == MaximizedView::Properties &&
        state.secondary_visible && state.properties_visible &&
        state.description_visible) {
      const float ratio = workbench_docking_detail::ResolveSplitRatio(
          state.description_ratio, DescriptionPaneHeightRatio());
      splits.emplace_back(kMainDockSpaceName, kDescriptionDockSpaceName,
                          ImGuiDir_Down, ratio,
                          ImGuiDockNodeFlags_NoWindowMenuButton);
    }
    return splits;
  }
  // 每步都从 MainDockSpace 劈；Hello ImGui 会把该名字更新为剩下的区域。
  if (state.primary_visible) {
    const float ratio = workbench_docking_detail::ResolveSplitRatio(
        state.primary_ratio,
        InitialPrimarySidebarRatio(state.work_width, state.dock_width,
                                   state.activity_visible));
    splits.emplace_back(kMainDockSpaceName, kPrimarySidebarDockSpaceName,
                        ImGuiDir_Left, ratio,
                        ImGuiDockNodeFlags_NoTabBar |
                            ImGuiDockNodeFlags_NoDockingOverMe);
  }
  if (state.secondary_visible) {
    const float ratio = workbench_docking_detail::ResolveSplitRatio(
        state.secondary_ratio, SecondarySidebarWidthRatio());
    splits.emplace_back(kMainDockSpaceName, kPropertiesDockSpaceName,
                        ImGuiDir_Right, ratio,
                        ImGuiDockNodeFlags_NoWindowMenuButton);
    // 两块都可见时把辅助侧栏再上下劈开：Properties 上、Description 下。
    if (state.properties_visible && state.description_visible) {
      const float description_ratio =
          workbench_docking_detail::ResolveSplitRatio(
              state.description_ratio, DescriptionPaneHeightRatio());
      splits.emplace_back(kPropertiesDockSpaceName, kDescriptionDockSpaceName,
                          ImGuiDir_Down, description_ratio,
                          ImGuiDockNodeFlags_NoWindowMenuButton);
    }
  }
  if (state.panel_visible) {
    const float ratio = workbench_docking_detail::ResolveSplitRatio(
        state.panel_ratio, OutputPaneHeightRatio());
    splits.emplace_back(kMainDockSpaceName, kPanelDockSpaceName, ImGuiDir_Down,
                        ratio, ImGuiDockNodeFlags_NoWindowMenuButton);
  }
  return splits;
}

// 可见窗口才进 dockable 列表；隐藏区域不残留页签。
inline std::vector<WorkbenchDockableSpec> MakeWorkbenchDockableSpecs(
    const WorkbenchDockingState& state,
    const std::vector<PanelView>& panels) {
  std::vector<WorkbenchDockableSpec> specs;
  // 最大化：只留目标视图，其它窗口不进列表。
  if (state.maximized == MaximizedView::Properties) {
    // 辅助侧栏两块；最大化时一起占满主区域，保留上下分栏。
    if (state.secondary_visible) {
      const bool both =
          state.properties_visible && state.description_visible;
      if (state.properties_visible) {
        specs.push_back(WorkbenchDockableSpec{tg::ui::PropertiesWindowName(),
                                              kMainDockSpaceName, ""});
      }
      if (state.description_visible) {
        specs.push_back(WorkbenchDockableSpec{
            tg::ui::NodeDescriptionWindowName(),
            both ? kDescriptionDockSpaceName : kMainDockSpaceName, ""});
      }
    }
    return specs;
  }
  if (state.maximized == MaximizedView::Output) {
    for (const PanelView* view : workbench_docking_detail::SortedPanels(panels)) {
      specs.push_back(WorkbenchDockableSpec{
          tg::ui::LocalizedWindowName(view->title, view->docking_id),
          kMainDockSpaceName, view->id});
    }
    return specs;
  }

  if (state.primary_visible) {
    specs.push_back(WorkbenchDockableSpec{
        tg::ui::ProjectWindowName(), kPrimarySidebarDockSpaceName, ""});
  }
  specs.push_back(
      WorkbenchDockableSpec{tg::ui::CanvasWindowName(), kMainDockSpaceName, ""});
  if (state.secondary_visible) {
    const bool both = state.properties_visible && state.description_visible;
    if (state.properties_visible) {
      specs.push_back(WorkbenchDockableSpec{tg::ui::PropertiesWindowName(),
                                            kPropertiesDockSpaceName, ""});
    }
    if (state.description_visible) {
      specs.push_back(WorkbenchDockableSpec{
          tg::ui::NodeDescriptionWindowName(),
          both ? kDescriptionDockSpaceName : kPropertiesDockSpaceName, ""});
    }
  }
  if (state.panel_visible) {
    for (const PanelView* view : workbench_docking_detail::SortedPanels(panels)) {
      specs.push_back(WorkbenchDockableSpec{
          tg::ui::LocalizedWindowName(view->title, view->docking_id),
          kPanelDockSpaceName, view->id});
    }
  }
  return specs;
}
