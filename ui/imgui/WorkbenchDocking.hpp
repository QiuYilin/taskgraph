#pragma once

#include "WorkbenchDockingModel.hpp"
#include "WorkbenchParts.hpp"

#include <hello_imgui/hello_imgui.h>
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// 窗口在其父拆分里的实际比例；拆分轴不符或没有兄弟时返回 0。
static float DockSplitRatioOfWindow(const char* window_name, ImGuiAxis axis) {
  const ImGuiWindow* window = ImGui::FindWindowByName(window_name);
  // 窗口还没出现，或还没停靠在水平/垂直拆分里。
  if (window == nullptr || window->DockNode == nullptr ||
      window->DockNode->ParentNode == nullptr ||
      window->DockNode->ParentNode->SplitAxis != axis) {
    return 0.0f;
  }
  const ImGuiDockNode* parent = window->DockNode->ParentNode;
  const ImGuiDockNode* sibling = parent->ChildNodes[0] == window->DockNode
                                     ? parent->ChildNodes[1]
                                     : parent->ChildNodes[0];
  // 没有兄弟节点就量不到比例。
  if (sibling == nullptr) {
    return 0.0f;
  }
  return DockSplitRatioFromSizeRef(window->DockNode->SizeRef[axis],
                                   sibling->SizeRef[axis]);
}

// 窗口 settings 不存在时视为还没建出来，不算被拖成浮动。
static bool WindowDocked(const char* window_name) {
  // 活窗口的 DockNode 最能反映当前是否真的停靠；被拖成浮动时它为空。
  if (const ImGuiWindow* window = ImGui::FindWindowByName(window_name)) {
    return window->DockNode != nullptr;
  }
  // 还没建出来时退回 settings；没有 settings 也不算缺失。
  const ImGuiWindowSettings* settings =
      ImGui::FindWindowSettingsByID(ImHashStr(window_name));
  return settings == nullptr || settings->DockId != 0;
}

// 比例比较容差，避免浮点噪声把没变的布局当成变化。
inline constexpr float kDockSplitRatioEpsilon = 0.0001f;
// 页签栏右侧按钮与栏边的间距。
inline constexpr float kDockTabActionMarginEpx = 2.0f;

// 在停靠页签栏右侧叠加最大化/还原按钮：不占页签，也不改原生页签。
static bool DrawDockTabAction(const char* overlay_id, const char* window_name,
                              bool maximized, const char* tooltip) {
  const ImGuiWindow* target = ImGui::FindWindowByName(window_name);
  if (target == nullptr || target->DockNode == nullptr ||
      target->Viewport == nullptr) {
    return false;
  }
  const ImGuiTabBar* tab_bar = target->DockNode->TabBar;
  if (tab_bar == nullptr || tab_bar->Tabs.Size == 0) {
    return false;
  }
  const ImRect bar = tab_bar->BarRect;
  const float bar_height = bar.GetHeight();
  if (bar_height <= 0.0f) {
    return false;
  }
  const float margin = kDockTabActionMarginEpx * UiScale();
  const ImGuiTabItem& last = tab_bar->Tabs[tab_bar->Tabs.Size - 1];
  const float last_right = bar.Min.x + last.Offset + last.Width;
  const float button_x = bar.Max.x - bar_height - margin;
  // 页签占满时不要盖住别的页签。
  if (button_x < last_right + margin) {
    return false;
  }

  ImGui::SetNextWindowViewport(target->Viewport->ID);
  ImGui::SetNextWindowPos(ImVec2(button_x, bar.Min.y), ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(bar_height, bar_height), ImGuiCond_Always);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(0.0f, 0.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
  const ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
      ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
      ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
      ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
      ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBringToFrontOnFocus |
      ImGuiWindowFlags_NoBackground;
  const bool content_visible = ImGui::Begin(overlay_id, nullptr, flags);
  ImGui::PopStyleVar(3);
  bool clicked = false;
  if (content_visible) {
    clicked = DrawCaptionButton(
        "##DockTabActionButton",
        maximized ? CaptionGlyph::Restore : CaptionGlyph::Maximize,
        ImVec2(bar_height, bar_height));
    if (ImGui::IsItemHovered()) {
      ShowItemTooltip(tooltip, kDescriptionTooltipWrapWidthEpx);
    }
  }
  ImGui::End();
  // 按钮是独立浮窗，点完把焦点还给目标模块，避免抢走编辑区快捷键。
  if (clicked) {
    ImGui::SetWindowFocus(window_name);
  }
  // 页签栏由后层的停靠宿主画；把按钮提到显示最前，保证悬停/点击还能盖在页签上。
  // 有弹出层时不要抢到最前，否则会盖住同一区域的菜单并吞掉点击。
  if (!ImGui::IsPopupOpen(
          nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
    if (ImGuiWindow* overlay = ImGui::FindWindowByName(overlay_id)) {
      ImGui::BringWindowToDisplayFront(overlay);
    }
  }
  return clicked;
}

// 声明式拆分是否与上一次相同；相同就不需要整棵重建。
static bool SameDockingSplits(
    const std::vector<HelloImGui::DockingSplit>& left,
    const std::vector<HelloImGui::DockingSplit>& right) {
  if (left.size() != right.size()) {
    return false;
  }
  for (std::size_t index = 0; index < left.size(); ++index) {
    const HelloImGui::DockingSplit& a = left[index];
    const HelloImGui::DockingSplit& b = right[index];
    if (a.initialDock != b.initialDock || a.newDock != b.newDock ||
        a.direction != b.direction || a.nodeFlags != b.nodeFlags) {
      return false;
    }
    const float ratio_delta = a.ratio - b.ratio;
    // 比例差超出容差才算变化。
    if (ratio_delta > kDockSplitRatioEpsilon ||
        ratio_delta < -kDockSplitRatioEpsilon) {
      return false;
    }
  }
  return true;
}

// 可见窗口集合是否与上一次相同；相同就不需要重新停靠。
static bool SameDockableWindows(
    const std::vector<HelloImGui::DockableWindow>& left,
    const std::vector<HelloImGui::DockableWindow>& right) {
  if (left.size() != right.size()) {
    return false;
  }
  for (std::size_t index = 0; index < left.size(); ++index) {
    if (left[index].label != right[index].label ||
        left[index].dockSpaceName != right[index].dockSpaceName) {
      return false;
    }
  }
  return true;
}

// 每帧在 NewFrame 之后、DockSpace 之前准备布局，声明式重建和 DockSpace 同帧生效。
inline void Ui::PrepareWorkbenchLayout() {
  const ImGuiViewport* viewport = ImGui::GetMainViewport();
  _frame_ui_scale = UiScale();
  const float title_bar_height = kTitleBarHeightEpx * _frame_ui_scale;
  // 状态栏隐藏时不占高度，编辑区和面板往下长满。
  const float status_bar_height =
      _parts.status_bar_visible ? kStatusBarHeightEpx * _frame_ui_scale : 0.0f;
  const float activity_width = kActivityBarWidthEpx * _frame_ui_scale;
  _frame_chrome = LayoutWorkbenchChrome(
      ToVec2(viewport->WorkPos), ToVec2(viewport->WorkSize), title_bar_height,
      status_bar_height, activity_width, _parts.activity_bar_visible);

  // Hello ImGui 的停靠宿主让出标题栏、活动栏和状态栏；margin 单位是 em。
  const float em = HelloImGui::EmSize();
  if (em > 0.0f) {
    const float left =
        (std::max)(_frame_chrome.dock_pos.x - viewport->WorkPos.x, 0.0f);
    const float top =
        (std::max)(_frame_chrome.dock_pos.y - viewport->WorkPos.y, 0.0f);
    const float bottom = (std::max)(
        viewport->WorkPos.y + viewport->WorkSize.y -
            (_frame_chrome.dock_pos.y + _frame_chrome.dock_size.y),
        0.0f);
    RunnerParams().imGuiWindowParams.fullScreenWindow_MarginTopLeft =
        ImVec2(HelloImGui::PixelSizeToEm(left), HelloImGui::PixelSizeToEm(top));
    RunnerParams().imGuiWindowParams.fullScreenWindow_MarginBottomRight =
        ImVec2(0.0f, HelloImGui::PixelSizeToEm(bottom));
  }

  // 记住三块停靠的比例。Reset Layout 那一帧跳过测量，否则当前（拖过的）布局
  // 会把刚清掉的 0 写回来。最大化时布局不是常规位置，也跳过。
  if (!_reset_split_ratios && _maximized_view == MaximizedView::None) {
    if (_parts.primary_sidebar_visible) {
      const std::string label = tg::ui::ProjectWindowName();
      const float ratio = DockSplitRatioOfWindow(label.c_str(), ImGuiAxis_X);
      // 没量到有效宽度时保留上一次的记忆值。
      if (ratio > 0.0f) {
        _primary_sidebar_ratio = ClampDockSplitRatio(ratio);
      }
    }
    if (_parts.secondary_sidebar_visible) {
      const std::string label = _parts.properties_visible
                                    ? tg::ui::PropertiesWindowName()
                                    : tg::ui::NodeDescriptionWindowName();
      const float ratio = DockSplitRatioOfWindow(label.c_str(), ImGuiAxis_X);
      if (ratio > 0.0f) {
        _secondary_sidebar_ratio = ClampDockSplitRatio(ratio);
      }
      // 两块都在时记住上下分栏比例（Description 占的高度）。
      if (_parts.properties_visible && _parts.description_visible) {
        const std::string description = tg::ui::NodeDescriptionWindowName();
        const float description_ratio =
            DockSplitRatioOfWindow(description.c_str(), ImGuiAxis_Y);
        if (description_ratio > 0.0f) {
          _description_height_ratio = ClampDockSplitRatio(description_ratio);
        }
      }
    }
    if (_parts.panel_visible) {
      const std::string label = tg::ui::OutputWindowName();
      const float ratio = DockSplitRatioOfWindow(label.c_str(), ImGuiAxis_Y);
      if (ratio > 0.0f) {
        _panel_height_ratio = ClampDockSplitRatio(ratio);
      }
    }
  }

  // 布局刚重建的几帧内不做“被拖成浮动”检查，等 DockNode 落定。
  if (_frames_since_layout_reset <= kDockLayoutSettleFrameCount) {
    ++_frames_since_layout_reset;
  }
  EnsureDockedRegionsStillDocked();

  // 只在可见性/最大化/面板集合或比例重置时重建，避免每帧覆盖用户拖动。
  if (_workbench_layout_dirty || _dockable_windows_dirty) {
    RebuildDockableWindows();
  }
}

// 常规状态下把被拖成浮动的属性/面板拉回停靠；最大化时只要求目标窗口在停靠里。
inline void Ui::EnsureDockedRegionsStillDocked() {
  // 布局刚重建，DockNode 还没落定，不检查。
  if (_frames_since_layout_reset <= kDockLayoutSettleFrameCount) {
    return;
  }
  if (_maximized_view == MaximizedView::Output) {
    for (const PanelView& view : _parts.panel_views) {
      const std::string name =
          tg::ui::LocalizedWindowName(view.title, view.docking_id);
      // 面板被拖成浮动就强制重建回停靠。
      if (!WindowDocked(name.c_str())) {
        _workbench_layout_dirty = true;
        _force_layout_reset = true;
        return;
      }
    }
    return;
  }
  // 可见的辅助侧栏窗格里有被拖成浮动的就返回 true。
  const auto secondary_floating = [this]() {
    if (_parts.properties_visible &&
        !WindowDocked(tg::ui::PropertiesWindowName().c_str())) {
      return true;
    }
    if (_parts.description_visible &&
        !WindowDocked(tg::ui::NodeDescriptionWindowName().c_str())) {
      return true;
    }
    return false;
  };
  if (_maximized_view == MaximizedView::Properties) {
    // 最大化整块辅助侧栏；可见窗格任一浮动就强制重建。
    if (_parts.secondary_sidebar_visible && secondary_floating()) {
      _workbench_layout_dirty = true;
      _force_layout_reset = true;
    }
    return;
  }
  if (_parts.secondary_sidebar_visible && secondary_floating()) {
    _workbench_layout_dirty = true;
    _force_layout_reset = true;
    return;
  }
  if (_parts.panel_visible) {
    for (const PanelView& view : _parts.panel_views) {
      const std::string name =
          tg::ui::LocalizedWindowName(view.title, view.docking_id);
      // 面板被拖成浮动就强制重建回停靠。
      if (!WindowDocked(name.c_str())) {
        _workbench_layout_dirty = true;
        _force_layout_reset = true;
        return;
      }
    }
  }
}

// 当前状态交给纯模型；work_width / dock_width 只用于 12 栏比例回退。
inline WorkbenchDockingState Ui::CurrentWorkbenchDockingState() const {
  WorkbenchDockingState state;
  state.primary_visible = _parts.primary_sidebar_visible;
  state.secondary_visible = _parts.secondary_sidebar_visible;
  state.properties_visible = _parts.properties_visible;
  state.description_visible = _parts.description_visible;
  state.panel_visible = _parts.panel_visible;
  state.activity_visible = _parts.activity_bar_visible;
  state.maximized = _maximized_view;
  state.primary_ratio = _primary_sidebar_ratio;
  state.secondary_ratio = _secondary_sidebar_ratio;
  state.description_ratio = _description_height_ratio;
  state.panel_ratio = _panel_height_ratio;
  state.work_width = ImGui::GetMainViewport()->WorkSize.x;
  state.dock_width = _frame_chrome.dock_size.x;
  return state;
}

// 按当前注册项重建声明式停靠模型；窗口自己 Begin/End，不交给 Hello ImGui。
inline void Ui::RebuildDockableWindows() {
  auto& docking = RunnerParams().dockingParams;
  const WorkbenchDockingState state = CurrentWorkbenchDockingState();
  const std::vector<HelloImGui::DockingSplit> new_splits =
      MakeWorkbenchDockingSplits(state);
  const std::vector<WorkbenchDockableSpec> specs =
      MakeWorkbenchDockableSpecs(state, _parts.panel_views);

  std::vector<HelloImGui::DockableWindow> new_windows;
  new_windows.reserve(specs.size());
  for (const WorkbenchDockableSpec& spec : specs) {
    HelloImGui::DockableWindow window;
    window.label = spec.label;
    window.dockSpaceName = spec.dock_space_name;
    window.callBeginEnd = false;
    window.includeInViewMenu = false;
    window.canBeClosed = false;
    window.rememberIsVisible = false;
    const std::string label = spec.label;
    const std::string panel_id = spec.panel_id;
    window.GuiFunction = [this, label, panel_id] {
      const bool focus_requested = MaybeFocusDockable(label);
      if (panel_id.empty()) {
        if (label == tg::ui::ProjectWindowName()) {
          DrawPrimarySideBarDockable();
        } else if (label == tg::ui::CanvasWindowName()) {
          DrawEditorDockable();
        } else if (label == tg::ui::PropertiesWindowName()) {
          DrawSecondarySideBarDockable();
        } else if (label == tg::ui::NodeDescriptionWindowName()) {
          DrawNodeDescriptionDockable();
        }
      } else {
        ShowPanelView(panel_id);
      }
      // 真正 Begin 过的窗口才清 pending，焦点请求不会残留到别的窗口。
      FinishFocusDockable(focus_requested, label);
    };
    new_windows.push_back(std::move(window));
  }

  // 配置没变就不整棵重建；RemoveNodeChildNodes 会把用户停进来的 Monitor /
  // 独立窗口弹成浮动。窗口被拖成浮动时用 _force_layout_reset 强制重建。
  const bool layout_changed =
      !SameDockingSplits(docking.dockingSplits, new_splits) ||
      !SameDockableWindows(docking.dockableWindows, new_windows);
  docking.dockingSplits = new_splits;
  docking.dockableWindows = std::move(new_windows);
  docking.layoutReset =
      docking.layoutReset || layout_changed || _force_layout_reset;

  _force_layout_reset = false;
  _reset_split_ratios = false;
  _frames_since_layout_reset = 0;
  _workbench_layout_dirty = false;
  _dockable_windows_dirty = false;

  // 目标窗口已经不在列表里时清掉陈旧的待聚焦标签。
  if (!_pending_focus_dockable.empty()) {
    bool found = false;
    for (const WorkbenchDockableSpec& spec : specs) {
      if (spec.label == _pending_focus_dockable) {
        found = true;
        break;
      }
    }
    if (!found) {
      _pending_focus_dockable.clear();
    }
  }
}

// 待聚焦区域出现时用原生焦点；Hello ImGui 的 focusDockableWindow 只在
// callBeginEnd=true 时生效，这里自己 Begin，所以用 SetNextWindowFocus。
// 窗口还没建出来时不预约焦点，避免落到同帧别的 Begin 上。
inline bool Ui::MaybeFocusDockable(const std::string& label) {
  if (_pending_focus_dockable != label ||
      ImGui::FindWindowByName(label.c_str()) == nullptr) {
    return false;
  }
  ImGui::SetNextWindowFocus();
  return true;
}

// 目标窗口这一帧确实 Begin 过才清 pending；否则留到下一帧再聚焦。
inline void Ui::FinishFocusDockable(bool requested, const std::string& label) {
  if (!requested) {
    return;
  }
  const ImGuiWindow* window = ImGui::FindWindowByName(label.c_str());
  if (window != nullptr && window->LastFrameActive == ImGui::GetFrameCount()) {
    _pending_focus_dockable.clear();
  }
}

// 重新显示面板时聚焦的窗口：Output 优先，否则取顺序第一个面板。
inline std::string Ui::PrimaryPanelWindowLabel() const {
  const std::vector<const PanelView*> panels =
      workbench_docking_detail::SortedPanels(_parts.panel_views);
  for (const PanelView* view : panels) {
    // 默认 Output 面板优先获得焦点。
    if (view->id == kOutputPanelId) {
      return tg::ui::LocalizedWindowName(view->title, view->docking_id);
    }
  }
  if (!panels.empty()) {
    return tg::ui::LocalizedWindowName(panels.front()->title,
                               panels.front()->docking_id);
  }
  return {};
}

// 隐藏面板时，如果待聚焦目标就是某个面板，清掉它。
inline void Ui::ClearPendingPanelFocus() {
  if (_pending_focus_dockable.empty()) {
    return;
  }
  for (const PanelView& view : _parts.panel_views) {
    if (tg::ui::LocalizedWindowName(view.title, view.docking_id) ==
        _pending_focus_dockable) {
      _pending_focus_dockable.clear();
      return;
    }
  }
}

// 中央编辑区是剩下的 MainDockSpace，DockingSplit.nodeFlags 只作用于新劈出的节点，
// 所以这里单独设置/清除它的节点 flags。
inline void Ui::ApplyWorkbenchDockNodeFlags() {
  // 名字 "MainDockSpace" 只在重建帧指向中央叶节点；普通帧会被 Hello ImGui
  // 重置回根节点。优先从当前实际停靠的窗口取中央节点。
  ImGuiID center_id = 0;
  const auto dock_node_of = [](const char* window_name) -> ImGuiID {
    const ImGuiWindow* window = ImGui::FindWindowByName(window_name);
    return window != nullptr && window->DockNode != nullptr
               ? window->DockNode->ID
               : 0;
  };
  if (_maximized_view == MaximizedView::None) {
    const std::string name = tg::ui::CanvasWindowName();
    center_id = dock_node_of(name.c_str());
  } else if (_maximized_view == MaximizedView::Properties) {
    const std::string name = _parts.properties_visible
                                 ? tg::ui::PropertiesWindowName()
                                 : tg::ui::NodeDescriptionWindowName();
    // 可见窗格都关闭时没有可解析的节点，回退到 MainDockSpace。
    center_id = dock_node_of(name.c_str());
  } else {
    for (const PanelView& view : _parts.panel_views) {
      const std::string name =
          tg::ui::LocalizedWindowName(view.title, view.docking_id);
      center_id = dock_node_of(name.c_str());
      // 找到一个已停靠的面板就够，它们共用同一个节点。
      if (center_id != 0) {
        break;
      }
    }
  }
  if (center_id == 0) {
    const std::optional<ImGuiID> dock_space =
        RunnerParams().dockingParams.dockSpaceIdFromName(kMainDockSpaceName);
    if (!dock_space.has_value()) {
      return;
    }
    center_id = *dock_space;
  }
  ImGuiDockNode* node =
      center_id != 0 ? ImGui::DockBuilderGetNode(center_id) : nullptr;
  // 重建那一帧活窗口还指向已删除的旧节点；回退到 MainDockSpace 名字。
  if (node == nullptr) {
    const std::optional<ImGuiID> dock_space =
        RunnerParams().dockingParams.dockSpaceIdFromName(kMainDockSpaceName);
    if (dock_space.has_value()) {
      node = ImGui::DockBuilderGetNode(*dock_space);
    }
  }
  // 节点还没建出来。
  if (node == nullptr) {
    return;
  }
  if (_maximized_view == MaximizedView::None) {
    node->SetLocalFlags(node->LocalFlags | ImGuiDockNodeFlags_NoTabBar |
                        ImGuiDockNodeFlags_NoDockingOverMe);
    node->SetLocalFlags(node->LocalFlags &
                        ~ImGuiDockNodeFlags_NoWindowMenuButton);
  } else {
    node->SetLocalFlags((node->LocalFlags &
                         ~(ImGuiDockNodeFlags_NoTabBar |
                           ImGuiDockNodeFlags_NoDockingOverMe)) |
                        ImGuiDockNodeFlags_NoWindowMenuButton);
  }
}
